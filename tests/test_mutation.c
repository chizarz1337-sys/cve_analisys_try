/*
 * Тесты, усиливающие набор под выживших мутантов Mull.
 *
 * Каждый тест привязан к конкретному выжившему мутанту:
 *   auth.c:31    ge_to_gt      — граница длины username
 *   auth.c:162   gt_to_ge      — граница срока reset-токена
 *   auth.c:51    pre_inc       — поиск второго пользователя
 *   cart.c:16    pre_inc       — повторное добавление при двух строках
 *   cart.c:36-39 remove        — удаление первой/средней/последней/отсутствующей
 *   order.c:17   pre_inc       — откат двух зарезервированных строк
 *   files.c:105  ge_to_gt      — граница размера строки парсера (95/96)
 *   product.c:21 sub_to_add    — SKU с ведущими пробелами
 *   storage.c:150 gt_to_ge     — загрузка ровно 32 товаров
 *   storage.c:173 ge_to_gt     — name_length == US_NAME_MAX
 */

#include "minitest.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "unishop/auth.h"
#include "unishop/cart.h"
#include "unishop/files.h"
#include "unishop/order.h"
#include "unishop/product.h"
#include "unishop/storage.h"

static int make_temp_dir(char *path, size_t size) {
    if (snprintf(path, size, "/tmp/unishop-mut-XXXXXX") >= (int)size) {
        return -1;
    }
    return mkdtemp(path) ? 0 : -1;
}

static void put_u32(FILE *file, uint32_t value) {
    fwrite(&value, sizeof(value), 1, file);
}

static void put_u16(FILE *file, uint16_t value) {
    fwrite(&value, sizeof(value), 1, file);
}

static void put_i64(FILE *file, int64_t value) {
    fwrite(&value, sizeof(value), 1, file);
}

static void put_i32(FILE *file, int32_t value) {
    fwrite(&value, sizeof(value), 1, file);
}

static void test_mutation_auth_username_length(void) {
    us_auth_t auth;
    char name31[32];
    char name32[33];

    memset(name31, 'a', sizeof(name31) - 1);
    name31[sizeof(name31) - 1] = '\0';
    memset(name32, 'b', sizeof(name32) - 1);
    name32[sizeof(name32) - 1] = '\0';

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, name31, "Secret123", "e@x"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT,
                     us_auth_register(&auth, name32, "Secret123", "e@x"));
}

static void test_mutation_auth_reset_expiry_boundary(void) {
    us_auth_t auth;
    char token[US_TOKEN_MAX];

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "dave", "Secret123", "e@x"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "dave", 0, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_OK,
                     us_auth_reset_password(&auth, "dave", token, "NewPass123", 900));
}

static void test_mutation_auth_second_user_lookup(void) {
    us_auth_t auth;

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "first", "Secret123", "e@x"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "second", "Secret123", "e@x"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "second", "Secret123", 0));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "ghost", "Secret123", 0));
}

static void test_mutation_cart_readd_with_two_lines(void) {
    us_product_t a;
    us_product_t b;
    us_cart_t cart;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&a, "A", "A", 100, 10));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&b, "B", "B", 200, 10));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 2));

    MT_ASSERT_INT_EQ(2, cart.count);
    MT_ASSERT_STR_EQ("B", cart.lines[0].product->sku);
    MT_ASSERT_INT_EQ(1, cart.lines[0].quantity);
    MT_ASSERT_STR_EQ("A", cart.lines[1].product->sku);
    MT_ASSERT_INT_EQ(3, cart.lines[1].quantity);
    MT_ASSERT_INT_EQ(500, us_cart_subtotal(&cart));
}

static void test_mutation_cart_remove_positions(void) {
    us_product_t a;
    us_product_t b;
    us_product_t c;
    us_cart_t cart;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&a, "A", "A", 100, 10));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&b, "B", "B", 200, 10));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&c, "C", "C", 300, 10));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &c, 1));

    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, "B"));
    MT_ASSERT_INT_EQ(2, cart.count);
    MT_ASSERT_STR_EQ("A", cart.lines[0].product->sku);
    MT_ASSERT_STR_EQ("C", cart.lines[1].product->sku);
    MT_ASSERT_INT_EQ(400, us_cart_subtotal(&cart));

    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, "X"));
    MT_ASSERT_INT_EQ(2, cart.count);

    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, "A"));
    MT_ASSERT_INT_EQ(1, cart.count);
    MT_ASSERT_STR_EQ("C", cart.lines[0].product->sku);

    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, "C"));
    MT_ASSERT_INT_EQ(0, cart.count);
    MT_ASSERT_INT_EQ(0, us_cart_subtotal(&cart));
}

static void test_mutation_order_rollback_two_lines(void) {
    us_product_t a;
    us_product_t b;
    us_product_t c;
    us_cart_t cart;
    us_order_t order;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&a, "A", "A", 100, 5));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&b, "B", "B", 100, 5));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&c, "C", "C", 100, 0));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &c, 1));

    MT_ASSERT_INT_EQ(US_ERR_STOCK,
                     us_order_create(&order, 1, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(5, a.stock);
    MT_ASSERT_INT_EQ(5, b.stock);
    MT_ASSERT_INT_EQ(0, c.stock);
    MT_ASSERT_INT_EQ(3, cart.count);
}

static void test_mutation_files_parse_size_boundary(void) {
    char sku[US_SKU_MAX];
    char name[US_NAME_MAX];
    char line[128];
    us_product_t product;

    memset(sku, 'S', sizeof(sku) - 1);
    sku[sizeof(sku) - 1] = '\0';
    memset(name, 'N', sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';

    /* 15 + 1 + 63 + 1 + 13 + 1 + 1 = 95 */
    snprintf(line, sizeof(line), "%s,%s,%s,1", sku, name, "1234567890123");
    MT_ASSERT_INT_EQ(95, strlen(line));
    MT_ASSERT_INT_EQ(US_OK,
                     us_parse_product_line((const uint8_t *)line, strlen(line), &product));

    /* 96 байт — уже за границей buffer[96] */
    snprintf(line, sizeof(line), "%s,%s,%s,1", sku, name, "12345678901234");
    MT_ASSERT_INT_EQ(96, strlen(line));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT,
                     us_parse_product_line((const uint8_t *)line, strlen(line), &product));
}

static void test_mutation_product_sku_leading_spaces(void) {
    us_product_t product;
    MT_ASSERT_INT_EQ(US_OK,
                     us_product_init(&product, "        ABCDEFG", "Item", 100, 1));
    MT_ASSERT_STR_EQ("ABCDEFG", product.sku);
}

static void test_mutation_storage_max_products(void) {
    char dir[64];
    char path[192];
    us_repository_t repo;
    us_repository_t loaded;
    us_product_t product;
    char sku[US_SKU_MAX];
    size_t i;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    snprintf(path, sizeof(path), "%s/repo.bin", dir);
    us_repository_init(&repo);
    for (i = 0; i < US_PRODUCTS_MAX; ++i) {
        snprintf(sku, sizeof(sku), "S%02zu", i);
        MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, sku, "Item", 100, 1));
        MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    }
    MT_ASSERT_INT_EQ(US_PRODUCTS_MAX, repo.count);
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, path));

    us_repository_init(&loaded);
    MT_ASSERT_INT_EQ(US_OK, us_repository_load(&loaded, path));
    MT_ASSERT_INT_EQ(US_PRODUCTS_MAX, loaded.count);
    MT_ASSERT_STR_EQ("S00", loaded.products[0].sku);
    MT_ASSERT_STR_EQ("S31", loaded.products[US_PRODUCTS_MAX - 1].sku);

    remove(path);
    rmdir(dir);
}

static void test_mutation_storage_name_length_limit(void) {
    char dir[64];
    char path[192];
    us_repository_t repo;
    FILE *file;
    size_t i;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    snprintf(path, sizeof(path), "%s/bad-name.bin", dir);

    file = fopen(path, "wb");
    MT_ASSERT_TRUE(file != NULL);
    put_u32(file, 0x55534f50u);
    put_u32(file, 1u);
    put_u32(file, 1u);
    put_u16(file, 1u);
    put_u16(file, US_NAME_MAX);
    put_i64(file, 100);
    put_i32(file, 1);
    fputc('A', file);
    for (i = 0; i < US_NAME_MAX; ++i) {
        fputc('N', file);
    }
    MT_ASSERT_INT_EQ(0, fclose(file));

    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));

    remove(path);
    rmdir(dir);
}

int main(int argc, char **argv) {
    mt_filter = (argc > 1) ? argv[1] : NULL;

    MT_RUN(test_mutation_auth_username_length);
    MT_RUN(test_mutation_auth_reset_expiry_boundary);
    MT_RUN(test_mutation_auth_second_user_lookup);
    MT_RUN(test_mutation_cart_readd_with_two_lines);
    MT_RUN(test_mutation_cart_remove_positions);
    MT_RUN(test_mutation_order_rollback_two_lines);
    MT_RUN(test_mutation_files_parse_size_boundary);
    MT_RUN(test_mutation_product_sku_leading_spaces);
    MT_RUN(test_mutation_storage_max_products);
    MT_RUN(test_mutation_storage_name_length_limit);

    return MT_RESULT();
}