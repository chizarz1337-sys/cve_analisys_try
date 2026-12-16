#include "test_framework.h"
#include "support.h"

#include <stdlib.h>

AI_TEST("unit", test_cart_add_new_line) {
    us_product_t book;
    us_cart_t cart;

    AI_EQ_INT(us_product_init(&book, "BOOK", "Book", 1000, 10), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &book, 2), US_OK);
    AI_EQ_INT(cart.count, 1);
    AI_ASSERT(cart.lines[0].product == &book);
    AI_EQ_INT(cart.lines[0].quantity, 2);
}

AI_TEST("unit", test_cart_add_accumulates_quantity) {
    us_product_t book;
    us_cart_t cart;

    AI_EQ_INT(us_product_init(&book, "BOOK", "Book", 1000, 10), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &book, 2), US_OK);
    AI_EQ_INT(us_cart_add(&cart, &book, 3), US_OK);
    AI_EQ_INT(cart.count, 1);
    AI_EQ_INT(cart.lines[0].quantity, 5);
}

AI_TEST("unit", test_cart_add_capacity_limit) {
    ai_guarded_cart_t guarded;
    us_product_t products[US_CART_MAX + 1];
    char sku[US_SKU_MAX];
    size_t i;

    memset(&guarded, 0, sizeof(guarded));
    us_cart_init(&guarded.value);
    for (i = 0; i < US_CART_MAX; ++i) {
        snprintf(sku, sizeof(sku), "SKU%02u", (unsigned)i);
        AI_EQ_INT(us_product_init(&products[i], sku, "Item", 100, 10), US_OK);
        AI_EQ_INT(us_cart_add(&guarded.value, &products[i], 1), US_OK);
    }
    AI_EQ_INT(guarded.value.count, US_CART_MAX);

    AI_EQ_INT(us_product_init(&products[US_CART_MAX], "OVERFLOW", "Item", 100, 10), US_OK);
    AI_EQ_INT(us_cart_add(&guarded.value, &products[US_CART_MAX], 1), US_ERR_RANGE);
    AI_EQ_INT(guarded.value.count, US_CART_MAX);
    AI_ASSERT_MSG(ai_guard_is_clean(guarded.guard, sizeof(guarded.guard)),
                  "cart capacity overflow wrote past lines[US_CART_MAX]");
}

AI_TEST("unit", test_cart_subtotal_large_values) {
    us_product_t expensive;
    us_cart_t cart;

    AI_EQ_INT(us_product_init(&expensive, "VAULT", "Safe", 3000000000LL, 10), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &expensive, 2), US_OK);
    AI_EQ_LL(us_cart_subtotal(&cart), 6000000000LL);
}

AI_TEST("unit", test_cart_remove_existing_line_compacts) {
    us_product_t a;
    us_product_t b;
    us_product_t c;
    us_cart_t cart;

    AI_EQ_INT(us_product_init(&a, "AAA", "A", 100, 10), US_OK);
    AI_EQ_INT(us_product_init(&b, "BBB", "B", 100, 10), US_OK);
    AI_EQ_INT(us_product_init(&c, "CCC", "C", 100, 10), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &a, 1), US_OK);
    AI_EQ_INT(us_cart_add(&cart, &b, 1), US_OK);
    AI_EQ_INT(us_cart_add(&cart, &c, 1), US_OK);

    AI_EQ_INT(us_cart_remove(&cart, "BBB"), US_OK);
    AI_EQ_INT(cart.count, 2);
    AI_EQ_STR(cart.lines[0].product->sku, "AAA");
    AI_EQ_STR(cart.lines[1].product->sku, "CCC");
    AI_EQ_INT(us_cart_remove(&cart, "BBB"), US_ERR_NOT_FOUND);
    AI_EQ_INT(cart.count, 2);
}

/*
 * Heap allocated cart: ASan/Valgrind put a red zone right after the object, so
 * removing the last line exposes the off-by-one element copy in us_cart_remove
 * that reads lines[count].
 */
AI_TEST("unit", test_cart_remove_last_line_within_bounds) {
    us_cart_t *cart;
    us_product_t products[US_CART_MAX];
    char sku[US_SKU_MAX];
    size_t i;

    cart = malloc(sizeof(*cart));
    AI_ASSERT_MSG(cart != NULL, "malloc failed for a cart");
    us_cart_init(cart);
    for (i = 0; i < US_CART_MAX; ++i) {
        snprintf(sku, sizeof(sku), "S%02u", (unsigned)i);
        AI_EQ_INT(us_product_init(&products[i], sku, "Item", 100, 10), US_OK);
        AI_EQ_INT(us_cart_add(cart, &products[i], 1), US_OK);
    }
    AI_EQ_INT(us_cart_remove(cart, products[US_CART_MAX - 1].sku), US_OK);
    AI_EQ_INT(cart->count, US_CART_MAX - 1);
    AI_EQ_STR(cart->lines[US_CART_MAX - 2].product->sku, "S14");
    free(cart);
}

AI_TEST("unit", test_cart_subtotal_saturates_on_overflow) {
    us_product_t huge;
    us_cart_t cart;

    AI_EQ_INT(us_product_init(&huge, "HUGE", "Huge", INT64_MAX - 5, 10), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &huge, 2), US_OK);
    /* Saturating arithmetic keeps the result defined instead of signed UB. */
    AI_EQ_LL(us_cart_subtotal(&cart), INT64_MAX);
}