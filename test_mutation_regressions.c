#include "minitest.h"
#include "test_util.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "unishop/cart.h"
#include "unishop/files.h"
#include "unishop/order.h"
#include "unishop/product.h"
#include "unishop/storage.h"

/* Regression tests added after the mutation run (stage 3.2.7). Each test
 * kills one surviving mutant from artifacts/mutation/report.json. */

static void test_cart_quantity_boundary(void) {
    us_product_t product;
    us_cart_t cart;

    test_make_product(&product, "A", "A", 100, INT_MAX);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, INT_MAX - 1));
    MT_ASSERT_INT_EQ(INT_MAX, cart.lines[0].quantity);
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(INT_MAX, cart.lines[0].quantity);
}

static void test_product_release_boundary(void) {
    us_product_t product;

    test_make_product(&product, "A", "A", 100, INT_MAX - 1);
    MT_ASSERT_INT_EQ(US_OK, us_product_release(&product, 1));
    MT_ASSERT_INT_EQ(INT_MAX, product.stock);
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_product_release(&product, 1));
    MT_ASSERT_INT_EQ(INT_MAX, product.stock);
}

static void test_order_username_length_boundary(void) {
    us_product_t product;
    us_cart_t cart;
    us_order_t order;
    char username[US_USER_MAX + 1];

    test_make_product(&product, "A", "A", 100, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));

    memset(username, 'u', US_USER_MAX);
    username[US_USER_MAX] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT,
                     us_order_create(&order, 1, username, &cart, NULL, 0, 0));

    username[US_USER_MAX - 1] = '\0';
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 1, username, &cart, NULL, 0, 0));
    MT_ASSERT_STR_EQ(username, order.username);
}

static void test_order_full_cart(void) {
    us_product_t products[US_CART_MAX];
    us_cart_t cart;
    us_order_t order;
    char sku[8];
    size_t i;

    us_cart_init(&cart);
    for (i = 0; i < US_CART_MAX; ++i) {
        snprintf(sku, sizeof(sku), "P%02zu", i);
        test_make_product(&products[i], sku, "Product", 100, 1);
        MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &products[i], 1));
    }
    MT_ASSERT_INT_EQ(US_CART_MAX, cart.count);
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 1, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_CART_MAX, order.cart.count);
    MT_ASSERT_INT_EQ(0, cart.count);
}

static void test_storage_save_load_full_capacity(void) {
    char *directory = test_temp_dir();
    char path[1024];
    us_repository_t repo;
    us_repository_t loaded;
    us_product_t product;
    char sku[8];
    size_t i;

    MT_ASSERT_NOT_NULL(directory);
    snprintf(path, sizeof(path), "%s/full.bin", directory);

    us_repository_init(&repo);
    for (i = 0; i < US_PRODUCTS_MAX; ++i) {
        snprintf(sku, sizeof(sku), "P%02zu", i);
        test_make_product(&product, sku, "Product", 100, 1);
        MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    }
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, path));

    us_repository_init(&loaded);
    MT_ASSERT_INT_EQ(US_OK, us_repository_load(&loaded, path));
    MT_ASSERT_INT_EQ(US_PRODUCTS_MAX, loaded.count);
    MT_ASSERT_STR_EQ("P31", loaded.products[US_PRODUCTS_MAX - 1].sku);

    test_remove_dir(directory);
    free(directory);
}

static void test_backup_rejects_unreadable_source(void) {
    char *directory = test_temp_dir();
    char destination[1024];
    char temporary[1024];

    MT_ASSERT_NOT_NULL(directory);
    snprintf(destination, sizeof(destination), "%s/backup.txt", directory);
    snprintf(temporary, sizeof(temporary), "%s/backup.txt.tmp", directory);

    /* fopen() succeeds for a directory, but fread() fails with EISDIR. */
    MT_ASSERT_INT_EQ(US_ERR_IO, us_backup_file(directory, destination));
    MT_ASSERT_TRUE(access(destination, F_OK) != 0);
    MT_ASSERT_TRUE(access(temporary, F_OK) != 0);

    test_remove_dir(directory);
    free(directory);
}

static void test_cart_rejects_unterminated_name(void) {
    us_product_t product;
    us_cart_t cart;

    memset(&product, 0, sizeof(product));
    memcpy(product.sku, "A", sizeof("A"));
    memset(product.name, 'n', sizeof(product.name));
    product.price_cents = 100;
    product.stock = 1;

    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(0, cart.count);
}

static void test_repository_rejects_unterminated_sku(void) {
    us_product_t product;
    us_repository_t repo;

    memset(&product, 0, sizeof(product));
    memset(product.sku, 'A', sizeof(product.sku));
    memcpy(product.name, "Name", sizeof("Name"));
    product.price_cents = 100;
    product.stock = 1;

    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(0, repo.count);
}

void run_mutation_regression_tests(void) {
    MT_RUN(test_cart_quantity_boundary);
    MT_RUN(test_product_release_boundary);
    MT_RUN(test_order_username_length_boundary);
    MT_RUN(test_order_full_cart);
    MT_RUN(test_storage_save_load_full_capacity);
    MT_RUN(test_backup_rejects_unreadable_source);
    MT_RUN(test_cart_rejects_unterminated_name);
    MT_RUN(test_repository_rejects_unterminated_sku);
}