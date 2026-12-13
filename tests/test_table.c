/*
 * Table-driven наборы UniShop (8 наборов).
 *
 * Каждый набор — массив входов и ожидаемых результатов; цикл проверяет все
 * строки и печатает каждое расхождение с номером строки, не останавливаясь
 * на первой ошибке. На исходной (дефектной) реализации наборы падают.
 *
 *  1. product SKU: trim + upper-case, пустой и слишком длинный SKU
 *  2. product stock: reserve/release, границы и отрицательные quantity
 *  3. cart: повторное добавление одного SKU и subtotal
 *  4. pricing: скидки, VIP, налог, доставка, округление
 *  5. pricing: допустимый диапазон tax_basis_points
 *  6. auth: политика пароля (длина, буквы, цифры)
 *  7. order: полная матрица переходов состояний
 *  8. files: разбор строки товара (us_parse_product_line)
 *
 * Три исходных примера остаются в tests/test_main.c, 25 unit-тестов —
 * в tests/test_spec.c; этот файл их не заменяет и не дублирует по счёту.
 */

#include "minitest.h"

#include <stdio.h>
#include <string.h>

#include "unishop/auth.h"
#include "unishop/files.h"
#include "unishop/order.h"
#include "unishop/product.h"

#include "test_util.h"

static void expect_int(size_t row, const char *field, long long expected,
                       long long actual) {
    if (expected != actual) {
        fprintf(stderr, "  row %zu %s: expected %lld, actual %lld\n",
                row, field, expected, actual);
        mt_failures++;
    }
}

static void expect_str(size_t row, const char *field, const char *expected,
                       const char *actual) {
    if (!actual || strcmp(expected, actual) != 0) {
        fprintf(stderr, "  row %zu %s: expected \"%s\", actual \"%s\"\n",
                row, field, expected, actual ? actual : "(null)");
        mt_failures++;
    }
}

/* --------------------------------------------------- 1. SKU normalization */

typedef struct {
    const char *input;
    int expected_rc;
    const char *expected_sku;
} sku_case_t;

static void test_table_product_sku_normalization(void) {
    static const sku_case_t cases[] = {
        {"A-1", US_OK, "A-1"},
        {"  kb-01 ", US_OK, "KB-01"},
        {"Mixed-Case-1", US_OK, "MIXED-CASE-1"},
        {"ABCDEFGHIJKLMNO", US_OK, "ABCDEFGHIJKLMNO"},
        {"", US_ERR_ARGUMENT, NULL},
        {"   ", US_ERR_ARGUMENT, NULL},
        {"ABCDEFGHIJKLMNOP", US_ERR_RANGE, NULL},
    };
    size_t row;
    size_t total = sizeof(cases) / sizeof(cases[0]);

    for (row = 0; row < total; ++row) {
        us_product_t product;
        int rc;
        memset(&product, 0, sizeof(product));
        rc = us_product_init(&product, cases[row].input, "Item", 100, 1);
        expect_int(row, "rc", cases[row].expected_rc, rc);
        if (rc == US_OK && cases[row].expected_sku) {
            expect_str(row, "sku", cases[row].expected_sku, product.sku);
        }
    }
}

/* ------------------------------------------------------ 2. stock boundary */

typedef enum {
    STOCK_RESERVE,
    STOCK_RELEASE
} stock_operation_t;

typedef struct {
    int initial_stock;
    stock_operation_t operation;
    int quantity;
    int expected_rc;
    int expected_stock;
} stock_case_t;

static void test_table_product_stock_operations(void) {
    static const stock_case_t cases[] = {
        {5, STOCK_RESERVE, 1, US_OK, 4},
        {5, STOCK_RESERVE, 5, US_OK, 0},
        {5, STOCK_RESERVE, 6, US_ERR_STOCK, 5},
        {0, STOCK_RESERVE, 1, US_ERR_STOCK, 0},
        {5, STOCK_RESERVE, 0, US_OK, 5},
        {5, STOCK_RESERVE, -1, US_ERR_ARGUMENT, 5},
        {5, STOCK_RELEASE, 2, US_OK, 7},
        {5, STOCK_RELEASE, 0, US_OK, 5},
        {5, STOCK_RELEASE, -2, US_ERR_ARGUMENT, 5},
    };
    size_t row;
    size_t total = sizeof(cases) / sizeof(cases[0]);

    for (row = 0; row < total; ++row) {
        us_product_t product;
        int rc;

        MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A-1", "Item", 100,
                                                cases[row].initial_stock));
        if (cases[row].operation == STOCK_RESERVE) {
            rc = us_product_reserve(&product, cases[row].quantity);
        } else {
            rc = us_product_release(&product, cases[row].quantity);
        }
        expect_int(row, "rc", cases[row].expected_rc, rc);
        expect_int(row, "stock", cases[row].expected_stock, product.stock);
    }
}

/* ----------------------------------------------------------- 3. cart sums */

typedef struct {
    int first;
    int second;
    int third;
    int expected_quantity;
    int64_t expected_subtotal;
} cart_case_t;

static void test_table_cart_add_accumulation(void) {
    static const cart_case_t cases[] = {
        {1, 1, 1, 3, 3000},
        {2, 3, 1, 6, 6000},
        {4, 2, 2, 8, 8000},
    };
    size_t row;
    size_t total = sizeof(cases) / sizeof(cases[0]);

    for (row = 0; row < total; ++row) {
        us_product_t product;
        us_cart_t cart;

        MT_ASSERT_INT_EQ(US_OK, us_product_init(&product, "A", "A", 1000, 10));
        us_cart_init(&cart);
        MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, cases[row].first));
        MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, cases[row].second));
        MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, cases[row].third));

        expect_int(row, "count", 1, cart.count);
        expect_int(row, "quantity", cases[row].expected_quantity,
                   cart.lines[0].quantity);
        expect_int(row, "subtotal", cases[row].expected_subtotal,
                   us_cart_subtotal(&cart));
    }
}

/* ------------------------------------------------------ 4. pricing totals */

typedef struct {
    int64_t unit_price;
    int quantity;
    const char *coupon;
    int vip;
    int tax_basis_points;
    int64_t expected_discount;
    int64_t expected_tax;
    int64_t expected_shipping;
    int64_t expected_total;
} price_case_t;

static void test_table_pricing_totals(void) {
    static const price_case_t cases[] = {
        {1000, 1, NULL, 0, 0, 0, 0, 499, 1499},
        {5000, 1, NULL, 0, 0, 0, 0, 0, 5000},
        {4999, 1, NULL, 0, 0, 0, 0, 499, 5498},
        {9999, 1, "SAVE10", 0, 0, 0, 0, 0, 9999},
        {10000, 1, "SAVE10", 0, 0, 1000, 0, 0, 9000},
        {20000, 1, "SAVE10", 1, 0, 2900, 0, 0, 17100},
        {300, 1, "FIXED5", 0, 0, 300, 0, 499, 499},
        {20000, 1, "SAVE10", 0, 2000, 2000, 3600, 0, 21600},
        {1010, 1, NULL, 1, 0, 51, 0, 499, 1458},
        {10000, 1, NULL, 0, 10000, 0, 10000, 0, 20000},
        {12345, 2, NULL, 0, 1000, 0, 2469, 0, 27159},
        {5000, 1, "FIXED5", 0, 0, 500, 0, 499, 4999},
        {20000, 1, "UNKNOWN", 0, 0, 0, 0, 0, 20000},
    };
    size_t row;
    size_t total = sizeof(cases) / sizeof(cases[0]);

    for (row = 0; row < total; ++row) {
        us_price_t price;
        int rc = price_one(cases[row].unit_price, cases[row].quantity,
                           cases[row].coupon, cases[row].vip,
                           cases[row].tax_basis_points, &price);
        expect_int(row, "rc", US_OK, rc);
        if (rc != US_OK) {
            continue;
        }
        expect_int(row, "discount", cases[row].expected_discount, price.discount);
        expect_int(row, "tax", cases[row].expected_tax, price.tax);
        expect_int(row, "shipping", cases[row].expected_shipping, price.shipping);
        expect_int(row, "total", cases[row].expected_total, price.total);
    }
}

/* -------------------------------------------------- 5. tax basis points */

typedef struct {
    int basis_points;
    int expected_rc;
} tax_case_t;

static void test_table_tax_basis_points(void) {
    static const tax_case_t cases[] = {
        {-1, US_ERR_ARGUMENT},
        {0, US_OK},
        {1, US_OK},
        {2000, US_OK},
        {9999, US_OK},
        {10000, US_OK},
        {10001, US_ERR_ARGUMENT},
    };
    size_t row;
    size_t total = sizeof(cases) / sizeof(cases[0]);

    for (row = 0; row < total; ++row) {
        us_price_t price;
        int rc = price_one(10000, 1, NULL, 0, cases[row].basis_points, &price);
        expect_int(row, "rc", cases[row].expected_rc, rc);
    }
}

/* ------------------------------------------------------ 6. password rules */

typedef struct {
    const char *username;
    const char *password;
    int expected_rc;
} password_case_t;

static void test_table_auth_password_policy(void) {
    static const password_case_t cases[] = {
        {"short", "abc123", US_ERR_ARGUMENT},
        {"seven", "abc1234", US_ERR_ARGUMENT},
        {"letters", "abcdefghi", US_ERR_ARGUMENT},
        {"digits", "123456789", US_ERR_ARGUMENT},
        {"spaces", "        ", US_ERR_ARGUMENT},
        {"empty", "", US_ERR_ARGUMENT},
        {"eight", "abcd1234", US_OK},
        {"nine", "Secret123", US_OK},
        {"symbols", "P@ssw0rd!", US_OK},
        {"long", "Abcdefghij0123456789abcdefghij0123456789", US_OK},
    };
    size_t row;
    size_t total = sizeof(cases) / sizeof(cases[0]);
    size_t expected_registered = 0;
    us_auth_t auth;

    us_auth_init(&auth);
    for (row = 0; row < total; ++row) {
        int rc = us_auth_register(&auth, cases[row].username, cases[row].password,
                                  "user@example.com");
        expect_int(row, "rc", cases[row].expected_rc, rc);
        if (cases[row].expected_rc == US_OK) {
            expected_registered++;
        }
    }
    expect_int(total, "auth.count", expected_registered, auth.count);
}

/* ------------------------------------------------- 7. order transitions */

typedef enum {
    ORDER_ACTION_PAY,
    ORDER_ACTION_SHIP,
    ORDER_ACTION_CANCEL
} order_action_t;

typedef struct {
    us_order_status_t initial;
    order_action_t action;
    int expected_rc;
    us_order_status_t expected_status;
} transition_case_t;

static void test_table_order_transitions(void) {
    static const transition_case_t cases[] = {
        {US_ORDER_NEW, ORDER_ACTION_PAY, US_OK, US_ORDER_PAID},
        {US_ORDER_NEW, ORDER_ACTION_SHIP, US_ERR_STATE, US_ORDER_NEW},
        {US_ORDER_NEW, ORDER_ACTION_CANCEL, US_OK, US_ORDER_CANCELLED},
        {US_ORDER_PAID, ORDER_ACTION_PAY, US_ERR_STATE, US_ORDER_PAID},
        {US_ORDER_PAID, ORDER_ACTION_SHIP, US_OK, US_ORDER_SHIPPED},
        {US_ORDER_PAID, ORDER_ACTION_CANCEL, US_ERR_STATE, US_ORDER_PAID},
        {US_ORDER_SHIPPED, ORDER_ACTION_PAY, US_ERR_STATE, US_ORDER_SHIPPED},
        {US_ORDER_SHIPPED, ORDER_ACTION_SHIP, US_ERR_STATE, US_ORDER_SHIPPED},
        {US_ORDER_SHIPPED, ORDER_ACTION_CANCEL, US_ERR_STATE, US_ORDER_SHIPPED},
        {US_ORDER_CANCELLED, ORDER_ACTION_PAY, US_ERR_STATE, US_ORDER_CANCELLED},
        {US_ORDER_CANCELLED, ORDER_ACTION_SHIP, US_ERR_STATE, US_ORDER_CANCELLED},
        {US_ORDER_CANCELLED, ORDER_ACTION_CANCEL, US_ERR_STATE, US_ORDER_CANCELLED},
    };
    size_t row;
    size_t total = sizeof(cases) / sizeof(cases[0]);

    for (row = 0; row < total; ++row) {
        us_order_t order;
        int rc;

        memset(&order, 0, sizeof(order));
        order.status = cases[row].initial;

        if (cases[row].action == ORDER_ACTION_PAY) {
            rc = us_order_pay(&order);
        } else if (cases[row].action == ORDER_ACTION_SHIP) {
            rc = us_order_ship(&order);
        } else {
            rc = us_order_cancel(&order);
        }

        expect_int(row, "rc", cases[row].expected_rc, rc);
        expect_int(row, "status", cases[row].expected_status, order.status);
    }
}

/* ------------------------------------------------------ 8. line parsing */

typedef struct {
    const char *line;
    int expected_rc;
    const char *expected_sku;
    const char *expected_name;
    long long expected_price;
    int expected_stock;
} parse_case_t;

static void test_table_parse_product_line(void) {
    static const parse_case_t cases[] = {
        {"SKU-1,Keyboard,1000,5", US_OK, "SKU-1", "Keyboard", 1000, 5},
        {"A B,Long Name,0,0", US_OK, "A B", "Long Name", 0, 0},
        {" SKU-8 ,Thing, 100, 5", US_OK, "SKU-8", "Thing", 100, 5},
        {"SKU-2,Thing,-5,1", US_ERR_ARGUMENT, NULL, NULL, 0, 0},
        {"SKU-3,Thing,100", US_ERR_FORMAT, NULL, NULL, 0, 0},
        {"SKU-4,Thing,abc,1", US_ERR_FORMAT, NULL, NULL, 0, 0},
        {"", US_ERR_FORMAT, NULL, NULL, 0, 0},
        {",Name,100,1", US_ERR_FORMAT, NULL, NULL, 0, 0},
        {"SKU-5,,100,1", US_ERR_FORMAT, NULL, NULL, 0, 0},
        {"SKU-6,Thing,100,-1", US_ERR_ARGUMENT, NULL, NULL, 0, 0},
    };
    size_t row;
    size_t total = sizeof(cases) / sizeof(cases[0]);

    for (row = 0; row < total; ++row) {
        us_product_t product;
        int rc;

        memset(&product, 0, sizeof(product));
        rc = us_parse_product_line((const uint8_t *)cases[row].line,
                                   strlen(cases[row].line), &product);
        expect_int(row, "rc", cases[row].expected_rc, rc);
        if (rc == US_OK && cases[row].expected_sku) {
            expect_str(row, "sku", cases[row].expected_sku, product.sku);
            expect_str(row, "name", cases[row].expected_name, product.name);
            expect_int(row, "price", cases[row].expected_price, product.price_cents);
            expect_int(row, "stock", cases[row].expected_stock, product.stock);
        }
    }
}

int main(int argc, char **argv) {
    mt_filter = (argc > 1) ? argv[1] : NULL;

    MT_RUN(test_table_product_sku_normalization);
    MT_RUN(test_table_product_stock_operations);
    MT_RUN(test_table_cart_add_accumulation);
    MT_RUN(test_table_pricing_totals);
    MT_RUN(test_table_tax_basis_points);
    MT_RUN(test_table_auth_password_policy);
    MT_RUN(test_table_order_transitions);
    MT_RUN(test_table_parse_product_line);

    return MT_RESULT();
}