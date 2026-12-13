#include "unishop/pricing.h"

#include <string.h>

static int64_t round_half_up(int64_t numerator, int64_t denominator) {
    return (numerator + denominator / 2) / denominator;
}

int us_calculate_total(const us_cart_t *cart, const char *coupon, int vip,
                       int tax_basis_points, us_price_t *out) {
    int64_t discounted;
    if (!cart || !out || tax_basis_points < 0 || tax_basis_points > 10000) {
        return US_ERR_ARGUMENT;
    }
    out->subtotal = us_cart_subtotal(cart);
    out->discount = 0;
    if (coupon && strcmp(coupon, "SAVE10") == 0 && out->subtotal >= 10000) {
        out->discount += out->subtotal / 10;
    } else if (coupon && strcmp(coupon, "FIXED5") == 0) {
        out->discount = out->subtotal < 500 ? out->subtotal : 500;
    }
    if (vip) {
        int64_t base = out->subtotal - out->discount;
        out->discount += round_half_up(base * 5, 100);
    }
    discounted = out->subtotal - out->discount;
    out->tax = round_half_up(discounted * tax_basis_points, 10000);
    out->shipping = discounted >= 5000 ? 0 : 499;
    out->total = discounted + out->tax + out->shipping;
    return US_OK;
}
