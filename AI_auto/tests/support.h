#ifndef AI_TEST_SUPPORT_H
#define AI_TEST_SUPPORT_H

#include <stdio.h>
#include <string.h>

#include "unishop/auth.h"
#include "unishop/cart.h"
#include "unishop/common.h"
#include "unishop/files.h"
#include "unishop/order.h"
#include "unishop/pricing.h"
#include "unishop/product.h"
#include "unishop/storage.h"

/*
 * Guarded wrappers: several tests deliberately probe the capacity limits of
 * fixed-size arrays in the library. Until the library rejects the overflow,
 * the extra element lands in the guard area instead of corrupting the test
 * process stack, so the test reports a normal failure rather than crashing.
 */
typedef struct {
    us_product_t value;
    unsigned char guard[256];
} ai_guarded_product_t;

typedef struct {
    us_cart_t value;
    unsigned char guard[512];
} ai_guarded_cart_t;

typedef struct {
    us_repository_t value;
    unsigned char guard[8192];
} ai_guarded_repository_t;

typedef struct {
    us_auth_t value;
    unsigned char guard[8192];
} ai_guarded_auth_t;

typedef struct {
    char value[8];
    unsigned char guard[128];
} ai_guarded_small_token_t;

static inline int ai_guard_is_clean(const unsigned char *guard, size_t size) {
    size_t i;
    for (i = 0; i < size; ++i) {
        if (guard[i] != 0) {
            return 0;
        }
    }
    return 1;
}

#endif /* AI_TEST_SUPPORT_H */