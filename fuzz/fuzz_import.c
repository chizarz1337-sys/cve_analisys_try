#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

#include "unishop/cart.h"
#include "unishop/files.h"
#include "unishop/pricing.h"
#include "unishop/product.h"
#include "unishop/storage.h"

/*
 * Import-path fuzzer:
 *   raw bytes -> us_parse_product_line -> invariants -> repository -> pricing
 *
 * Beyond plain libFuzzer, the harness
 *   * caps resource usage (no core dumps, bounded file size / fd count),
 *   * enforces invariants of the parsed product and of the calculated price,
 *   * drives the repository and the pricing code as the real importer does.
 * Invariant violations call abort(), so libFuzzer stores them as artifacts.
 */

#define FUZZ_MAX_INPUT 4096
#define FUZZ_MAX_RESULTS 4

static void limit_resources(void) {
    struct rlimit limit;

    limit.rlim_cur = 0;
    limit.rlim_max = 0;
    (void)setrlimit(RLIMIT_CORE, &limit);

    limit.rlim_cur = 1u << 20; /* 1 MiB, no runaway dumps */
    limit.rlim_max = 1u << 20;
    (void)setrlimit(RLIMIT_FSIZE, &limit);

    limit.rlim_cur = 64;
    limit.rlim_max = 64;
    (void)setrlimit(RLIMIT_NOFILE, &limit);
}

int LLVMFuzzerInitialize(int *argc, char ***argv) {
    (void)argc;
    (void)argv;
    limit_resources();
    return 0;
}

static int is_terminated(const char *text, size_t capacity) {
    return memchr(text, '\0', capacity) != NULL;
}

static void check_product_invariants(const us_product_t *product) {
    if (!is_terminated(product->sku, sizeof(product->sku)) ||
        !is_terminated(product->name, sizeof(product->name))) {
        abort();
    }
    if (product->sku[0] == '\0' || product->name[0] == '\0') {
        abort();
    }
    if (product->price_cents < 0 || product->stock < 0) {
        abort();
    }
}

static void check_price_invariants(const us_price_t *price) {
    if (price->subtotal < 0 || price->discount < 0 || price->discount > price->subtotal) {
        abort();
    }
    if (price->tax < 0 || price->total < 0) {
        abort();
    }
    if (price->shipping != 0 && price->shipping != 499) {
        abort();
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    us_product_t product;
    us_repository_t repository;
    us_product_t results[FUZZ_MAX_RESULTS];
    us_cart_t cart;
    us_price_t price;
    static const int tax_rates[] = {0, 2000, 10000};
    size_t found;
    int rc;
    size_t i;

    if (data == NULL || size > FUZZ_MAX_INPUT) {
        return 0;
    }

    rc = us_parse_product_line(data, size, &product);
    if (rc != US_OK) {
        if (rc != US_ERR_ARGUMENT && rc != US_ERR_RANGE && rc != US_ERR_FORMAT) {
            abort(); /* unexpected status code */
        }
        return 0;
    }

    check_product_invariants(&product);

    us_repository_init(&repository);
    if (us_repository_put(&repository, &product) != US_OK) {
        abort();
    }
    if (us_repository_find(&repository, product.sku) == NULL) {
        abort();
    }
    found = us_repository_search(&repository, product.name, results, FUZZ_MAX_RESULTS);
    if (found > 1 || (found == 1 && strcmp(results[0].sku, product.sku) != 0)) {
        abort();
    }

    us_cart_init(&cart);
    if (us_cart_add(&cart, &product, 1 + (int)(size % 3u)) != US_OK) {
        abort();
    }
    for (i = 0; i < sizeof(tax_rates) / sizeof(tax_rates[0]); ++i) {
        rc = us_calculate_total(&cart, NULL, (int)(size % 2u), tax_rates[i], &price);
        if (rc == US_OK) {
            check_price_invariants(&price);
        } else if (rc != US_ERR_RANGE) {
            abort(); /* only overflow is expected here */
        }
    }

    return 0;
}