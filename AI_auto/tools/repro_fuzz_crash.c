#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unishop/cart.h"
#include "unishop/files.h"
#include "unishop/pricing.h"
#include "unishop/product.h"

/*
 * Standalone reproducer for the artifact found by fuzz_import.
 * Usage: repro_fuzz_crash <artifact-file>
 *
 * It performs the same steps as the fuzzer (parse -> cart -> pricing) without
 * libFuzzer, so the failure can be observed and debugged outside the fuzzer.
 */
int main(int argc, char **argv) {
    static const int tax_rates[] = {0, 2000, 10000};
    uint8_t buffer[4096];
    us_product_t product;
    us_cart_t cart;
    us_price_t price;
    FILE *file;
    size_t size;
    size_t i;
    int rc;

    if (argc != 2) {
        fprintf(stderr, "usage: %s <artifact-file>\n", argv[0]);
        return 2;
    }
    file = fopen(argv[1], "rb");
    if (!file) {
        perror("fopen");
        return 2;
    }
    size = fread(buffer, 1, sizeof(buffer), file);
    fclose(file);

    rc = us_parse_product_line(buffer, size, &product);
    printf("parse rc=%d sku=%s price=%lld stock=%d\n", rc, rc == US_OK ? product.sku : "-",
           rc == US_OK ? (long long)product.price_cents : 0, rc == US_OK ? product.stock : 0);
    if (rc != US_OK) {
        return 0;
    }

    us_cart_init(&cart);
    printf("cart_add rc=%d\n", us_cart_add(&cart, &product, 1 + (int)(size % 3u)));
    for (i = 0; i < sizeof(tax_rates) / sizeof(tax_rates[0]); ++i) {
        rc = us_calculate_total(&cart, NULL, (int)(size % 2u), tax_rates[i], &price);
        printf("tax_bp=%d rc=%d", tax_rates[i], rc);
        if (rc == US_OK) {
            printf(" subtotal=%lld tax=%lld total=%lld shipping=%lld",
                   (long long)price.subtotal, (long long)price.tax, (long long)price.total,
                   (long long)price.shipping);
        }
        printf("\n");
    }
    return 0;
}