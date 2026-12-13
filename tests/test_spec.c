/*
 * Спецификационные тесты UniShop.
 *
 * Первый набор: ровно 25 юнит-тестов, каждый кодирует требование из
 * спецификации ПО. На исходной (намеренно дефектной) версии такие тесты
 * должны падать по правильной причине; после минимального исправления —
 * проходить. Три исходных примера остаются в tests/test_main.c и в этот
 * набор не входят.
 *
 * Классы условий: normal, boundary, malformed, failure injection,
 * state transition, security.
 *
 *  # | тест                                      | класс            | требование
 * ---+-------------------------------------------+------------------+-----------------------------------------
 *  1 | product_init_rejects_malformed_input      | malformed        | пустой SKU, отрицательные цена/stock
 *  2 | product_reserve_stock_boundary            | boundary         | reserve(qty == stock) допустим, qty > stock — нет
 *  3 | product_release_rejects_negative_quantity | failure inject.  | release(<0) — ошибка, stock не меняется
 *  4 | cart_add_accumulates_same_sku             | normal           | повторное добавление увеличивает quantity
 *  5 | cart_rejects_overflowing_capacity         | boundary         | 17-я позиция отвергается, записи за границей нет
 *  6 | cart_subtotal_uses_wide_arithmetic        | boundary         | промежуточная сумма не переполняет int64_t
 *  7 | pricing_save10_threshold                  | boundary         | SAVE10 действует с 10000 включительно
 *  8 | pricing_fixed5_never_negative             | normal           | FIXED5 не делает стоимость отрицательной
 *  9 | pricing_vip_applies_after_coupon          | normal           | VIP 5% считается после промокода
 * 10 | pricing_tax_after_discounts               | boundary         | налог после скидок; bps в диапазоне 0..10000
 * 11 | pricing_free_shipping_threshold           | boundary         | бесплатная доставка с 5000 после скидок
 * 12 | auth_password_policy_boundary             | boundary         | пароль >= 8 символов, буквы и цифры
 * 13 | auth_username_normalized_and_unique       | security         | username lower-case и уникален после нормализации
 * 14 | auth_lockout_after_five_failures          | state transition | 5-я ошибка блокирует на 10 минут, успех сбрасывает счетчик
 * 15 | auth_reset_token_single_use_and_expiry    | security         | токен одноразовый, живет 15 минут
 * 16 | auth_reset_token_respects_buffer_size     | security         | токен не переполняет переданный буфер
 * 17 | order_legal_transitions                   | state transition | NEW -> PAID -> SHIPPED
 * 18 | order_forbidden_transitions               | state transition | прочие переходы запрещены
 * 19 | order_rolls_back_on_reservation_failure   | failure inject.  | ошибка резервирования откатывает предыдущие строки
 * 20 | storage_rejects_corrupted_file            | malformed        | поврежденный файл не затирает актуальные данные
 * 21 | storage_search_respects_capacity          | boundary         | search не пишет больше capacity результатов
 * 22 | files_parse_rejects_oversized_line        | malformed        | слишком длинная строка отвергается без переполнения
 * 23 | files_csv_neutralizes_formulas_and_quotes | security         | CSV: кавычки/разделители и формульные префиксы
 * 24 | files_export_rejects_path_traversal       | security         | имя файла не выходит из директории
 * 25 | files_backup_does_not_invoke_shell        | security         | копирование без shell-команд
 */

#include "minitest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "unishop/auth.h"
#include "unishop/files.h"
#include "unishop/order.h"
#include "unishop/pricing.h"
#include "unishop/storage.h"

static int make_temp_dir(char *path, size_t size) {
    if (snprintf(path, size, "/tmp/unishop-spec-XXXXXX") >= (int)size) {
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

/* Один товар в корзине, чтобы тест ценообразования читался как один сценарий. */
static int price_one(int64_t unit_price, int quantity, const char *coupon, int vip,
                     int tax_basis_points, us_price_t *out) {
    us_product_t product;
    us_cart_t cart;
    int rc;

    rc = us_product_init(&product, "P-1", "Product", unit_price, quantity);
    if (rc != US_OK) {
        return rc;
    }
    us_cart_init(&cart);
    rc = us_cart_add(&cart, &product, quantity);
    if (rc != US_OK) {
        return rc;
    }
    return us_calculate_total(&cart, coupon, vip, tax_basis_points, out);
}

static int create_order_with_one(us_order_t *order, us_product_t *product,
                                 int quantity, unsigned id) {
    us_cart_t cart;
    us_cart_init(&cart);
    if (us_cart_add(&cart, product, quantity) != US_OK) {
        return US_ERR_ARGUMENT;
    }
    return us_order_create(order, id, "student", &cart, NULL, 0, 2000);
}

/* ---------------------------------------------------------------- product */

/* [malformed] Пустой/пробельный SKU и отрицательные цена/stock запрещены. */
static void test_product_init_rejects_malformed_input(void) {
    us_product_t product;
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(NULL, "A-1", "A", 100, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, "", "A", 100, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, "   ", "A", 100, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, "A-1", "A", -1, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, "A-1", "A", 100, -1));
}

/* [boundary] reserve(qty == stock) допустим; reserve(qty > stock) — ошибка. */
static void test_product_reserve_stock_boundary(void) {
    us_product_t product;
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "A", 100, 3));
    MT_ASSERT_INT_EQ(US_OK, us_product_reserve(&product, 3));
    MT_ASSERT_INT_EQ(0, product.stock);
    MT_ASSERT_INT_EQ(US_ERR_STOCK, us_product_reserve(&product, 1));
    MT_ASSERT_INT_EQ(0, product.stock);

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "B", "B", 100, 3));
    MT_ASSERT_INT_EQ(US_ERR_STOCK, us_product_reserve(&product, 4));
    MT_ASSERT_INT_EQ(3, product.stock);
}

/* [failure injection] release с отрицательным quantity не должен уменьшать stock. */
static void test_product_release_rejects_negative_quantity(void) {
    us_product_t product;
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "A", 100, 5));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_release(&product, -3));
    MT_ASSERT_INT_EQ(5, product.stock);
}

/* ------------------------------------------------------------------- cart */

/* [normal] Повторное добавление существующего SKU увеличивает количество. */
static void test_cart_add_accumulates_same_sku(void) {
    us_product_t product;
    us_cart_t cart;
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "A", 1000, 10));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 3));
    MT_ASSERT_INT_EQ(1, cart.count);
    MT_ASSERT_INT_EQ(5, cart.lines[0].quantity);
    MT_ASSERT_INT_EQ(5000, us_cart_subtotal(&cart));
}

/* [boundary] Вместимость корзины: 17-я позиция отвергается без записи за границу. */
static void test_cart_rejects_overflowing_capacity(void) {
    us_product_t products[US_CART_MAX + 1];
    us_cart_t cart;
    char sku[US_SKU_MAX];
    size_t i;

    us_cart_init(&cart);
    for (i = 0; i < US_CART_MAX + 1; ++i) {
        snprintf(sku, sizeof(sku), "SKU%02zu", i);
        MT_ASSERT_INT_EQ(US_OK, us_product_init(&products[i], sku, "Item", 100, 1));
        if (i < US_CART_MAX) {
            MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &products[i], 1));
        } else {
            MT_ASSERT_INT_EQ(US_ERR_RANGE, us_cart_add(&cart, &products[i], 1));
        }
    }
    MT_ASSERT_INT_EQ(US_CART_MAX, cart.count);
}

/* [boundary] Промежуточные вычисления не переполняют int (сумма в int64_t). */
static void test_cart_subtotal_uses_wide_arithmetic(void) {
    us_product_t product;
    us_cart_t cart;
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "A", 1000000000, 3));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 3));
    MT_ASSERT_INT_EQ(3000000000LL, us_cart_subtotal(&cart));
}

/* ---------------------------------------------------------------- pricing */

/* [boundary] SAVE10: 9999 — без скидки, 10000 — скидка 10% (порог включительный). */
static void test_pricing_save10_threshold(void) {
    us_price_t price;

    MT_ASSERT_INT_EQ(US_OK, price_one(9999, 1, "SAVE10", 0, 0, &price));
    MT_ASSERT_INT_EQ(0, price.discount);
    MT_ASSERT_INT_EQ(9999, price.total);

    MT_ASSERT_INT_EQ(US_OK, price_one(10000, 1, "SAVE10", 0, 0, &price));
    MT_ASSERT_INT_EQ(1000, price.discount);
    MT_ASSERT_INT_EQ(0, price.shipping);
    MT_ASSERT_INT_EQ(9000, price.total);
}

/* [normal] FIXED5 уменьшает стоимость, но не ниже нуля (скидка ограничена суммой). */
static void test_pricing_fixed5_never_negative(void) {
    us_price_t price;
    MT_ASSERT_INT_EQ(US_OK, price_one(300, 1, "FIXED5", 0, 0, &price));
    MT_ASSERT_INT_EQ(300, price.discount);
    MT_ASSERT_INT_EQ(499, price.shipping);
    MT_ASSERT_INT_EQ(499, price.total);
    MT_ASSERT_TRUE(price.total >= 0);
}

/* [normal] VIP 5% применяется после промокода: 20000 - 2000, затем 5% от 18000. */
static void test_pricing_vip_applies_after_coupon(void) {
    us_price_t price;
    MT_ASSERT_INT_EQ(US_OK, price_one(20000, 1, "SAVE10", 1, 0, &price));
    MT_ASSERT_INT_EQ(2900, price.discount);
    MT_ASSERT_INT_EQ(17100, price.total);
}

/* [boundary] Налог берется после скидок; bps вне 0..10000 отвергается. */
static void test_pricing_tax_after_discounts(void) {
    us_price_t price;

    MT_ASSERT_INT_EQ(US_OK, price_one(20000, 1, "SAVE10", 0, 2000, &price));
    MT_ASSERT_INT_EQ(2000, price.discount);
    MT_ASSERT_INT_EQ(3600, price.tax);
    MT_ASSERT_INT_EQ(21600, price.total);

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, price_one(10000, 1, NULL, 0, -1, &price));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, price_one(10000, 1, NULL, 0, 10001, &price));
    MT_ASSERT_INT_EQ(US_OK, price_one(10000, 1, NULL, 0, 10000, &price));
}

/* [boundary] Доставка бесплатна ровно с 5000 после скидок, иначе 499. */
static void test_pricing_free_shipping_threshold(void) {
    us_price_t price;

    MT_ASSERT_INT_EQ(US_OK, price_one(5000, 1, NULL, 0, 0, &price));
    MT_ASSERT_INT_EQ(0, price.shipping);
    MT_ASSERT_INT_EQ(5000, price.total);

    MT_ASSERT_INT_EQ(US_OK, price_one(4999, 1, NULL, 0, 0, &price));
    MT_ASSERT_INT_EQ(499, price.shipping);
    MT_ASSERT_INT_EQ(5498, price.total);
}

/* ------------------------------------------------------------------- auth */

/* [boundary] Пароль: минимум 8 символов, обязательны буквы и цифры. */
static void test_auth_password_policy_boundary(void) {
    us_auth_t auth;
    us_auth_init(&auth);

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "short", "abc123", "s@example.com"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "seven", "abc1234", "s@example.com"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "letters", "abcdefghi", "s@example.com"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "digits", "123456789", "s@example.com"));
    MT_ASSERT_INT_EQ(0, auth.count);

    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "student", "abcd1234", "s@example.com"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "student", "abcd1234", 0));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "student", "wrongpass", 0));
}

/* [security] Username приводится к lower-case и уникален после нормализации. */
static void test_auth_username_normalized_and_unique(void) {
    us_auth_t auth;
    us_auth_init(&auth);

    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "Alice", "Secret123", "a@example.com"));
    MT_ASSERT_STR_EQ("alice", auth.users[0].username);
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_auth_register(&auth, "alice", "Secret123", "a@example.com"));
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_auth_register(&auth, "ALICE", "Secret123", "a@example.com"));
    MT_ASSERT_INT_EQ(1, auth.count);
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "alice", "Secret123", 0));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "Alice", "Secret123", 0));
}

/* [state transition] 5-я неудача блокирует на 10 минут; успех сбрасывает счетчик. */
static void test_auth_lockout_after_five_failures(void) {
    us_auth_t auth;
    time_t now = (time_t)1000;
    int i;

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "bob", "Secret123", "b@example.com"));

    for (i = 0; i < 5; ++i) {
        MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "bob", "wrongpass", now));
    }
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "bob", "Secret123", now));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "bob", "Secret123", now + 599));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "bob", "Secret123", now + 600));

    /* Успешный вход обнулил счетчик: четыре новые ошибки не блокируют. */
    for (i = 0; i < 4; ++i) {
        MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "bob", "wrongpass", now + 601));
    }
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "bob", "Secret123", now + 601));
}

/* [security] Reset token одноразовый и истекает через 15 минут. */
static void test_auth_reset_token_single_use_and_expiry(void) {
    us_auth_t auth;
    char token[US_TOKEN_MAX];

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "dave", "Secret123", "d@example.com"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "dave", 0, token, sizeof(token)));
    MT_ASSERT_TRUE(token[0] != '\0');

    MT_ASSERT_INT_EQ(US_ERR_AUTH,
                     us_auth_reset_password(&auth, "dave", "deadbeef", "NewPass123", 10));
    MT_ASSERT_INT_EQ(US_OK, us_auth_reset_password(&auth, "dave", token, "NewPass123", 10));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "dave", "NewPass123", 10));

    /* Повторное использование того же токена запрещено. */
    MT_ASSERT_INT_EQ(US_ERR_AUTH,
                     us_auth_reset_password(&auth, "dave", token, "Other12345", 20));

    /* Токен, выданный в момент 30, через 901 секунду уже недействителен. */
    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "dave", 30, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_AUTH,
                     us_auth_reset_password(&auth, "dave", token, "Other12345", 931));
}

/* [security] Токен не должен переполнять буфер вызывающего кода. */
static void test_auth_reset_token_respects_buffer_size(void) {
    us_auth_t auth;
    struct {
        char token[8];
        unsigned char guard[8];
    } buffer;
    unsigned char expected_guard[8];

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "erin", "Secret123", "e@example.com"));

    memset(&buffer, 0x7f, sizeof(buffer));
    memset(expected_guard, 0x7f, sizeof(expected_guard));

    MT_ASSERT_INT_EQ(US_ERR_RANGE,
                     us_auth_issue_reset(&auth, "erin", 0, buffer.token, sizeof(buffer.token)));
    MT_ASSERT_MEM_EQ(expected_guard, buffer.guard, sizeof(expected_guard));
}

/* ------------------------------------------------------------------ order */

/* [state transition] Разрешенный путь NEW -> PAID -> SHIPPED. */
static void test_order_legal_transitions(void) {
    us_product_t a;
    us_product_t b;
    us_cart_t cart;
    us_order_t order;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&a, "A", "A", 1000, 5));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&b, "B", "B", 500, 5));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 1));
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 7, "student", &cart, NULL, 0, 2000));

    MT_ASSERT_INT_EQ(US_ORDER_NEW, order.status);
    MT_ASSERT_INT_EQ(7, order.id);
    MT_ASSERT_STR_EQ("student", order.username);
    MT_ASSERT_INT_EQ(2, order.cart.count);
    MT_ASSERT_INT_EQ(3499, order.price.total);

    MT_ASSERT_INT_EQ(US_OK, us_order_pay(&order));
    MT_ASSERT_INT_EQ(US_ORDER_PAID, order.status);
    MT_ASSERT_INT_EQ(US_OK, us_order_ship(&order));
    MT_ASSERT_INT_EQ(US_ORDER_SHIPPED, order.status);
}

/* [state transition] Запрещенные переходы отвергаются, состояние не меняется. */
static void test_order_forbidden_transitions(void) {
    us_product_t product;
    us_order_t order;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "A", 1000, 10));

    MT_ASSERT_INT_EQ(US_OK, create_order_with_one(&order, &product, 1, 2));
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_ship(&order)); /* NEW -> SHIPPED */
    MT_ASSERT_INT_EQ(US_ORDER_NEW, order.status);

    MT_ASSERT_INT_EQ(US_OK, us_order_pay(&order));
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_cancel(&order)); /* PAID -> CANCELLED */
    MT_ASSERT_INT_EQ(US_ORDER_PAID, order.status);

    MT_ASSERT_INT_EQ(US_OK, us_order_ship(&order));
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_pay(&order)); /* SHIPPED -> PAID */
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_cancel(&order)); /* SHIPPED -> CANCELLED */
    MT_ASSERT_INT_EQ(US_ORDER_SHIPPED, order.status);

    MT_ASSERT_INT_EQ(US_OK, create_order_with_one(&order, &product, 1, 3));
    MT_ASSERT_INT_EQ(US_OK, us_order_cancel(&order));
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_ship(&order)); /* CANCELLED -> SHIPPED */
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_pay(&order)); /* CANCELLED -> PAID */
    MT_ASSERT_INT_EQ(US_ORDER_CANCELLED, order.status);
}

/* [failure injection] Ошибка резервирования второй строки откатывает первую. */
static void test_order_rolls_back_on_reservation_failure(void) {
    us_product_t a;
    us_product_t b;
    us_cart_t cart;
    us_order_t order;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&a, "A", "A", 1000, 5));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&b, "B", "B", 1000, 0));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 1));

    MT_ASSERT_INT_EQ(US_ERR_STOCK,
                     us_order_create(&order, 1, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(5, a.stock);
    MT_ASSERT_INT_EQ(0, b.stock);
    MT_ASSERT_INT_EQ(2, cart.count);
}

/* ---------------------------------------------------------------- storage */

/* [malformed] Поврежденный файл отвергается и не затирает актуальные данные. */
static void test_storage_rejects_corrupted_file(void) {
    char dir[64];
    char path[192];
    const unsigned char junk[8] = {0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f, 0x7f};
    us_repository_t repo;
    us_repository_t target;
    us_product_t product;
    us_product_t keep;
    int rc;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    snprintf(path, sizeof(path), "%s/repo.bin", dir);

    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "Item", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, path));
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

/* [boundary] search не пишет больше capacity результатов. */
static void test_storage_search_respects_capacity(void) {
    us_repository_t repo;
    us_product_t product;
    struct {
        us_product_t items[2];
        unsigned char guard[8];
    } results;
    unsigned char expected_guard[8];
    size_t found;

    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "W1", "Widget A", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "W2", "Widget B", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "W3", "Widget C", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));

    memset(&results, 0, sizeof(results));
    memset(results.guard, 0x5a, sizeof(results.guard));
    memset(expected_guard, 0x5a, sizeof(expected_guard));

    found = us_repository_search(&repo, "Widget", results.items, 2);
    MT_ASSERT_INT_EQ(2, found);
    MT_ASSERT_STR_EQ("Widget A", results.items[0].name);
    MT_ASSERT_STR_EQ("Widget B", results.items[1].name);
    MT_ASSERT_MEM_EQ(expected_guard, results.guard, sizeof(expected_guard));
}

/* ------------------------------------------------------------------ files */

/* [malformed] Слишком длинная строка отвергается без переполнения буфера. */
static void test_files_parse_rejects_oversized_line(void) {
    us_product_t product;
    const char *valid = "SKU-1,Keyboard,1000,5";
    char long_name[121];
    char line[192];

    MT_ASSERT_INT_EQ(US_OK, us_parse_product_line((const uint8_t *)valid, strlen(valid), &product));
    MT_ASSERT_STR_EQ("SKU-1", product.sku);
    MT_ASSERT_STR_EQ("Keyboard", product.name);
    MT_ASSERT_INT_EQ(1000, product.price_cents);
    MT_ASSERT_INT_EQ(5, product.stock);

    memset(long_name, 'N', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    snprintf(line, sizeof(line), "SKU-1,%s,1000,5", long_name);
    MT_ASSERT_INT_EQ(US_ERR_FORMAT,
                     us_parse_product_line((const uint8_t *)line, strlen(line), &product));
}

/* [security] CSV: кавычки/разделители экранируются, формульные префиксы нейтрализуются. */
static void test_files_csv_neutralizes_formulas_and_quotes(void) {
    char dir[64];
    char path[192];
    char content[4096];
    us_repository_t repo;
    us_product_t product;
    int rc;
    size_t length;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    snprintf(path, sizeof(path), "%s/products.csv", dir);

    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "=SUM(A1)", "Widget, \"Pro\"", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));

    rc = us_export_csv(&repo, dir, "products.csv");
    length = read_text(path, content, sizeof(content));
    remove(path);
    rmdir(dir);

    MT_ASSERT_INT_EQ(US_OK, rc);
    MT_ASSERT_TRUE(length > 0);
    MT_ASSERT_TRUE(strstr(content, "\n=") == NULL);
    MT_ASSERT_TRUE(strstr(content, "\n+") == NULL);
    MT_ASSERT_TRUE(strstr(content, "\n-") == NULL);
    MT_ASSERT_TRUE(strstr(content, "\n@") == NULL);
    MT_ASSERT_TRUE(strstr(content, "Widget, \"Pro\"") == NULL);
    MT_ASSERT_TRUE(strstr(content, "\"Widget, \"\"") != NULL);
}

/* [security] Имя файла не должно позволять выход из каталога экспорта. */
static void test_files_export_rejects_path_traversal(void) {
    char dir[64];
    char sub[96];
    char escaped[128];
    us_repository_t repo;
    int rc;
    int escaped_exists;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    snprintf(sub, sizeof(sub), "%s/sub", dir);
    snprintf(escaped, sizeof(escaped), "%s/escaped.csv", dir);
    MT_ASSERT_INT_EQ(0, mkdir(sub, 0700));

    us_repository_init(&repo);
    rc = us_export_csv(&repo, sub, "../escaped.csv");
    escaped_exists = access(escaped, F_OK) == 0;
    if (escaped_exists) {
        remove(escaped);
    }
    rmdir(sub);
    rmdir(dir);

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, rc);
    MT_ASSERT_TRUE(!escaped_exists);
}

/* [security] Копирование через файловый API: shell-метасимволы не исполняются. */
static void test_files_backup_does_not_invoke_shell(void) {
    char dir[64];
    char source[128];
    char destination[128];
    char marker[128];
    char malicious[192];
    int rc;
    int marker_exists;
    int destination_exists;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    snprintf(source, sizeof(source), "%s/source.txt", dir);
    snprintf(destination, sizeof(destination), "%s/out.txt", dir);
    snprintf(marker, sizeof(marker), "%s/pwned", dir);
    MT_ASSERT_INT_EQ(0, write_bytes(source, "payload", 7));

    snprintf(malicious, sizeof(malicious), "%s; touch %s", destination, marker);
    rc = us_backup_file(source, malicious);
    marker_exists = access(marker, F_OK) == 0;
    destination_exists = access(destination, F_OK) == 0;

    remove(source);
    remove(destination);
    remove(marker);
    rmdir(dir);

    MT_ASSERT_TRUE(!marker_exists);
    MT_ASSERT_TRUE(destination_exists || rc != US_OK);
}

int main(int argc, char **argv) {
    mt_filter = (argc > 1) ? argv[1] : NULL;

    MT_RUN(test_product_init_rejects_malformed_input);
    MT_RUN(test_product_reserve_stock_boundary);
    MT_RUN(test_product_release_rejects_negative_quantity);

    MT_RUN(test_cart_add_accumulates_same_sku);
    MT_RUN(test_cart_rejects_overflowing_capacity);
    MT_RUN(test_cart_subtotal_uses_wide_arithmetic);

    MT_RUN(test_pricing_save10_threshold);
    MT_RUN(test_pricing_fixed5_never_negative);
    MT_RUN(test_pricing_vip_applies_after_coupon);
    MT_RUN(test_pricing_tax_after_discounts);
    MT_RUN(test_pricing_free_shipping_threshold);

    MT_RUN(test_auth_password_policy_boundary);
    MT_RUN(test_auth_username_normalized_and_unique);
    MT_RUN(test_auth_lockout_after_five_failures);
    MT_RUN(test_auth_reset_token_single_use_and_expiry);
    MT_RUN(test_auth_reset_token_respects_buffer_size);

    MT_RUN(test_order_legal_transitions);
    MT_RUN(test_order_forbidden_transitions);
    MT_RUN(test_order_rolls_back_on_reservation_failure);

    MT_RUN(test_storage_rejects_corrupted_file);
    MT_RUN(test_storage_search_respects_capacity);

    MT_RUN(test_files_parse_rejects_oversized_line);
    MT_RUN(test_files_csv_neutralizes_formulas_and_quotes);
    MT_RUN(test_files_export_rejects_path_traversal);
    MT_RUN(test_files_backup_does_not_invoke_shell);

    return MT_RESULT();
}