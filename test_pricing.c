#include "minitest.h"
#include "test_util.h"

#include <limits.h>
#include <string.h>

#include "unishop/pricing.h"

static void test_pricing_regular_total(void) {
    us_product_t product;
    us_cart_t cart;
    us_price_t price;

    test_make_product(&product, "A", "A", 1000, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_calculate_total(&cart, NULL, 0, 2000, &price));
    MT_ASSERT_INT64_EQ(1000, price.subtotal);
    MT_ASSERT_INT64_EQ(0, price.discount);
    MT_ASSERT_INT64_EQ(200, price.tax);
    MT_ASSERT_INT64_EQ(499, price.shipping);
    MT_ASSERT_INT64_EQ(1699, price.total);
}

static void test_pricing_coupon_table(void) {
    static const struct {
        int64_t subtotal;
        const char *coupon;
        int vip;
        int tax_basis_points;
        int64_t expected_discount;
        int64_t expected_tax;
        int64_t expected_shipping;
        int64_t expected_total;
    } cases[] = {
        {9999, "SAVE10", 0, 0, 0, 0, 0, 9999},
        {10000, "SAVE10", 0, 0, 1000, 0, 0, 9000},
        {10001, "SAVE10", 0, 0, 1000, 0, 0, 9001},
        {20000, "SAVE10", 0, 0, 2000, 0, 0, 18000},
        {2000, "FIXED5", 0, 0, 500, 0, 499, 1999},
        {400, "FIXED5", 0, 0, 400, 0, 499, 499},
        {20000, "SAVE10", 1, 0, 2900, 0, 0, 17100},
        {20000, NULL, 1, 0, 1000, 0, 0, 19000},
        {20000, "UNKNOWN", 0, 0, 0, 0, 0, 20000},
        {10000, "SAVE10", 0, 2000, 1000, 1800, 0, 10800},
        {5000, NULL, 0, 0, 0, 0, 0, 5000},
        {4999, NULL, 0, 0, 0, 0, 499, 5498},
        {1000, NULL, 0, 10000, 0, 1000, 499, 2499},
        {10001, NULL, 0, 5000, 0, 5001, 0, 15002},
        {10005, "SAVE10", 0, 0, 1001, 0, 0, 9004}
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_product_t product;
        us_cart_t cart;
        us_price_t price;

        test_make_product(&product, "A", "A", cases[i].subtotal, 5);
        us_cart_init(&cart);
        MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
        MT_ASSERT_INT_EQ(US_OK, us_calculate_total(&cart, cases[i].coupon,
                                                   cases[i].vip, cases[i].tax_basis_points,
                                                   &price));
        MT_ASSERT_INT64_EQ(cases[i].expected_discount, price.discount);
        MT_ASSERT_INT64_EQ(cases[i].expected_tax, price.tax);
        MT_ASSERT_INT64_EQ(cases[i].expected_shipping, price.shipping);
        MT_ASSERT_INT64_EQ(cases[i].expected_total, price.total);
    }
}

static void test_pricing_tax_bounds(void) {
    us_product_t product;
    us_cart_t cart;
    us_price_t price;

    test_make_product(&product, "A", "A", 1000, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_calculate_total(&cart, NULL, 0, 0, &price));
    MT_ASSERT_INT64_EQ(0, price.tax);
    MT_ASSERT_INT_EQ(US_OK, us_calculate_total(&cart, NULL, 0, 10000, &price));
    MT_ASSERT_INT64_EQ(1000, price.tax);
}

static void test_pricing_invalid_arguments(void) {
    us_product_t product;
    us_cart_t cart;
    us_price_t price;

    test_make_product(&product, "A", "A", 1000, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));

    price.subtotal = 111;
    price.discount = 222;
    price.tax = 333;
    price.shipping = 444;
    price.total = 555;

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_calculate_total(NULL, NULL, 0, 0, &price));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_calculate_total(&cart, NULL, 0, 0, NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_calculate_total(&cart, NULL, 0, -1, &price));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_calculate_total(&cart, NULL, 0, 10001, &price));
    MT_ASSERT_INT64_EQ(111, price.subtotal);
    MT_ASSERT_INT64_EQ(222, price.discount);
    MT_ASSERT_INT64_EQ(333, price.tax);
    MT_ASSERT_INT64_EQ(444, price.shipping);
    MT_ASSERT_INT64_EQ(555, price.total);
}

static void test_pricing_saturation_without_overflow(void) {
    us_product_t product;
    us_cart_t cart;
    us_price_t price;

    test_make_product(&product, "A", "A", INT64_MAX, 1);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_calculate_total(&cart, NULL, 0, 10000, &price));
    MT_ASSERT_INT64_EQ(INT64_MAX, price.subtotal);
    MT_ASSERT_INT64_EQ(INT64_MAX, price.tax);
    MT_ASSERT_INT64_EQ(INT64_MAX, price.total);
}

static void test_pricing_empty_cart_with_vip(void) {
    us_cart_t cart;
    us_price_t price;

    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_calculate_total(&cart, "SAVE10", 1, 0, &price));
    MT_ASSERT_INT64_EQ(0, price.subtotal);
    MT_ASSERT_INT64_EQ(0, price.discount);
    MT_ASSERT_INT64_EQ(499, price.shipping);
    MT_ASSERT_INT64_EQ(499, price.total);
}

void run_pricing_tests(void) {
    MT_RUN(test_pricing_regular_total);
    MT_RUN(test_pricing_coupon_table);
    MT_RUN(test_pricing_tax_bounds);
    MT_RUN(test_pricing_invalid_arguments);
    MT_RUN(test_pricing_saturation_without_overflow);
    MT_RUN(test_pricing_empty_cart_with_vip);
}