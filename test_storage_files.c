#include "minitest.h"
#include "test_util.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "unishop/files.h"
#include "unishop/storage.h"

static void put_u32(uint8_t *buffer, size_t offset, uint32_t value) {
    buffer[offset] = (uint8_t)(value & 0xffU);
    buffer[offset + 1] = (uint8_t)((value >> 8) & 0xffU);
    buffer[offset + 2] = (uint8_t)((value >> 16) & 0xffU);
    buffer[offset + 3] = (uint8_t)((value >> 24) & 0xffU);
}

static void put_i32(uint8_t *buffer, size_t offset, int32_t value) {
    put_u32(buffer, offset, (uint32_t)value);
}

static void put_i64(uint8_t *buffer, size_t offset, int64_t value) {
    put_u32(buffer, offset, (uint32_t)((uint64_t)value & 0xffffffffULL));
    put_u32(buffer, offset + 4, (uint32_t)((uint64_t)value >> 32));
}

static void make_storage_header(uint8_t *buffer, uint32_t magic, uint32_t version,
                                uint32_t count) {
    put_u32(buffer, 0, magic);
    put_u32(buffer, 4, version);
    put_u32(buffer, 8, count);
}

static void assert_load_is_rejected(const char *directory, const uint8_t *data, size_t size) {
    char path[1024];
    us_repository_t repo;
    us_product_t sentinel;

    snprintf(path, sizeof(path), "%s/broken.bin", directory);
    MT_ASSERT_INT_EQ(0, test_write_file(path, data, size));

    us_repository_init(&repo);
    test_make_product(&sentinel, "KEEP", "Keep", 100, 1);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &sentinel));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&repo, path));
    MT_ASSERT_INT_EQ(1, repo.count);
    MT_ASSERT_STR_EQ("KEEP", repo.products[0].sku);
}

static void test_storage_put_and_find(void) {
    us_repository_t repo;
    us_product_t product;

    us_repository_init(&repo);
    test_make_product(&product, "A-1", "Keyboard", 2000, 5);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(1, repo.count);
    MT_ASSERT_NOT_NULL(us_repository_find(&repo, "A-1"));
    MT_ASSERT_STR_EQ("Keyboard", us_repository_find(&repo, "A-1")->name);
    MT_ASSERT_NULL(us_repository_find(&repo, "MISSING"));
}

static void test_storage_capacity_table(void) {
    us_repository_t repo;
    us_product_t product;
    char sku[8];
    size_t i;

    us_repository_init(&repo);
    for (i = 0; i < US_PRODUCTS_MAX; ++i) {
        snprintf(sku, sizeof(sku), "P%02zu", i);
        test_make_product(&product, sku, "Product", 100, 1);
        MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    }
    MT_ASSERT_INT_EQ(US_PRODUCTS_MAX, repo.count);
    test_make_product(&product, "OVER", "Product", 100, 1);
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_PRODUCTS_MAX, repo.count);
}

static void test_storage_rejects_invalid_product(void) {
    us_repository_t repo;
    us_product_t product;

    us_repository_init(&repo);
    test_make_product(&product, "A", "A", 100, 1);
    product.price_cents = -1;
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(0, repo.count);
}

static void test_storage_search_respects_capacity(void) {
    us_repository_t repo;
    us_product_t products[3];
    us_product_t results[3];

    us_repository_init(&repo);
    test_make_product(&products[0], "A", "Apple", 100, 1);
    test_make_product(&products[1], "B", "Apricot", 100, 1);
    test_make_product(&products[2], "C", "Avocado", 100, 1);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &products[0]));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &products[1]));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &products[2]));

    MT_ASSERT_INT_EQ(2, us_repository_search(&repo, "Ap", results, 3));
    MT_ASSERT_INT_EQ(1, us_repository_search(&repo, "Ap", results, 1));
    MT_ASSERT_STR_EQ("Apple", results[0].name);
    MT_ASSERT_INT_EQ(0, us_repository_search(&repo, "Ap", NULL, 0));
    MT_ASSERT_INT_EQ(0, us_repository_search(NULL, "Ap", results, 3));
}

static void test_storage_save_load_roundtrip(void) {
    char *directory = test_temp_dir();
    char path[1024];
    us_repository_t repo;
    us_repository_t loaded;
    us_product_t a;
    us_product_t b;

    MT_ASSERT_NOT_NULL(directory);
    snprintf(path, sizeof(path), "%s/products.bin", directory);

    us_repository_init(&repo);
    test_make_product(&a, "A", "Alpha", 1000, 5);
    test_make_product(&b, "B", "Beta", 2500, 2);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &a));
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &b));
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, path));

    us_repository_init(&loaded);
    MT_ASSERT_INT_EQ(US_OK, us_repository_load(&loaded, path));
    MT_ASSERT_INT_EQ(2, loaded.count);
    MT_ASSERT_STR_EQ("A", loaded.products[0].sku);
    MT_ASSERT_STR_EQ("Alpha", loaded.products[0].name);
    MT_ASSERT_INT64_EQ(1000, loaded.products[0].price_cents);
    MT_ASSERT_INT_EQ(5, loaded.products[0].stock);
    MT_ASSERT_STR_EQ("B", loaded.products[1].sku);
    MT_ASSERT_INT64_EQ(2500, loaded.products[1].price_cents);

    test_remove_dir(directory);
    free(directory);
}

static void test_storage_load_missing_keeps_repository(void) {
    char *directory = test_temp_dir();
    char path[1024];
    us_repository_t repo;
    us_product_t product;

    MT_ASSERT_NOT_NULL(directory);
    snprintf(path, sizeof(path), "%s/missing.bin", directory);
    us_repository_init(&repo);
    test_make_product(&product, "KEEP", "Keep", 100, 1);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_ERR_IO, us_repository_load(&repo, path));
    MT_ASSERT_INT_EQ(1, repo.count);
    MT_ASSERT_STR_EQ("KEEP", repo.products[0].sku);

    test_remove_dir(directory);
    free(directory);
}

static void test_storage_corrupted_files(void) {
    char *directory = test_temp_dir();
    uint8_t data[256];
    size_t size;

    MT_ASSERT_NOT_NULL(directory);

    assert_load_is_rejected(directory, data, 0);

    make_storage_header(data, 0, 1, 0);
    assert_load_is_rejected(directory, data, 12);

    make_storage_header(data, 0x554e4953U, 1, 100);
    assert_load_is_rejected(directory, data, 12);

    make_storage_header(data, 0x554e4953U, 1, 0);
    assert_load_is_rejected(directory, data, 4);

    make_storage_header(data, 0x554e4953U, 2, 0);
    assert_load_is_rejected(directory, data, 12);

    make_storage_header(data, 0x554e4953U, 1, 1);
    put_u32(data, 12, 1);
    assert_load_is_rejected(directory, data, 16);

    make_storage_header(data, 0x554e4953U, 1, 1);
    put_u32(data, 12, 1);
    put_u32(data, 16, 1);
    put_i64(data, 20, 100);
    put_i32(data, 28, 1);
    data[32] = 'A';
    assert_load_is_rejected(directory, data, 33);

    make_storage_header(data, 0x554e4953U, 1, 1);
    put_u32(data, 12, 1);
    put_u32(data, 16, 1);
    put_i64(data, 20, -1);
    put_i32(data, 28, 1);
    data[32] = 'A';
    data[33] = 'n';
    assert_load_is_rejected(directory, data, 34);

    make_storage_header(data, 0x554e4953U, 1, 1);
    put_u32(data, 12, 1);
    put_u32(data, 16, 1);
    put_i64(data, 20, 100);
    put_i32(data, 28, -1);
    data[32] = 'A';
    data[33] = 'n';
    assert_load_is_rejected(directory, data, 34);

    make_storage_header(data, 0x554e4953U, 1, 1);
    put_u32(data, 12, US_SKU_MAX);
    put_u32(data, 16, 1);
    put_i64(data, 20, 100);
    put_i32(data, 28, 1);
    size = 32;
    assert_load_is_rejected(directory, data, size);

    test_remove_dir(directory);
    free(directory);
}

static void test_storage_save_invalid_path(void) {
    char *directory = test_temp_dir();
    char path[1024];
    us_repository_t repo;
    us_product_t product;

    MT_ASSERT_NOT_NULL(directory);
    snprintf(path, sizeof(path), "%s/missing/inside.bin", directory);
    us_repository_init(&repo);
    test_make_product(&product, "A", "A", 100, 1);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_ERR_IO, us_repository_save(&repo, path));

    test_remove_dir(directory);
    free(directory);
}

static void test_storage_put_replaces_existing_and_handles_nulls(void) {
    us_repository_t repo;
    us_product_t first;
    us_product_t second;

    us_repository_init(&repo);
    test_make_product(&first, "A", "First", 100, 1);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &first));
    test_make_product(&second, "A", "Second", 200, 2);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &second));
    MT_ASSERT_INT_EQ(1, repo.count);
    MT_ASSERT_STR_EQ("Second", us_repository_find(&repo, "A")->name);
    MT_ASSERT_INT64_EQ(200, us_repository_find(&repo, "A")->price_cents);

    MT_ASSERT_NULL(us_repository_find(NULL, "A"));
    MT_ASSERT_NULL(us_repository_find(&repo, NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(NULL, &first));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(&repo, NULL));
    MT_ASSERT_INT_EQ(0, us_repository_search(&repo, NULL, NULL, 0));
    MT_ASSERT_INT_EQ(0, us_repository_search(&repo, "First", NULL, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_save(NULL, "x"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_save(&repo, NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_load(NULL, "x"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_load(&repo, NULL));
}

static void test_storage_save_rejects_invalid_repository(void) {
    char *directory = test_temp_dir();
    char path[1024];
    us_repository_t repo;
    us_product_t product;

    MT_ASSERT_NOT_NULL(directory);
    snprintf(path, sizeof(path), "%s/invalid.bin", directory);
    us_repository_init(&repo);
    test_make_product(&product, "A", "A", 100, 1);
    repo.products[0] = product;
    memset(repo.products[0].name, 'x', US_NAME_MAX);
    repo.count = 1;
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_save(&repo, path));
    MT_ASSERT_TRUE(access(path, F_OK) != 0);

    test_remove_dir(directory);
    free(directory);
}

static void test_files_filename_validation(void) {
    char *directory = test_temp_dir();
    us_repository_t repo;
    us_product_t product;

    MT_ASSERT_NOT_NULL(directory);
    us_repository_init(&repo);
    test_make_product(&product, "A", "A", 100, 1);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, ""));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, "."));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, ".."));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, "sub/file.csv"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, "sub\\file.csv"));

    test_remove_dir(directory);
    free(directory);
}

static void test_files_csv_basic(void) {
    char *directory = test_temp_dir();
    char path[1024];
    char content[4096];
    size_t size = 0;
    us_repository_t repo;
    us_product_t product;

    MT_ASSERT_NOT_NULL(directory);
    snprintf(path, sizeof(path), "%s/out.csv", directory);
    us_repository_init(&repo);
    test_make_product(&product, "A", "Keyboard", 2000, 5);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_export_csv(&repo, directory, "out.csv"));
    MT_ASSERT_INT_EQ(0, test_read_file(path, content, sizeof(content) - 1, &size));
    content[size] = '\0';
    MT_ASSERT_STR_EQ("sku,name,price_cents,stock\nA,Keyboard,2000,5\n", content);

    test_remove_dir(directory);
    free(directory);
}

static void test_files_csv_escaping_table(void) {
    static const struct {
        const char *name;
        const char *expected_fragment;
    } cases[] = {
        {"=cmd", "'=cmd"},
        {"+1", "'+1"},
        {"-2", "'-2"},
        {"@x", "'@x"},
        {"=A,B", "\"'=A,B\""},
        {" =cmd", "' =cmd"},
        {"A,B", "\"A,B\""},
        {"A\"B", "\"A\"\"B\""},
        {"A\nB", "\"A\nB\""}
    };
    char *directory = test_temp_dir();
    char path[1024];
    char content[4096];
    size_t i;

    MT_ASSERT_NOT_NULL(directory);
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_repository_t repo;
        us_product_t product;
        size_t size = 0;

        snprintf(path, sizeof(path), "%s/out.csv", directory);
        us_repository_init(&repo);
        test_make_product(&product, "SKU", cases[i].name, 100, 1);
        MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
        MT_ASSERT_INT_EQ(US_OK, us_export_csv(&repo, directory, "out.csv"));
        MT_ASSERT_INT_EQ(0, test_read_file(path, content, sizeof(content) - 1, &size));
        content[size] = '\0';
        MT_ASSERT_NOT_NULL(strstr(content, cases[i].expected_fragment));
    }

    test_remove_dir(directory);
    free(directory);
}

static void test_files_csv_path_traversal(void) {
    char *directory = test_temp_dir();
    char escape_path[1024];
    us_repository_t repo;
    us_product_t product;

    MT_ASSERT_NOT_NULL(directory);
    snprintf(escape_path, sizeof(escape_path), "%s/../unishop_escape_test.csv", directory);
    (void)remove(escape_path);

    us_repository_init(&repo);
    test_make_product(&product, "A", "A", 100, 1);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, "../unishop_escape_test.csv"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, "/tmp/absolute.csv"));
    MT_ASSERT_TRUE(access(escape_path, F_OK) != 0);

    test_remove_dir(directory);
    free(directory);
}

static void test_files_csv_invalid_directory(void) {
    us_repository_t repo;
    us_product_t product;

    us_repository_init(&repo);
    test_make_product(&product, "A", "A", 100, 1);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_ERR_IO, us_export_csv(&repo, "/nonexistent_unishop_dir", "out.csv"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, "", "out.csv"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(NULL, "/tmp", "out.csv"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, NULL, "out.csv"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, "/tmp", NULL));
}

static void test_files_export_rejects_invalid_repository(void) {
    char *directory = test_temp_dir();
    us_repository_t repo;
    us_product_t product;

    MT_ASSERT_NOT_NULL(directory);
    us_repository_init(&repo);
    test_make_product(&product, "A", "A", 100, 1);
    repo.products[0] = product;
    repo.products[0].price_cents = -1;
    repo.count = 1;
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_export_csv(&repo, directory, "out.csv"));

    test_remove_dir(directory);
    free(directory);
}

static void test_files_backup_copy(void) {
    char *directory = test_temp_dir();
    char source[1024];
    char destination[1024];
    char content[64];
    size_t size = 0;

    MT_ASSERT_NOT_NULL(directory);
    snprintf(source, sizeof(source), "%s/source.txt", directory);
    snprintf(destination, sizeof(destination), "%s/backup.txt", directory);
    MT_ASSERT_INT_EQ(0, test_write_file(source, "payload", 7));
    MT_ASSERT_INT_EQ(US_OK, us_backup_file(source, destination));
    MT_ASSERT_INT_EQ(0, test_read_file(destination, content, sizeof(content) - 1, &size));
    content[size] = '\0';
    MT_ASSERT_STR_EQ("payload", content);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_backup_file(source, source));

    test_remove_dir(directory);
    free(directory);
}

static void test_files_backup_errors_and_no_shell(void) {
    char *directory = test_temp_dir();
    char source[1024];
    char missing[1024];
    char destination[1024];
    char bad_destination[1024];
    char shell_source[1024];
    const char *marker = "/tmp/unishop_pwned_marker";

    MT_ASSERT_NOT_NULL(directory);
    snprintf(source, sizeof(source), "%s/source.txt", directory);
    snprintf(missing, sizeof(missing), "%s/missing.txt", directory);
    snprintf(destination, sizeof(destination), "%s/backup.txt", directory);
    snprintf(bad_destination, sizeof(bad_destination), "%s/missing/backup.txt", directory);
    MT_ASSERT_INT_EQ(0, test_write_file(source, "data", 4));
    MT_ASSERT_INT_EQ(US_ERR_IO, us_backup_file(missing, destination));
    MT_ASSERT_TRUE(access(destination, F_OK) != 0);
    MT_ASSERT_INT_EQ(US_ERR_IO, us_backup_file(source, bad_destination));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_backup_file(NULL, destination));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_backup_file(source, NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_backup_file("", destination));

    (void)remove(marker);
    snprintf(shell_source, sizeof(shell_source), "%s/x; touch %s", directory, marker);
    MT_ASSERT_INT_EQ(US_ERR_IO, us_backup_file(shell_source, destination));
    MT_ASSERT_TRUE(access(marker, F_OK) != 0);

    test_remove_dir(directory);
    free(directory);
}

static void test_files_parse_valid_line(void) {
    const char *line = "SKU1,Name,1000,5";
    us_product_t product;

    MT_ASSERT_INT_EQ(US_OK, us_parse_product_line((const uint8_t *)line, strlen(line), &product));
    MT_ASSERT_STR_EQ("SKU1", product.sku);
    MT_ASSERT_STR_EQ("Name", product.name);
    MT_ASSERT_INT64_EQ(1000, product.price_cents);
    MT_ASSERT_INT_EQ(5, product.stock);
}

static void test_files_parse_malformed_table(void) {
    static const char *cases[] = {
        "",
        "SKU",
        "SKU,Name",
        "SKU,Name,abc,5",
        "SKU,Name,1000",
        "SKU,Name,-1,5",
        "SKU,Name,1000,-1",
        "SKU,Name,1000,5,extra"
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_product_t product;
        MT_ASSERT_INT_EQ(US_ERR_FORMAT,
                         us_parse_product_line((const uint8_t *)cases[i], strlen(cases[i]), &product));
    }
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT,
                     us_parse_product_line(NULL, 3, NULL));
}

static void test_files_parse_size_bound(void) {
    char line[128];
    char name[64];
    us_product_t product;
    size_t base_length;
    size_t i;

    memset(name, 'n', sizeof(name));
    name[sizeof(name) - 1] = '\0';
    base_length = (size_t)snprintf(line, sizeof(line), "SKU,%s,1000,5", name);
    MT_ASSERT_TRUE(base_length < 95);

    for (i = base_length; i < 95; ++i) {
        line[i] = ' ';
    }
    line[95] = '\0';
    MT_ASSERT_INT_EQ(US_OK, us_parse_product_line((const uint8_t *)line, 95, &product));

    line[95] = ' ';
    line[96] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_parse_product_line((const uint8_t *)line, 96, &product));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_parse_product_line((const uint8_t *)line, 1024, &product));

    MT_ASSERT_INT_EQ(US_OK, us_parse_product_line((const uint8_t *)"A,B,10,1   ",
                                                   sizeof("A,B,10,1   ") - 1, &product));
    MT_ASSERT_STR_EQ("A", product.sku);
    MT_ASSERT_INT_EQ(US_ERR_FORMAT,
                     us_parse_product_line((const uint8_t *)"A,B,10,1\0junk",
                                           sizeof("A,B,10,1\0junk") - 1, &product));
}

void run_storage_files_tests(void) {
    MT_RUN(test_storage_put_and_find);
    MT_RUN(test_storage_capacity_table);
    MT_RUN(test_storage_rejects_invalid_product);
    MT_RUN(test_storage_search_respects_capacity);
    MT_RUN(test_storage_save_load_roundtrip);
    MT_RUN(test_storage_load_missing_keeps_repository);
    MT_RUN(test_storage_corrupted_files);
    MT_RUN(test_storage_save_invalid_path);
    MT_RUN(test_storage_save_rejects_invalid_repository);
    MT_RUN(test_storage_put_replaces_existing_and_handles_nulls);
    MT_RUN(test_files_csv_basic);
    MT_RUN(test_files_csv_escaping_table);
    MT_RUN(test_files_csv_path_traversal);
    MT_RUN(test_files_csv_invalid_directory);
    MT_RUN(test_files_filename_validation);
    MT_RUN(test_files_export_rejects_invalid_repository);
    MT_RUN(test_files_backup_copy);
    MT_RUN(test_files_backup_errors_and_no_shell);
    MT_RUN(test_files_parse_valid_line);
    MT_RUN(test_files_parse_malformed_table);
    MT_RUN(test_files_parse_size_bound);
}