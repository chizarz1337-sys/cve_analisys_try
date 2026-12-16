#include "test_framework.h"
#include "support.h"

AI_TEST("order", test_order_transitions_pay) {
    static const struct {
        int from;
        int expected_rc;
        int expected_status;
    } cases[] = {
        {US_ORDER_NEW, US_OK, US_ORDER_PAID},
        {US_ORDER_PAID, US_ERR_STATE, US_ORDER_PAID},
        {US_ORDER_SHIPPED, US_ERR_STATE, US_ORDER_SHIPPED},
        {US_ORDER_CANCELLED, US_ERR_STATE, US_ORDER_CANCELLED},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_order_t order;
        int rc;
        memset(&order, 0, sizeof(order));
        order.status = (us_order_status_t)cases[i].from;
        rc = us_order_pay(&order);
        AI_ASSERT_MSG(rc == cases[i].expected_rc, "pay from state %d: expected %d, got %d",
                      cases[i].from, cases[i].expected_rc, rc);
        AI_ASSERT_MSG((int)order.status == cases[i].expected_status,
                      "pay from state %d: expected status %d, got %d", cases[i].from,
                      cases[i].expected_status, (int)order.status);
    }
}

AI_TEST("order", test_order_transitions_ship) {
    static const struct {
        int from;
        int expected_rc;
        int expected_status;
    } cases[] = {
        {US_ORDER_NEW, US_ERR_STATE, US_ORDER_NEW},
        {US_ORDER_PAID, US_OK, US_ORDER_SHIPPED},
        {US_ORDER_SHIPPED, US_ERR_STATE, US_ORDER_SHIPPED},
        {US_ORDER_CANCELLED, US_ERR_STATE, US_ORDER_CANCELLED},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_order_t order;
        int rc;
        memset(&order, 0, sizeof(order));
        order.status = (us_order_status_t)cases[i].from;
        rc = us_order_ship(&order);
        AI_ASSERT_MSG(rc == cases[i].expected_rc, "ship from state %d: expected %d, got %d",
                      cases[i].from, cases[i].expected_rc, rc);
        AI_ASSERT_MSG((int)order.status == cases[i].expected_status,
                      "ship from state %d: expected status %d, got %d", cases[i].from,
                      cases[i].expected_status, (int)order.status);
    }
}

AI_TEST("order", test_order_transitions_cancel) {
    static const struct {
        int from;
        int expected_rc;
        int expected_status;
    } cases[] = {
        {US_ORDER_NEW, US_OK, US_ORDER_CANCELLED},
        {US_ORDER_PAID, US_ERR_STATE, US_ORDER_PAID},
        {US_ORDER_SHIPPED, US_ERR_STATE, US_ORDER_SHIPPED},
        {US_ORDER_CANCELLED, US_ERR_STATE, US_ORDER_CANCELLED},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_order_t order;
        int rc;
        memset(&order, 0, sizeof(order));
        order.status = (us_order_status_t)cases[i].from;
        rc = us_order_cancel(&order);
        AI_ASSERT_MSG(rc == cases[i].expected_rc, "cancel from state %d: expected %d, got %d",
                      cases[i].from, cases[i].expected_rc, rc);
        AI_ASSERT_MSG((int)order.status == cases[i].expected_status,
                      "cancel from state %d: expected status %d, got %d", cases[i].from,
                      cases[i].expected_status, (int)order.status);
    }
}