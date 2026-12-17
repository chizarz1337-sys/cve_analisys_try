#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unishop/files.h"

/* Hard upper bound so the harness itself cannot be used to allocate or scan
 * unbounded inputs. The parser rejects anything at US_PARSE_LINE_MAX or above. */
#define FUZZ_MAX_INPUT 4096U

static void fail(const char *reason) {
    fprintf(stderr, "fuzz invariant failed: %s\n", reason);
    abort();
}

static int ascii_space(unsigned char value) {
    return value == ' ' || value == '\t' || value == '\n' ||
           value == '\r' || value == '\v' || value == '\f';
}

static int ascii_lower(unsigned char value) {
    return value >= 'a' && value <= 'z';
}

static size_t bounded_length(const char *text, size_t limit) {
    const char *end = memchr(text, '\0', limit);
    if (!end) {
        fail("missing NUL terminator");
    }
    return (size_t)(end - text);
}

static void check_sku_normalized(const us_product_t *product) {
    size_t length = bounded_length(product->sku, US_SKU_MAX);
    size_t i;

    if (length == 0) {
        fail("empty SKU accepted");
    }
    if (ascii_space((unsigned char)product->sku[0]) ||
        ascii_space((unsigned char)product->sku[length - 1])) {
        fail("SKU edges are not trimmed");
    }
    for (i = 0; i < length; ++i) {
        if (ascii_lower((unsigned char)product->sku[i])) {
            fail("SKU is not uppercase");
        }
    }
}

static void check_roundtrip(const us_product_t *product) {
    us_product_t again;

    memset(&again, 0, sizeof(again));
    if (us_product_init(&again, product->sku, product->name,
                        product->price_cents, product->stock) != US_OK) {
        fail("normalized product rejected on roundtrip");
    }
    if (strcmp(again.sku, product->sku) != 0) {
        fail("SKU changed on roundtrip");
    }
    if (strcmp(again.name, product->name) != 0) {
        fail("name changed on roundtrip");
    }
    if (again.price_cents != product->price_cents) {
        fail("price changed on roundtrip");
    }
    if (again.stock != product->stock) {
        fail("stock changed on roundtrip");
    }
}

static void check_success(const us_product_t *product) {
    (void)bounded_length(product->name, US_NAME_MAX);
    if (product->price_cents < 0) {
        fail("negative price accepted");
    }
    if (product->stock < 0) {
        fail("negative stock accepted");
    }
    check_sku_normalized(product);
    check_roundtrip(product);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    us_product_t product;
    us_product_t untouched;
    int status;

    if (!data || size > FUZZ_MAX_INPUT) {
        return 0;
    }

    memset(&product, 0xA5, sizeof(product));
    memset(&untouched, 0xA5, sizeof(untouched));

    status = us_parse_product_line(data, size, &product);
    if (status != US_OK && status != US_ERR_FORMAT) {
        fail("unexpected status code");
    }

    if (status == US_OK) {
        check_success(&product);
        return 0;
    }

    if (memcmp(&product, &untouched, sizeof(product)) != 0) {
        fail("output modified after a rejected input");
    }
    if (size == 0 || size >= US_PARSE_LINE_MAX || memchr(data, 0, size) != NULL) {
        if (status != US_ERR_FORMAT) {
            fail("expected format error for rejected input");
        }
    }
    return 0;
}