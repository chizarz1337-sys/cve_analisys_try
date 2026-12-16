#include "test_framework.h"
#include "support.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/*
 * Canaries for surviving mutants reported by Mull. Every test targets a
 * specific boundary or iterator mutation whose behaviour was previously
 * indistinguishable from the original.
 */

AI_TEST("unit", test_auth_finds_second_user) {
    us_auth_t auth;

    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(&auth, "first", "secret123", "first@example.com"), US_OK);
    AI_EQ_INT(us_auth_register(&auth, "second", "secret123", "second@example.com"), US_OK);
    AI_EQ_INT(us_auth_login(&auth, "second", "secret123", 1000), US_OK);
    AI_EQ_INT(us_auth_login(&auth, "first", "secret123", 1000), US_OK);
}

AI_TEST("unit", test_auth_token_size_boundary) {
    us_auth_t auth;
    char token[US_TOKEN_MAX];

    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(&auth, "bea", "secret123", "bea@example.com"), US_OK);
    AI_EQ_INT(us_auth_issue_reset(&auth, "bea", 1000, token, 8), US_ERR_RANGE);
    AI_EQ_INT(us_auth_issue_reset(&auth, "bea", 1000, token, 9), US_OK);
    AI_EQ_INT(strlen(token), 8);
}

AI_TEST("unit", test_auth_reset_accepts_eight_char_password) {
    us_auth_t auth;
    char token[US_TOKEN_MAX];

    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(&auth, "ned", "secret123", "ned@example.com"), US_OK);
    AI_EQ_INT(us_auth_issue_reset(&auth, "ned", 1000, token, sizeof(token)), US_OK);
    AI_EQ_INT(us_auth_reset_password(&auth, "ned", token, "12345678", 1100), US_OK);
    AI_EQ_INT(us_auth_login(&auth, "ned", "12345678", 1200), US_OK);
}

AI_TEST("unit", test_cart_add_scans_all_lines) {
    us_product_t a;
    us_product_t b;
    us_cart_t cart;

    AI_EQ_INT(us_product_init(&a, "AAA", "A", 100, 10), US_OK);
    AI_EQ_INT(us_product_init(&b, "BBB", "B", 100, 10), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &b, 1), US_OK);
    AI_EQ_INT(us_cart_add(&cart, &a, 1), US_OK);
    AI_EQ_INT(us_cart_add(&cart, &a, 1), US_OK);
    AI_EQ_INT(cart.count, 2);
    AI_EQ_STR(cart.lines[1].product->sku, "AAA");
    AI_EQ_INT(cart.lines[1].quantity, 2);
}

AI_TEST("unit", test_files_export_path_boundary) {
    us_repository_t repository;
    char directory[128];
    char filename[32];

    us_repository_init(&repository);
    /* "/tmp/" + 95 chars + "/" + 26 chars = 127 bytes: fits the buffer. */
    memset(directory, 'd', sizeof(directory));
    memcpy(directory, "/tmp/", 5);
    directory[100] = '\0';
    memset(filename, 'f', sizeof(filename));
    filename[26] = '\0';
    AI_ASSERT(mkdir(directory, 0700) == 0);
    AI_EQ_INT(us_export_csv(&repository, directory, filename), US_OK);
    {
        char path[160];
        snprintf(path, sizeof(path), "%s/%s", directory, filename);
        unlink(path);
    }
    rmdir(directory);

    /* One byte longer: 128 bytes is already too long for a 128-byte buffer. */
    memset(directory, 'd', sizeof(directory));
    memcpy(directory, "/tmp/", 5);
    directory[101] = '\0';
    AI_EQ_INT(us_export_csv(&repository, directory, filename), US_ERR_RANGE);
}

AI_TEST("unit", test_files_parse_buffer_boundary) {
    us_product_t product;
    uint8_t buffer[160];
    const char *base = "BOOK,Book,1000,5";
    size_t size_ok = 143;
    size_t size_too_big = 144;

    memset(buffer, ' ', sizeof(buffer));
    memcpy(buffer, base, strlen(base));
    AI_EQ_INT(us_parse_product_line(buffer, size_ok, &product), US_OK);
    AI_EQ_INT(us_parse_product_line(buffer, size_too_big, &product), US_ERR_RANGE);
}

AI_TEST("unit", test_files_parse_accepts_zero_price) {
    us_product_t product;
    const char *line = "FREE,Free,0,5";

    AI_EQ_INT(us_parse_product_line((const uint8_t *)line, strlen(line), &product), US_OK);
    AI_EQ_LL(product.price_cents, 0);
}

AI_TEST("unit", test_files_backup_command_boundary) {
    char source[128];
    char destination[128];

    /* "cp -- \"src\" \"dst\"" = 11 + len(src) + len(dst) = 256 bytes. */
    memset(source, 'a', sizeof(source));
    source[120] = '\0';
    memset(destination, 'b', sizeof(destination));
    destination[125] = '\0';
    AI_EQ_INT(us_backup_file(source, destination), US_ERR_RANGE);
}

AI_TEST("unit", test_order_create_reserves_only_cart_lines) {
    us_product_t book;
    us_product_t extra;
    us_cart_t cart;
    us_order_t order;

    AI_EQ_INT(us_product_init(&book, "BOOK", "Book", 1000, 10), US_OK);
    AI_EQ_INT(us_product_init(&extra, "EXTRA", "Extra", 1000, 7), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &book, 2), US_OK);
    cart.lines[1].product = &extra;
    cart.lines[1].quantity = 1;
    AI_EQ_INT(us_order_create(&order, 11, "student", &cart, NULL, 0, 0), US_OK);
    AI_EQ_INT(book.stock, 8);
    AI_EQ_INT(extra.stock, 7);
}

AI_TEST("unit", test_order_rollback_releases_only_cart_lines) {
    us_product_t first;
    us_product_t second;
    us_product_t extra;
    us_cart_t cart;
    us_order_t order;

    AI_EQ_INT(us_product_init(&first, "FIRST", "First", 1000, 5), US_OK);
    AI_EQ_INT(us_product_init(&second, "SECOND", "Second", 1000, 5), US_OK);
    AI_EQ_INT(us_product_init(&extra, "EXTRA", "Extra", 1000, 7), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &first, 2), US_OK);
    AI_EQ_INT(us_cart_add(&cart, &second, 1), US_OK);
    cart.lines[2].product = &extra;
    cart.lines[2].quantity = 1;

    /* Invalid tax makes the order fail after the stock was reserved. */
    AI_EQ_INT(us_order_create(&order, 12, "student", &cart, NULL, 0, 10001),
              US_ERR_ARGUMENT);
    AI_EQ_INT(first.stock, 5);
    AI_EQ_INT(second.stock, 5);
    AI_EQ_INT(extra.stock, 7);
}

AI_TEST("unit", test_order_cancel_releases_every_line_once) {
    us_product_t first;
    us_product_t second;
    us_product_t extra;
    us_cart_t cart;
    us_order_t order;

    AI_EQ_INT(us_product_init(&first, "FIRST", "First", 1000, 5), US_OK);
    AI_EQ_INT(us_product_init(&second, "SECOND", "Second", 1000, 5), US_OK);
    AI_EQ_INT(us_product_init(&extra, "EXTRA", "Extra", 1000, 7), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &first, 2), US_OK);
    AI_EQ_INT(us_cart_add(&cart, &second, 1), US_OK);
    AI_EQ_INT(us_order_create(&order, 13, "student", &cart, NULL, 0, 0), US_OK);
    order.cart.lines[2].product = &extra;
    order.cart.lines[2].quantity = 1;

    AI_EQ_INT(us_order_cancel(&order), US_OK);
    AI_EQ_INT(first.stock, 5);
    AI_EQ_INT(second.stock, 5);
    AI_EQ_INT(extra.stock, 7);
}

AI_TEST("unit", test_product_init_exact_length_boundaries) {
    ai_guarded_product_t guarded;
    char sku[US_SKU_MAX + 4];
    char name[US_NAME_MAX + 4];

    memset(&guarded, 0, sizeof(guarded));
    memset(sku, 'S', sizeof(sku));
    sku[US_SKU_MAX] = '\0';
    memset(name, 'N', sizeof(name));
    name[US_NAME_MAX] = '\0';

    AI_EQ_INT(us_product_init(&guarded.value, sku, "Book", 100, 1), US_ERR_RANGE);
    AI_EQ_INT(us_product_init(&guarded.value, "BOOK", name, 100, 1), US_ERR_RANGE);
}

AI_TEST("unit", test_product_release_exact_capacity) {
    us_product_t product;

    AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 100, INT_MAX - 5), US_OK);
    AI_EQ_INT(us_product_release(&product, 5), US_OK);
    AI_EQ_INT(product.stock, INT_MAX);
    AI_EQ_INT(us_product_release(&product, 1), US_ERR_RANGE);
}

AI_TEST("unit", test_storage_find_second_product) {
    us_repository_t repository;
    us_product_t first;
    us_product_t second;
    us_product_t *found;

    us_repository_init(&repository);
    AI_EQ_INT(us_product_init(&first, "FIRST", "First", 100, 5), US_OK);
    AI_EQ_INT(us_product_init(&second, "SECOND", "Second", 200, 6), US_OK);
    AI_EQ_INT(us_repository_put(&repository, &first), US_OK);
    AI_EQ_INT(us_repository_put(&repository, &second), US_OK);
    found = us_repository_find(&repository, "SECOND");
    AI_ASSERT(found != NULL);
    AI_EQ_STR(found->name, "Second");
}