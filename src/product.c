#include "unishop/product.h"

#include <ctype.h>
#include <string.h>

static int normalize_sku(const char *input, char *output, size_t output_size) {
    size_t length = strlen(input);
    size_t start = 0;
    size_t end = length;
    size_t i;

    while (start < end && isspace((unsigned char)input[start])) {
        start++;
    }
    while (end > start && isspace((unsigned char)input[end - 1])) {
        end--;
    }
    if (end == start) {
        return US_ERR_ARGUMENT;
    }
    if (end - start >= output_size) {
        return US_ERR_RANGE;
    }
    for (i = start; i < end; ++i) {
        output[i - start] = (char)toupper((unsigned char)input[i]);
    }
    output[end - start] = '\0';
    return US_OK;
}

int us_product_init(us_product_t *product, const char *sku, const char *name,
                    int64_t price_cents, int stock) {
    int rc;
    if (!product || !sku || !name || price_cents < 0 || stock < 0) {
        return US_ERR_ARGUMENT;
    }
    rc = normalize_sku(sku, product->sku, sizeof(product->sku));
    if (rc != US_OK) {
        return rc;
    }
    strcpy(product->name, name);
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
    product->stock += quantity;
    return US_OK;
}
