#include "minitest.h"
#include "test_util.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "unishop/cart.h"
#include "unishop/files.h"
#include "unishop/order.h"
#include "unishop/product.h"
#include "unishop/storage.h"

/* Tests for survivors reported by the real Mull run (see artifacts/mull/). */

static void test_cart_rejects_empty_sku(void) {
    us_product_t product;
    us_cart_t cart;

    memset(&product, 0, sizeof(product));
    product.sku[0] = '\0';
    memcpy(product.name, "Name", sizeof("Name"));
    product.price_cents = 100;
    product.stock = 1;

    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(0, cart.count);
}

static void test_cart_rejects_unterminated_sku(void) {
    us_product_t product;
    us_cart_t cart;

    memset(&product, 0, sizeof(product));
    memset(product.sku, 'A', sizeof(product.sku));
    memcpy(product.name, "Name", sizeof("Name"));
    product.price_cents = 100;
    product.stock = 1;

    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(0, cart.count);
}

static void test_cart_accepts_zero_price_and_stock(void) {
    us_product_t product;
    us_cart_t cart;

    test_make_product(&product, "FREE", "Free", 0, 0);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(1, cart.count);
    MT_ASSERT_INT_EQ(1, cart.lines[0].quantity);
}

static void test_cart_accepts_zero_quantity(void) {
    us_product_t product;
    us_cart_t cart;

    test_make_product(&product, "A", "A", 100, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 0));
    MT_ASSERT_INT_EQ(1, cart.count);
    MT_ASSERT_INT_EQ(0, cart.lines[0].quantity);
}

static void test_product_accepts_zero_quantity(void) {
    us_product_t product;

    test_make_product(&product, "A", "A", 100, 5);
    MT_ASSERT_INT_EQ(US_OK, us_product_reserve(&product, 0));
    MT_ASSERT_INT_EQ(5, product.stock);
    MT_ASSERT_INT_EQ(US_OK, us_product_release(&product, 0));
    MT_ASSERT_INT_EQ(5, product.stock);
}

static void test_storage_accepts_zero_price_and_stock(void) {
    us_product_t product;
    us_repository_t repo;

    us_repository_init(&repo);
    test_make_product(&product, "FREE", "Free", 0, 0);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(1, repo.count);
    MT_ASSERT_INT64_EQ(0, us_repository_find(&repo, "FREE")->price_cents);
}

static void test_storage_rejects_empty_sku(void) {
    us_product_t product;
    us_repository_t repo;

    memset(&product, 0, sizeof(product));
    product.sku[0] = '\0';
    memcpy(product.name, "Name", sizeof("Name"));
    product.price_cents = 100;
    product.stock = 1;

    us_repository_init(&repo);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(0, repo.count);
}

static void test_order_accepts_zero_quantity_line(void) {
    us_product_t product;
    us_cart_t cart;
    us_order_t order;

    test_make_product(&product, "A", "A", 100, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 0));
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 1, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(1, order.cart.count);
    MT_ASSERT_INT_EQ(5, product.stock);
}

static void test_csv_accepts_zero_price_and_stock(void) {
    char *directory = test_temp_dir();
    us_repository_t repo;
    us_product_t product;

    MT_ASSERT_NOT_NULL(directory);
    us_repository_init(&repo);
    test_make_product(&product, "FREE", "Free", 0, 0);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_export_csv(&repo, directory, "free.csv"));

    test_remove_dir(directory);
    free(directory);
}

void run_mull_regression_tests(void) {
    MT_RUN(test_cart_rejects_empty_sku);
    MT_RUN(test_cart_rejects_unterminated_sku);
    MT_RUN(test_cart_accepts_zero_price_and_stock);
    MT_RUN(test_cart_accepts_zero_quantity);
    MT_RUN(test_product_accepts_zero_quantity);
    MT_RUN(test_storage_accepts_zero_price_and_stock);
    MT_RUN(test_storage_rejects_empty_sku);
    MT_RUN(test_order_accepts_zero_quantity_line);
    MT_RUN(test_csv_accepts_zero_price_and_stock);
}