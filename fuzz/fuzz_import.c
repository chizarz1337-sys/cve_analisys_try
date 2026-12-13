#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "unishop/files.h"

static int is_terminated(const char *value, size_t size) {
    return memchr(value, '\0', size) != NULL;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    us_product_t product;
    int rc;

    if (size > 4096) {
        return 0; /* ограничение ресурсов */
    }

    rc = us_parse_product_line(data, size, &product);
    if (rc == US_OK) {
        if (product.sku[0] == '\0') {
            __builtin_trap();
        }
        if (!is_terminated(product.sku, sizeof(product.sku))) {
            __builtin_trap();
        }
        if (!is_terminated(product.name, sizeof(product.name))) {
            __builtin_trap();
        }
        if (product.price_cents < 0) {
            __builtin_trap();
        }
        if (product.stock < 0) {
            __builtin_trap();
        }
    }
    return 0;
}