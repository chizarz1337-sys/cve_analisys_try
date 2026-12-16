#include "unishop/product.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

int us_product_init(us_product_t *product, const char *sku, const char *name,
                    int64_t price_cents, int stock) {
    if (!product || !sku || !name || sku[0] == '\0' || name[0] == '\0' || stock < 0) {
        return US_ERR_ARGUMENT;
    }
    if (strlen(sku) >= sizeof(product->sku) || strlen(name) >= sizeof(product->name)) {
        return US_ERR_RANGE;
    }
    memset(product, 0, sizeof(*product));
    snprintf(product->sku, sizeof(product->sku), "%s", sku);
    snprintf(product->name, sizeof(product->name), "%s", name);
    product->price_cents = price_cents;
    product->stock = stock;
    return US_OK;
}

int us_product_reserve(us_product_t *product, int quantity) {
    if (!product || quantity < 0) {
        return US_ERR_ARGUMENT;
    }
    if (quantity > product->stock) {
        return US_ERR_STOCK;
    }
    product->stock -= quantity;
    return US_OK;
}

int us_product_release(us_product_t *product, int quantity) {
    if (!product || quantity < 0) {
        return US_ERR_ARGUMENT;
    }
    if (quantity > INT_MAX - product->stock) {
        return US_ERR_RANGE;
    }
    product->stock += quantity;
    return US_OK;
}
