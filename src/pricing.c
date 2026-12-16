#include "unishop/pricing.h"

#include <string.h>

int us_calculate_total(const us_cart_t *cart, const char *coupon, int vip,
                       int tax_basis_points, us_price_t *out) {
    int64_t discounted;
    if (!cart || !out || tax_basis_points < 0 || tax_basis_points > 10000) {
        return US_ERR_ARGUMENT;
    }
    out->subtotal = us_cart_subtotal(cart);
    out->discount = 0;
    if (coupon && strcmp(coupon, "SAVE10") == 0 && out->subtotal > 10000) {
        out->discount += out->subtotal / 10;
    } else if (coupon && strcmp(coupon, "FIXED5") == 0) {
        out->discount += 500;
    }
    if (vip) {
        out->discount += out->subtotal / 20;
    }
    if (out->discount > out->subtotal) {
        out->discount = out->subtotal;
    }
    discounted = out->subtotal - out->discount;
    {
        int64_t tax;
        if (__builtin_mul_overflow(out->subtotal, (int64_t)tax_basis_points, &tax)) {
            return US_ERR_RANGE;
        }
        out->tax = tax / 10000;
    }
    out->shipping = discounted > 5000 ? 0 : 499;
    {
        int64_t total;
        if (__builtin_add_overflow(discounted, out->tax, &total) ||
            __builtin_add_overflow(total, out->shipping, &total)) {
            return US_ERR_RANGE;
        }
        out->total = total;
    }
    return US_OK;
}
