#include "minitest.h"
#include "test_util.h"

#include <limits.h>
#include <string.h>

#include "unishop/cart.h"
#include "unishop/product.h"

static void test_product_normal_initialization(void) {
    us_product_t product;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A-1", "Keyboard", 2000, 5));
    MT_ASSERT_STR_EQ("A-1", product.sku);
    MT_ASSERT_STR_EQ("Keyboard", product.name);
    MT_ASSERT_INT64_EQ(2000, product.price_cents);
    MT_ASSERT_INT_EQ(5, product.stock);
}

static void test_product_sku_normalization(void) {
    us_product_t product;

    MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, " a-1 ", "Keyboard", 2000, 5));
    MT_ASSERT_STR_EQ("A-1", product.sku);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, "", "Keyboard", 2000, 5));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, "   ", "Keyboard", 2000, 5));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, NULL, "Keyboard", 2000, 5));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_init(&product, "A", NULL, 2000, 5));
}

static void test_product_length_limits(void) {
    static const struct {
        const char *sku;
        const char *name;
        int expected;
    } cases[] = {
        {"ABCDEFGHIJKLMNO", "Name", US_OK},
        {"ABCDEFGHIJKLMNOP", "Name", US_ERR_ARGUMENT},
        {"SKU", "nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn", US_OK},
        {"SKU", "nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn", US_ERR_ARGUMENT}
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_product_t product;
        MT_ASSERT_INT_EQ(cases[i].expected,
                         us_product_init(&product, cases[i].sku, cases[i].name, 100, 1));
        if (cases[i].expected == US_OK) {
            MT_ASSERT_TRUE(strlen(product.sku) < US_SKU_MAX);
            MT_ASSERT_TRUE(strlen(product.name) < US_NAME_MAX);
        }
    }
}

static void test_product_reserve_and_release(void) {
    us_product_t product;

    test_make_product(&product, "A", "A", 100, 5);
    MT_ASSERT_INT_EQ(US_OK, us_product_reserve(&product, 5));
    MT_ASSERT_INT_EQ(0, product.stock);
    MT_ASSERT_INT_EQ(US_ERR_STOCK, us_product_reserve(&product, 1));
    MT_ASSERT_INT_EQ(0, product.stock);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_reserve(&product, -1));
    MT_ASSERT_INT_EQ(US_OK, us_product_release(&product, 5));
    MT_ASSERT_INT_EQ(5, product.stock);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_release(&product, -1));
    product.stock = INT_MAX;
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_product_release(&product, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_reserve(NULL, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_product_release(NULL, 1));
}

static void test_cart_regular_subtotal(void) {
    us_product_t a;
    us_product_t b;
    us_cart_t cart;

    test_make_product(&a, "A", "A", 1000, 5);
    test_make_product(&b, "B", "B", 500, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 1));
    MT_ASSERT_INT64_EQ(2500, us_cart_subtotal(&cart));
}

static void test_cart_add_existing_increases_quantity(void) {
    us_product_t product;
    us_cart_t cart;

    test_make_product(&product, "A", "A", 1000, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 3));
    MT_ASSERT_INT_EQ(1, cart.count);
    MT_ASSERT_INT_EQ(5, cart.lines[0].quantity);
    MT_ASSERT_INT64_EQ(5000, us_cart_subtotal(&cart));
}

static void test_cart_remove_existing_and_missing(void) {
    us_product_t a;
    us_product_t b;
    us_product_t c;
    us_cart_t cart;

    test_make_product(&a, "A", "A", 100, 5);
    test_make_product(&b, "B", "B", 200, 5);
    test_make_product(&c, "C", "C", 300, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 1));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &c, 1));

    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, "B"));
    MT_ASSERT_INT_EQ(2, cart.count);
    MT_ASSERT_STR_EQ("A", cart.lines[0].product->sku);
    MT_ASSERT_STR_EQ("C", cart.lines[1].product->sku);
    MT_ASSERT_INT64_EQ(400, us_cart_subtotal(&cart));

    MT_ASSERT_INT_EQ(US_OK, us_cart_remove(&cart, "MISSING"));
    MT_ASSERT_INT_EQ(2, cart.count);
    MT_ASSERT_INT64_EQ(400, us_cart_subtotal(&cart));
}

static void test_cart_capacity_table(void) {
    us_product_t products[US_CART_MAX + 1];
    us_cart_t cart;
    char sku[8];
    size_t i;

    us_cart_init(&cart);
    for (i = 0; i < US_CART_MAX; ++i) {
        snprintf(sku, sizeof(sku), "P%02zu", i);
        test_make_product(&products[i], sku, "Product", 100, 5);
        MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &products[i], 1));
    }
    MT_ASSERT_INT_EQ(US_CART_MAX, cart.count);

    test_make_product(&products[US_CART_MAX], "OVER", "Product", 100, 5);
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_cart_add(&cart, &products[US_CART_MAX], 1));
    MT_ASSERT_INT_EQ(US_CART_MAX, cart.count);
}

static void test_cart_subtotal_large_values(void) {
    us_product_t product;
    us_cart_t cart;

    test_make_product(&product, "A", "A", 3000000000LL, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 2));
    MT_ASSERT_INT64_EQ(6000000000LL, us_cart_subtotal(&cart));
}

static void test_cart_quantity_overflow(void) {
    us_product_t product;
    us_cart_t cart;

    test_make_product(&product, "A", "A", 100, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_ERR_RANGE, us_cart_add(&cart, &product, INT_MAX));
    MT_ASSERT_INT_EQ(1, cart.lines[0].quantity);
}

static void test_cart_clear(void) {
    us_product_t product;
    us_cart_t cart;

    test_make_product(&product, "A", "A", 100, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    us_cart_clear(&cart);
    MT_ASSERT_INT_EQ(0, cart.count);
    MT_ASSERT_INT64_EQ(0, us_cart_subtotal(&cart));
    us_cart_clear(NULL);
    us_cart_init(NULL);
    MT_ASSERT_INT64_EQ(0, us_cart_subtotal(NULL));

    cart.lines[0].product = NULL;
    cart.lines[0].quantity = 1;
    cart.count = 1;
    MT_ASSERT_INT64_EQ(0, us_cart_subtotal(&cart));
    cart.lines[0].product = &product;
    cart.lines[0].quantity = -1;
    MT_ASSERT_INT64_EQ(0, us_cart_subtotal(&cart));
}

static void test_cart_null_arguments(void) {
    us_product_t product;
    us_cart_t cart;

    test_make_product(&product, "A", "A", 100, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(NULL, &product, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(&cart, NULL, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_add(&cart, &product, -1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_remove(NULL, "A"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_cart_remove(&cart, NULL));
}

void run_product_cart_tests(void) {
    MT_RUN(test_product_normal_initialization);
    MT_RUN(test_product_sku_normalization);
    MT_RUN(test_product_length_limits);
    MT_RUN(test_product_reserve_and_release);
    MT_RUN(test_cart_regular_subtotal);
    MT_RUN(test_cart_add_existing_increases_quantity);
    MT_RUN(test_cart_remove_existing_and_missing);
    MT_RUN(test_cart_capacity_table);
    MT_RUN(test_cart_subtotal_large_values);
    MT_RUN(test_cart_quantity_overflow);
    MT_RUN(test_cart_clear);
    MT_RUN(test_cart_null_arguments);
}