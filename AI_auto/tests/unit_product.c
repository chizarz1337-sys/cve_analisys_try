#include "test_framework.h"
#include "support.h"

#include <limits.h>

AI_TEST("unit", test_product_init_sets_fields) {
    us_product_t product;

    AI_EQ_INT(us_product_init(&product, "BOOK", "Testing in C", 4999, 10), US_OK);
    AI_EQ_STR(product.sku, "BOOK");
    AI_EQ_STR(product.name, "Testing in C");
    AI_EQ_LL(product.price_cents, 4999);
    AI_EQ_INT(product.stock, 10);
}

AI_TEST("unit", test_product_init_rejects_invalid_arguments) {
    us_product_t product;

    AI_EQ_INT(us_product_init(NULL, "BOOK", "Book", 100, 1), US_ERR_ARGUMENT);
    AI_EQ_INT(us_product_init(&product, NULL, "Book", 100, 1), US_ERR_ARGUMENT);
    AI_EQ_INT(us_product_init(&product, "BOOK", NULL, 100, 1), US_ERR_ARGUMENT);
    AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 100, -1), US_ERR_ARGUMENT);
}

AI_TEST("unit", test_product_init_rejects_oversized_fields) {
    ai_guarded_product_t guarded;
    char long_sku[32];
    char long_name[128];

    memset(&guarded, 0, sizeof(guarded));
    memset(long_sku, 'S', sizeof(long_sku) - 1);
    long_sku[sizeof(long_sku) - 1] = '\0';
    memset(long_name, 'N', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';

    AI_EQ_INT(us_product_init(&guarded.value, long_sku, "Book", 100, 1), US_ERR_RANGE);
    AI_EQ_INT(us_product_init(&guarded.value, "BOOK", long_name, 100, 1), US_ERR_RANGE);
    AI_ASSERT_MSG(ai_guard_is_clean(guarded.guard, sizeof(guarded.guard)),
                  "oversized field was copied past the product struct");
}

AI_TEST("unit", test_product_reserve_allows_full_stock) {
    us_product_t product;

    AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 100, 5), US_OK);
    AI_EQ_INT(us_product_reserve(&product, 5), US_OK);
    AI_EQ_INT(product.stock, 0);
}

AI_TEST("unit", test_product_release_rejects_negative_quantity) {
    us_product_t product;

    AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 100, 5), US_OK);
    AI_EQ_INT(us_product_release(&product, -2), US_ERR_ARGUMENT);
    AI_EQ_INT(product.stock, 5);
}

AI_TEST("unit", test_product_release_rejects_stock_overflow) {
    us_product_t product;

    AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 100, INT_MAX), US_OK);
    AI_EQ_INT(us_product_release(&product, 10), US_ERR_RANGE);
    AI_EQ_INT(product.stock, INT_MAX);
}