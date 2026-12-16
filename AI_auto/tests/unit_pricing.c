#include "test_framework.h"
#include "support.h"

static void build_cart(us_cart_t *cart, us_product_t *product, int64_t price, int quantity) {
    us_cart_init(cart);
    AI_EQ_INT(us_product_init(product, "ITEM", "Item", price, 100), US_OK);
    AI_EQ_INT(us_cart_add(cart, product, quantity), US_OK);
}

AI_TEST("unit", test_pricing_rejects_null_arguments) {
    us_cart_t cart;
    us_product_t product;
    us_price_t price;

    build_cart(&cart, &product, 1000, 1);
    AI_EQ_INT(us_calculate_total(NULL, NULL, 0, 0, &price), US_ERR_ARGUMENT);
    AI_EQ_INT(us_calculate_total(&cart, NULL, 0, 0, NULL), US_ERR_ARGUMENT);
}

AI_TEST("unit", test_pricing_rejects_negative_tax) {
    us_cart_t cart;
    us_product_t product;
    us_price_t price;

    build_cart(&cart, &product, 10000, 1);
    AI_EQ_INT(us_calculate_total(&cart, NULL, 0, -1, &price), US_ERR_ARGUMENT);
    AI_EQ_INT(us_calculate_total(&cart, NULL, 0, 10001, &price), US_ERR_ARGUMENT);
}

AI_TEST("unit", test_pricing_fixed_discount_capped) {
    us_cart_t cart;
    us_product_t product;
    us_price_t price;

    build_cart(&cart, &product, 100, 3);
    AI_EQ_INT(us_calculate_total(&cart, "FIXED5", 0, 0, &price), US_OK);
    AI_EQ_LL(price.subtotal, 300);
    AI_EQ_LL(price.discount, 300);
    AI_EQ_LL(price.total, 499);
}

AI_TEST("unit", test_pricing_rejects_arithmetic_overflow) {
    us_product_t huge;
    us_cart_t cart;
    us_price_t price;

    AI_EQ_INT(us_product_init(&huge, "HUGE", "Huge", INT64_MAX, 5), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &huge, 1), US_OK);

    /* subtotal * tax_basis_points overflows int64_t. */
    AI_EQ_INT(us_calculate_total(&cart, NULL, 0, 2000, &price), US_ERR_RANGE);
    AI_EQ_INT(us_calculate_total(&cart, NULL, 0, 10000, &price), US_ERR_RANGE);
    /* tax fits, but discounted + tax overflows. */
    AI_EQ_INT(us_calculate_total(&cart, NULL, 0, 1, &price), US_ERR_RANGE);
}

AI_TEST("unit", test_pricing_vip_and_save10) {
    us_cart_t cart;
    us_product_t product;
    us_price_t price;

    build_cart(&cart, &product, 10000, 2);
    AI_EQ_INT(us_calculate_total(&cart, "SAVE10", 1, 2000, &price), US_OK);
    AI_EQ_LL(price.subtotal, 20000);
    AI_EQ_LL(price.discount, 3000);
    AI_EQ_LL(price.tax, 4000);
    AI_EQ_LL(price.shipping, 0);
    AI_EQ_LL(price.total, 21000);
}