/*
 * Интеграционные тесты UniShop (6 сценариев).
 *
 * Проверяют совместную работу модулей, а не отдельные функции:
 * repository -> cart -> pricing -> order -> stock, а также storage/files.
 *
 *  1. checkout_happy_path       — поиск товаров, корзина, SAVE10, заказ, оплата, отправка
 *  2. totals_with_tax           — VIP после промокода и налог после скидок в заказе
 *  3. rollback_and_retry        — откат при нехватке stock, повтор после пополнения, отмена
 *  4. snapshot_and_cancel       — независимый снимок корзины и запрет переходов после отмены
 *  5. repository_roundtrip      — save/load репозитория и отказ от поврежденного файла
 *  6. export_parse_backup       — CSV export -> parse обратно и резервная копия файла
 *
 * Полная матрица переходов заказа (12 переходов) — tests/test_table.c,
 * test_table_order_transitions; здесь проверяются реальные сценарии.
 */

#include "minitest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "unishop/files.h"
#include "unishop/order.h"
#include "unishop/storage.h"

static int make_temp_dir(char *path, size_t size) {
    if (snprintf(path, size, "/tmp/unishop-it-XXXXXX") >= (int)size) {
        return -1;
    }
    return mkdtemp(path) ? 0 : -1;
}

static int write_bytes(const char *path, const void *data, size_t size) {
    FILE *file = fopen(path, "wb");
    size_t written;
    if (!file) {
        return -1;
    }
    written = fwrite(data, 1, size, file);
    fclose(file);
    return written == size ? 0 : -1;
}

static size_t read_text(const char *path, char *buffer, size_t size) {
    FILE *file;
    size_t length;
    if (!buffer || size == 0) {
        return 0;
    }
    file = fopen(path, "rb");
    if (!file) {
        buffer[0] = '\0';
        return 0;
    }
    length = fread(buffer, 1, size - 1, file);
    fclose(file);
    buffer[length] = '\0';
    return length;
}

static void strip_newline(char *text) {
    size_t length = strlen(text);
    while (length > 0 && (text[length - 1] == '\n' || text[length - 1] == '\r')) {
        text[--length] = '\0';
    }
}

/* ------------------------------------------------------------ 1. checkout */

static void test_integration_checkout_happy_path(void) {
    us_repository_t repo;
    us_product_t keyboard;
    us_product_t mouse;
    us_product_t *found_keyboard;
    us_product_t *found_mouse;
    us_cart_t cart;
    us_order_t order;

    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&keyboard, "KB-1", "Keyboard", 5000, 10));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&mouse, "MS-1", "Mouse", 2000, 10));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &keyboard));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &mouse));

    found_keyboard = us_repository_find(&repo, "KB-1");
    found_mouse = us_repository_find(&repo, "MS-1");
    MT_ASSERT_TRUE(found_keyboard != NULL && found_mouse != NULL);

    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, found_keyboard, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, found_mouse, 1));
    MT_ASSERT_INT_EQ(12000, us_cart_subtotal(&cart));

    MT_ASSERT_INT_EQ(US_OK,
                     us_order_create(&order, 42, "student", &cart, "SAVE10", 0, 0));
    MT_ASSERT_INT_EQ(US_ORDER_NEW, order.status);
    MT_ASSERT_INT_EQ(42, order.id);
    MT_ASSERT_INT_EQ(2, order.cart.count);
    MT_ASSERT_INT_EQ(12000, order.price.subtotal);
    MT_ASSERT_INT_EQ(1200, order.price.discount);
    MT_ASSERT_INT_EQ(0, order.price.tax);
    MT_ASSERT_INT_EQ(0, order.price.shipping);
    MT_ASSERT_INT_EQ(10800, order.price.total);
    MT_ASSERT_INT_EQ(0, cart.count);
    MT_ASSERT_INT_EQ(8, found_keyboard->stock);
    MT_ASSERT_INT_EQ(9, found_mouse->stock);

    MT_ASSERT_INT_EQ(US_OK, us_order_pay(&order));
    MT_ASSERT_INT_EQ(US_ORDER_PAID, order.status);
    MT_ASSERT_INT_EQ(US_OK, us_order_ship(&order));
    MT_ASSERT_INT_EQ(US_ORDER_SHIPPED, order.status);
    MT_ASSERT_INT_EQ(8, found_keyboard->stock);
    MT_ASSERT_INT_EQ(9, found_mouse->stock);
}

/* ------------------------------------------------------ 2. discount + tax */

static void test_integration_totals_with_tax(void) {
    us_product_t product;
    us_cart_t cart;
    us_order_t order;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "TV-1", "Monitor", 2000, 20));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 10));
    MT_ASSERT_INT_EQ(20000, us_cart_subtotal(&cart));

    MT_ASSERT_INT_EQ(US_OK,
                     us_order_create(&order, 43, "student", &cart, "SAVE10", 1, 2000));
    MT_ASSERT_INT_EQ(20000, order.price.subtotal);
    MT_ASSERT_INT_EQ(2900, order.price.discount); /* 2000 SAVE10 + 900 VIP */
    MT_ASSERT_INT_EQ(3420, order.price.tax);      /* 20% от 17100 */
    MT_ASSERT_INT_EQ(0, order.price.shipping);
    MT_ASSERT_INT_EQ(20520, order.price.total);
    MT_ASSERT_INT_EQ(10, product.stock);
    MT_ASSERT_INT_EQ(US_OK, us_order_pay(&order));
    MT_ASSERT_INT_EQ(US_ORDER_PAID, order.status);
}

/* ---------------------------------------------------- 3. rollback + retry */

static void test_integration_rollback_and_retry(void) {
    us_product_t available;
    us_product_t missing;
    us_cart_t cart;
    us_order_t order;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&available, "A", "Available", 1000, 5));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&missing, "B", "Missing", 1000, 0));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &available, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &missing, 1));

    MT_ASSERT_INT_EQ(US_ERR_STOCK,
                     us_order_create(&order, 44, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(5, available.stock); /* первая строка откатилась */
    MT_ASSERT_INT_EQ(0, missing.stock);
    MT_ASSERT_INT_EQ(2, cart.count);

    /* Товар пополнили — повторная попытка должна пройти. */
    missing.stock = 1;
    MT_ASSERT_INT_EQ(US_OK,
                     us_order_create(&order, 45, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(3, available.stock);
    MT_ASSERT_INT_EQ(0, missing.stock);
    MT_ASSERT_INT_EQ(0, cart.count);
    MT_ASSERT_INT_EQ(3499, order.price.total);

    MT_ASSERT_INT_EQ(US_OK, us_order_cancel(&order));
    MT_ASSERT_INT_EQ(US_ORDER_CANCELLED, order.status);
    MT_ASSERT_INT_EQ(5, available.stock);
    MT_ASSERT_INT_EQ(1, missing.stock);
}

/* -------------------------------------------------- 4. snapshot + cancel */

static void test_integration_snapshot_and_cancel(void) {
    us_product_t product;
    us_cart_t cart;
    us_order_t order;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "Item", 1000, 10));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 3));

    MT_ASSERT_INT_EQ(US_OK,
                     us_order_create(&order, 46, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(7, product.stock);
    MT_ASSERT_INT_EQ(1, order.cart.count);
    MT_ASSERT_INT_EQ(3, order.cart.lines[0].quantity);

    /* Исходная корзина живет отдельно от снимка заказа. */
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(1, cart.count);
    MT_ASSERT_INT_EQ(1, order.cart.count);
    MT_ASSERT_INT_EQ(3, order.cart.lines[0].quantity);

    MT_ASSERT_INT_EQ(US_OK, us_order_cancel(&order));
    MT_ASSERT_INT_EQ(US_ORDER_CANCELLED, order.status);
    MT_ASSERT_INT_EQ(10, product.stock);
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_ship(&order));
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_pay(&order));
    MT_ASSERT_INT_EQ(US_ORDER_CANCELLED, order.status);
}

/* ------------------------------------------------- 5. repository storage */

static void test_integration_repository_roundtrip(void) {
    char dir[64];
    char path[192];
    const unsigned char junk[8] = {0x5a, 0x5a, 0x5a, 0x5a, 0x5a, 0x5a, 0x5a, 0x5a};
    us_repository_t repo;
    us_repository_t loaded;
    us_repository_t target;
    us_product_t first;
    us_product_t second;
    us_product_t keep;
    int rc;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    snprintf(path, sizeof(path), "%s/repo.bin", dir);

    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&first, "A-1", "Keyboard", 1500, 7));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&second, "B-2", "Mouse", 800, 3));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &first));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &second));
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, path));

    us_repository_init(&loaded);
    MT_ASSERT_INT_EQ(US_OK, us_repository_load(&loaded, path));
    MT_ASSERT_INT_EQ(2, loaded.count);
    MT_ASSERT_STR_EQ("A-1", loaded.products[0].sku);
    MT_ASSERT_STR_EQ("Keyboard", loaded.products[0].name);
    MT_ASSERT_INT_EQ(1500, loaded.products[0].price_cents);
    MT_ASSERT_INT_EQ(7, loaded.products[0].stock);
    MT_ASSERT_STR_EQ("B-2", loaded.products[1].sku);
    MT_ASSERT_INT_EQ(800, loaded.products[1].price_cents);

    MT_ASSERT_INT_EQ(0, write_bytes(path, junk, sizeof(junk)));
    us_repository_init(&target);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&keep, "KEEP", "Keep", 1, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&target, &keep));

    rc = us_repository_load(&target, path);
    remove(path);
    rmdir(dir);

    MT_ASSERT_INT_EQ(US_ERR_FORMAT, rc);
    MT_ASSERT_INT_EQ(1, target.count);
    MT_ASSERT_STR_EQ("KEEP", target.products[0].sku);
}

/* --------------------------------------------- 6. CSV export -> parse/backup */

static void test_integration_export_parse_backup(void) {
    char dir[64];
    char csv_path[192];
    char backup_path[192];
    char original[2048];
    char copied[2048];
    char line[256];
    us_repository_t repo;
    us_product_t first;
    us_product_t second;
    FILE *file;
    size_t parsed = 0;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    snprintf(csv_path, sizeof(csv_path), "%s/products.csv", dir);
    snprintf(backup_path, sizeof(backup_path), "%s/products.bak", dir);

    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&first, "A-1", "Keyboard", 1500, 7));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&second, "B-2", "Mouse", 800, 3));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &first));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &second));

    MT_ASSERT_INT_EQ(US_OK, us_export_csv(&repo, dir, "products.csv"));
    MT_ASSERT_TRUE(read_text(csv_path, original, sizeof(original)) > 0);

    file = fopen(csv_path, "r");
    MT_ASSERT_TRUE(file != NULL);
    MT_ASSERT_TRUE(fgets(line, sizeof(line), file) != NULL); /* заголовок */

    while (fgets(line, sizeof(line), file) != NULL) {
        us_product_t product;
        char expected_sku[US_SKU_MAX];

        strip_newline(line);
        if (line[0] == '\0') {
            continue;
        }
        MT_ASSERT_TRUE(parsed < repo.count);
        MT_ASSERT_INT_EQ(US_OK,
                         us_parse_product_line((const uint8_t *)line, strlen(line),
                                               &product));
        snprintf(expected_sku, sizeof(expected_sku), "%s",
                 repo.products[parsed].sku);
        MT_ASSERT_STR_EQ(expected_sku, product.sku);
        MT_ASSERT_STR_EQ(repo.products[parsed].name, product.name);
        MT_ASSERT_INT_EQ(repo.products[parsed].price_cents, product.price_cents);
        MT_ASSERT_INT_EQ(repo.products[parsed].stock, product.stock);
        parsed++;
    }
    fclose(file);
    MT_ASSERT_INT_EQ(2, parsed);

    MT_ASSERT_INT_EQ(US_OK, us_backup_file(csv_path, backup_path));
    MT_ASSERT_TRUE(read_text(backup_path, copied, sizeof(copied)) > 0);
    MT_ASSERT_STR_EQ(original, copied);

    remove(backup_path);
    remove(csv_path);
    rmdir(dir);
}

int main(int argc, char **argv) {
    mt_filter = (argc > 1) ? argv[1] : NULL;

    MT_RUN(test_integration_checkout_happy_path);
    MT_RUN(test_integration_totals_with_tax);
    MT_RUN(test_integration_rollback_and_retry);
    MT_RUN(test_integration_snapshot_and_cancel);
    MT_RUN(test_integration_repository_roundtrip);
    MT_RUN(test_integration_export_parse_backup);

    return MT_RESULT();
}