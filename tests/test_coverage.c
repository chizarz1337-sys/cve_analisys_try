/*
 * Тесты для повышения покрытия (coverage-focused).
 *
 * Набор намеренно не трогает:
 *   - src/main.c (вне поверхности атаки);
 *   - us_cart_remove (оставлен как значимый непокрытый путь);
 *   - откат us_order_create при ошибке us_calculate_total
 *     (оставлен как значимый непокрытый путь).
 *
 * Цель — ветви обработки ошибок и malformed-данные:
 *   product/pricing/cart/order: NULL и недопустимые аргументы;
 *   auth: NULL, пустой/длинный username, неизвестный пользователь,
 *         ошибки reset-токена;
 *   files: NULL, path traversal, fopen-fail, CSV-префиксы и кавычки;
 *   storage: повреждённые файлы, put/update/find/search, save/load errors.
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
#include "unishop/pricing.h"
#include "unishop/product.h"
#include "unishop/storage.h"

static int make_temp_dir(char *path, size_t size) {
    if (snprintf(path, size, "/tmp/unishop-cov-XXXXXX") >= (int)size) {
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

/* ------------------------------------------------- product / pricing / cart */

static void test_coverage_product_and_pricing_arguments(void) {
    us_product_t product;
    us_product_t other;
    us_cart_t cart;
    us_price_t price;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "A", 100, 1));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(NULL, "A", "A", 100, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&other, NULL, "A", 100, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&other, "A", NULL, 100, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&other, "A", "A", -1, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&other, "A", "A", 100, -1));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_reserve(NULL, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_reserve(&product, -1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_release(NULL, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_release(&product, -1));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_calculate_total(NULL, NULL, 0, 0, &price));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_calculate_total(&cart, NULL, 0, 0, NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_calculate_total(&cart, NULL, 0, -1, &price));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_calculate_total(&cart, NULL, 0, 10001, &price));
}

static void test_coverage_cart_arguments(void) {
    us_product_t product;
    us_cart_t cart;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "A", 100, 1));
    us_cart_init(&cart);

    us_cart_init(NULL);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(NULL, &product, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(&cart, NULL, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(&cart, &product, -1));
    MT_ASSERT_INT_EQ(0, us_cart_subtotal(NULL));
    us_cart_clear(NULL);
}

/* ------------------------------------------------------------------- auth */

static void test_coverage_auth_error_paths(void) {
    us_auth_t auth;
    char token[US_TOKEN_MAX];
    char long_name[64];

    us_auth_init(&auth);
    us_auth_init(NULL);
    memset(long_name, 'a', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(NULL, "u", "Secret123", "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, NULL, "Secret123", "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "u", NULL, "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "u", "Secret123", NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "", "Secret123", "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, long_name, "Secret123", "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "user", "short", "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "user", "abcdefgh", "e"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "user", "Secret123", "e"));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(NULL, "user", "Secret123", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(&auth, NULL, "Secret123", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(&auth, "user", NULL, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(&auth, "", "Secret123", 0));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "ghost", "Secret123", 0));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(NULL, "user", 0, token,
                                                         sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(&auth, NULL, 0, token,
                                                          sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(&auth, "user", 0, NULL,
                                                          sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(&auth, "", 0, token,
                                                          sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_NOT_FOUND, us_auth_issue_reset(&auth, "ghost", 0, token,
                                                           sizeof(token)));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(NULL, "user", "t",
                                                             "NewPass123", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, NULL, "t",
                                                             "NewPass123", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, "user", NULL,
                                                             "NewPass123", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, "user", "t",
                                                             NULL, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, "", "t",
                                                             "NewPass123", 0));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "ghost", "t",
                                                         "NewPass123", 0));
}

/* ------------------------------------------------------------------ order */

static void test_coverage_order_arguments(void) {
    us_product_t product;
    us_cart_t cart;
    us_order_t order;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "A", 100, 1));
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT,
                     us_order_create(NULL, 1, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT,
                     us_order_create(&order, 1, NULL, &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT,
                     us_order_create(&order, 1, "student", NULL, NULL, 0, 0));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_pay(NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_ship(NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_cancel(NULL));
}

/* ------------------------------------------------------------------ files */

static void test_coverage_files_errors(void) {
    char dir[64];
    char path[192];
    char source[192];
    char destination[192];
    us_repository_t repo;
    us_product_t product;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A-1", "Item", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(NULL, dir, "x.csv"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, NULL, "x.csv"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, dir, NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, dir, ""));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, dir, ".."));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, dir, "../x.csv"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, dir, "a/b.csv"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, dir, "a\\b.csv"));

    snprintf(path, sizeof(path), "%s/no-such-dir", dir);
    MT_ASSERT_INT_EQ(US_ERR_IO, us_export_csv(&repo, path, "x.csv"));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_backup_file(NULL, path));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_backup_file("x", NULL));

    snprintf(source, sizeof(source), "%s/source.txt", dir);
    snprintf(destination, sizeof(destination), "%s/out.txt", dir);
    MT_ASSERT_INT_EQ(0, write_bytes(source, "payload", 7));
    snprintf(path, sizeof(path), "%s/missing-source.txt", dir);
    MT_ASSERT_INT_EQ(US_ERR_IO, us_backup_file(path, destination));
    snprintf(path, sizeof(path), "%s/no-such-dir/out.txt", dir);
    MT_ASSERT_INT_EQ(US_ERR_IO, us_backup_file(source, path));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_parse_product_line(NULL, 0, &product));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT,
                     us_parse_product_line((const uint8_t *)"x", 1, NULL));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT,
                     us_parse_product_line((const uint8_t *)"", 0, &product));

    remove(source);
    remove(destination);
    rmdir(dir);
}

static void test_coverage_files_csv_prefixes(void) {
    char dir[64];
    char path[192];
    char content[4096];
    us_repository_t repo;
    us_product_t product;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    snprintf(path, sizeof(path), "%s/prefix.csv", dir);
    us_repository_init(&repo);

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "=1", "Item", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "+2", "Item", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "-3", "Item", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "@4", "Item", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "P-5", "A,\"B\"", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));

    MT_ASSERT_INT_EQ(US_OK, us_export_csv(&repo, dir, "prefix.csv"));
    MT_ASSERT_TRUE(read_text(path, content, sizeof(content)) > 0);

    MT_ASSERT_TRUE(strstr(content, "\"'=1\"") != NULL);
    MT_ASSERT_TRUE(strstr(content, "\"'+2\"") != NULL);
    MT_ASSERT_TRUE(strstr(content, "\"'-3\"") != NULL);
    MT_ASSERT_TRUE(strstr(content, "\"'@4\"") != NULL);
    MT_ASSERT_TRUE(strstr(content, "\"A,\"\"B\"\"\"") != NULL);

    remove(path);
    rmdir(dir);
}

/* ---------------------------------------------------------------- storage */

static void test_coverage_storage_corrupted_files(void) {
    char dir[64];
    char path[192];
    us_repository_t repo;
    us_product_t product;
    FILE *file;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A-1", "Item", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_load(NULL, dir));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_load(&repo, NULL));

    snprintf(path, sizeof(path), "%s/missing.bin", dir);
    MT_ASSERT_INT_EQ(US_ERR_IO, us_repository_load(&repo, path));

    snprintf(path, sizeof(path), "%s/empty.bin", dir);
    MT_ASSERT_INT_EQ(0, write_bytes(path, "", 0));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));
    remove(path);

    snprintf(path, sizeof(path), "%s/short.bin", dir);
    MT_ASSERT_INT_EQ(0, write_bytes(path, "\x50\x55", 2));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));
    remove(path);

    snprintf(path, sizeof(path), "%s/bad-magic.bin", dir);
    file = fopen(path, "wb");
    MT_ASSERT_TRUE(file != NULL);
    put_u32(file, 0u);
    MT_ASSERT_INT_EQ(0, fclose(file));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));
    remove(path);

    snprintf(path, sizeof(path), "%s/bad-version.bin", dir);
    file = fopen(path, "wb");
    MT_ASSERT_TRUE(file != NULL);
    put_u32(file, 0x55534f50u);
    put_u32(file, 99u);
    MT_ASSERT_INT_EQ(0, fclose(file));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));
    remove(path);

    snprintf(path, sizeof(path), "%s/bad-count.bin", dir);
    file = fopen(path, "wb");
    MT_ASSERT_TRUE(file != NULL);
    put_u32(file, 0x55534f50u);
    put_u32(file, 1u);
    put_u32(file, 33u);
    MT_ASSERT_INT_EQ(0, fclose(file));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));
    remove(path);

    snprintf(path, sizeof(path), "%s/bad-sku-length.bin", dir);
    file = fopen(path, "wb");
    MT_ASSERT_TRUE(file != NULL);
    put_u32(file, 0x55534f50u);
    put_u32(file, 1u);
    put_u32(file, 1u);
    put_u16(file, US_SKU_MAX);
    put_u16(file, 1u);
    put_i64(file, 100);
    put_i32(file, 1);
    MT_ASSERT_INT_EQ(0, fclose(file));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));
    remove(path);

    snprintf(path, sizeof(path), "%s/bad-name-length.bin", dir);
    file = fopen(path, "wb");
    MT_ASSERT_TRUE(file != NULL);
    put_u32(file, 0x55534f50u);
    put_u32(file, 1u);
    put_u32(file, 1u);
    put_u16(file, 1u);
    put_u16(file, US_NAME_MAX);
    put_i64(file, 100);
    put_i32(file, 1);
    MT_ASSERT_INT_EQ(0, fclose(file));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));
    remove(path);

    snprintf(path, sizeof(path), "%s/invalid-product.bin", dir);
    file = fopen(path, "wb");
    MT_ASSERT_TRUE(file != NULL);
    put_u32(file, 0x55534f50u);
    put_u32(file, 1u);
    put_u32(file, 1u);
    put_u16(file, 0u);
    put_u16(file, 1u);
    put_i64(file, 100);
    put_i32(file, 1);
    fputc('X', file);
    MT_ASSERT_INT_EQ(0, fclose(file));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));
    remove(path);

    snprintf(path, sizeof(path), "%s/trailing.bin", dir);
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, path));
    file = fopen(path, "ab");
    MT_ASSERT_TRUE(file != NULL);
    fputc('X', file);
    MT_ASSERT_INT_EQ(0, fclose(file));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));
    remove(path);

    rmdir(dir);
}

static void test_coverage_storage_operations(void) {
    char dir[64];
    char path[192];
    us_repository_t repo;
    us_product_t first;
    us_product_t second;
    us_product_t update;
    const us_product_t *found_ptr;
    us_product_t results[2];
    size_t found_count;

    MT_ASSERT_INT_EQ(0, make_temp_dir(dir, sizeof(dir)));
    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&first, "A-1", "Item", 100, 1));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&second, "B-2", "Item", 200, 2));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(NULL, &first));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(&repo, NULL));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &first));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &second));
    MT_ASSERT_INT_EQ(2, repo.count);

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&update, "A-1", "Updated", 150, 7));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &update));
    MT_ASSERT_INT_EQ(2, repo.count);
    found_ptr = us_repository_find(&repo, "A-1");
    MT_ASSERT_TRUE(found_ptr != NULL);
    MT_ASSERT_STR_EQ("Updated", found_ptr->name);
    MT_ASSERT_INT_EQ(150, found_ptr->price_cents);
    MT_ASSERT_INT_EQ(7, found_ptr->stock);

    MT_ASSERT_TRUE(us_repository_find(NULL, "A-1") == NULL);
    MT_ASSERT_TRUE(us_repository_find(&repo, NULL) == NULL);
    MT_ASSERT_TRUE(us_repository_find(&repo, "NOPE") == NULL);

    found_count = us_repository_search(&repo, "Item", results, 2);
    MT_ASSERT_INT_EQ(1, found_count);
    found_count = us_repository_search(NULL, "Item", results, 2);
    MT_ASSERT_INT_EQ(0, found_count);
    found_count = us_repository_search(&repo, NULL, results, 2);
    MT_ASSERT_INT_EQ(0, found_count);
    found_count = us_repository_search(&repo, "Item", NULL, 2);
    MT_ASSERT_INT_EQ(0, found_count);

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_save(NULL, dir));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_save(&repo, NULL));
    snprintf(path, sizeof(path), "%s/no-such-dir/repo.bin", dir);
    MT_ASSERT_INT_EQ(US_ERR_IO, us_repository_save(&repo, path));
    snprintf(path, sizeof(path), "%s/repo.bin", dir);
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, path));
    remove(path);

    rmdir(dir);
}

int main(int argc, char **argv) {
    mt_filter = (argc > 1) ? argv[1] : NULL;

    MT_RUN(test_coverage_product_and_pricing_arguments);
    MT_RUN(test_coverage_cart_arguments);
    MT_RUN(test_coverage_auth_error_paths);
    MT_RUN(test_coverage_order_arguments);
    MT_RUN(test_coverage_files_errors);
    MT_RUN(test_coverage_files_csv_prefixes);
    MT_RUN(test_coverage_storage_corrupted_files);
    MT_RUN(test_coverage_storage_operations);

    return MT_RESULT();
}