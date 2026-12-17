#include "minitest.h"
#include "test_util.h"

#include <string.h>

#include "unishop/order.h"

typedef enum {
    SETUP_NEW = 0,
    SETUP_PAID = 1,
    SETUP_SHIPPED = 2,
    SETUP_CANCELLED = 3
} order_setup_t;

typedef enum {
    OP_PAY = 0,
    OP_SHIP = 1,
    OP_CANCEL = 2
} order_operation_t;

static void prepare_order(us_order_t *order, us_product_t *product, us_cart_t *cart,
                          order_setup_t setup) {
    test_make_product(product, "A", "A", 1000, 10);
    us_cart_init(cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(cart, product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_order_create(order, 1, "student", cart, NULL, 0, 0));

    if (setup >= SETUP_PAID && setup != SETUP_CANCELLED) {
        MT_ASSERT_INT_EQ(US_OK, us_order_pay(order));
    }
    if (setup == SETUP_SHIPPED) {
        MT_ASSERT_INT_EQ(US_OK, us_order_ship(order));
    }
    if (setup == SETUP_CANCELLED) {
        MT_ASSERT_INT_EQ(US_OK, us_order_cancel(order));
    }
}

static int perform_operation(us_order_t *order, order_operation_t operation) {
    switch (operation) {
    case OP_PAY:
        return us_order_pay(order);
    case OP_SHIP:
        return us_order_ship(order);
    case OP_CANCEL:
        return us_order_cancel(order);
    }
    return US_ERR_ARGUMENT;
}

static void test_order_create_happy_path(void) {
    us_product_t a;
    us_product_t b;
    us_cart_t cart;
    us_order_t order;

    test_make_product(&a, "A", "Alpha", 1000, 5);
    test_make_product(&b, "B", "Beta", 2000, 3);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 1));
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 7, "student", &cart, NULL, 0, 0));

    MT_ASSERT_INT_EQ(3, a.stock);
    MT_ASSERT_INT_EQ(2, b.stock);
    MT_ASSERT_INT_EQ(0, cart.count);
    MT_ASSERT_INT_EQ(2, order.cart.count);
    MT_ASSERT_INT_EQ(US_ORDER_NEW, order.status);
    MT_ASSERT_INT_EQ(7, order.id);
    MT_ASSERT_STR_EQ("student", order.username);
    MT_ASSERT_INT64_EQ(4000, order.price.subtotal);
    MT_ASSERT_INT64_EQ(499, order.price.shipping);
    MT_ASSERT_INT64_EQ(4499, order.price.total);
    MT_ASSERT_TRUE(order.cart.lines[0].product != &a);
    MT_ASSERT_STR_EQ("A", order.cart.lines[0].product->sku);
    MT_ASSERT_STR_EQ("Alpha", order.snapshot[0].name);
}

static void test_order_snapshot_is_independent(void) {
    us_product_t product;
    us_cart_t cart;
    us_order_t order;

    test_make_product(&product, "A", "Original", 1000, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 1, "student", &cart, NULL, 0, 0));

    strcpy(product.name, "Changed");
    product.price_cents = 9999;

    MT_ASSERT_STR_EQ("Original", order.cart.lines[0].product->name);
    MT_ASSERT_INT64_EQ(1000, order.cart.lines[0].product->price_cents);
    MT_ASSERT_STR_EQ("Original", order.snapshot[0].name);
}

static void test_order_reservation_rollback(void) {
    us_product_t a;
    us_product_t b;
    us_cart_t cart;
    us_order_t order;

    test_make_product(&a, "A", "Alpha", 1000, 10);
    test_make_product(&b, "B", "Beta", 2000, 1);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 2));

    MT_ASSERT_INT_EQ(US_ERR_STOCK, us_order_create(&order, 1, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(10, a.stock);
    MT_ASSERT_INT_EQ(1, b.stock);
    MT_ASSERT_INT_EQ(2, cart.count);
    MT_ASSERT_INT_EQ(0, order.cart.count);
}

static void test_order_calculation_failure_rolls_back(void) {
    us_product_t product;
    us_cart_t cart;
    us_order_t order;

    test_make_product(&product, "A", "Alpha", 1000, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 1));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT,
                     us_order_create(&order, 1, "student", &cart, NULL, 0, 10001));
    MT_ASSERT_INT_EQ(5, product.stock);
    MT_ASSERT_INT_EQ(1, cart.count);
    MT_ASSERT_INT_EQ(0, order.cart.count);
}

static void test_order_state_transition_table(void) {
    static const struct {
        order_setup_t setup;
        order_operation_t operation;
        int expected_result;
        us_order_status_t expected_status;
    } cases[] = {
        {SETUP_NEW, OP_PAY, US_OK, US_ORDER_PAID},
        {SETUP_PAID, OP_SHIP, US_OK, US_ORDER_SHIPPED},
        {SETUP_NEW, OP_SHIP, US_ERR_STATE, US_ORDER_NEW},
        {SETUP_NEW, OP_CANCEL, US_OK, US_ORDER_CANCELLED},
        {SETUP_PAID, OP_CANCEL, US_ERR_STATE, US_ORDER_PAID},
        {SETUP_SHIPPED, OP_PAY, US_ERR_STATE, US_ORDER_SHIPPED},
        {SETUP_SHIPPED, OP_CANCEL, US_ERR_STATE, US_ORDER_SHIPPED},
        {SETUP_CANCELLED, OP_PAY, US_ERR_STATE, US_ORDER_CANCELLED},
        {SETUP_CANCELLED, OP_SHIP, US_ERR_STATE, US_ORDER_CANCELLED}
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_product_t product;
        us_cart_t cart;
        us_order_t order;
        int expected_stock;

        prepare_order(&order, &product, &cart, cases[i].setup);
        MT_ASSERT_INT_EQ(cases[i].expected_result,
                         perform_operation(&order, cases[i].operation));
        MT_ASSERT_INT_EQ(cases[i].expected_status, order.status);

        expected_stock = (cases[i].setup == SETUP_CANCELLED ||
                          (cases[i].setup == SETUP_NEW && cases[i].operation == OP_CANCEL))
                             ? 10
                             : 9;
        MT_ASSERT_INT_EQ(expected_stock, product.stock);
    }
}

static void test_order_cancel_releases_stock_once(void) {
    us_product_t product;
    us_cart_t cart;
    us_order_t order;

    test_make_product(&product, "A", "A", 1000, 10);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 3));
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 1, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(7, product.stock);

    MT_ASSERT_INT_EQ(US_OK, us_order_cancel(&order));
    MT_ASSERT_INT_EQ(10, product.stock);
    MT_ASSERT_INT_EQ(US_ORDER_CANCELLED, order.status);
    MT_ASSERT_INT_EQ(US_ERR_STATE, us_order_cancel(&order));
    MT_ASSERT_INT_EQ(10, product.stock);
}

static void test_order_invalid_arguments(void) {
    us_product_t product;
    us_cart_t cart;
    us_order_t order;
    char long_username[US_USER_MAX + 2];

    test_make_product(&product, "A", "A", 1000, 5);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_create(NULL, 1, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_create(&order, 1, NULL, &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_create(&order, 1, "student", NULL, NULL, 0, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_pay(NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_ship(NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_order_cancel(NULL));

    memset(long_username, 'u', sizeof(long_username));
    long_username[sizeof(long_username) - 1] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT,
                     us_order_create(&order, 1, long_username, &cart, NULL, 0, 0));

    cart.lines[0].product = NULL;
    cart.lines[0].quantity = 1;
    cart.count = 1;
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT,
                     us_order_create(&order, 1, "student", &cart, NULL, 0, 0));
}

void run_order_tests(void) {
    MT_RUN(test_order_create_happy_path);
    MT_RUN(test_order_snapshot_is_independent);
    MT_RUN(test_order_reservation_rollback);
    MT_RUN(test_order_calculation_failure_rolls_back);
    MT_RUN(test_order_state_transition_table);
    MT_RUN(test_order_cancel_releases_stock_once);
    MT_RUN(test_order_invalid_arguments);
}