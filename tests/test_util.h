#ifndef TEST_UTIL_H
#define TEST_UTIL_H

#include "unishop/pricing.h"

/*
 * Один товар в корзине: helper для тестов ценообразования.
 * Возвращает код us_calculate_total или ошибку подготовки данных.
 */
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

#endif