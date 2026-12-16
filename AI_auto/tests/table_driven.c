#include "test_framework.h"
#include "support.h"

AI_TEST("table", test_table_product_validation) {
    static const struct {
        const char *sku;
        const char *name;
        int64_t price;
        int stock;
        int expected;
    } cases[] = {
        {"BOOK", "Book", 1000, 5, US_OK},
        {NULL, "Book", 1000, 5, US_ERR_ARGUMENT},
        {"BOOK", NULL, 1000, 5, US_ERR_ARGUMENT},
        {"BOOK", "Book", 1000, -1, US_ERR_ARGUMENT},
        {"", "Book", 1000, 5, US_ERR_ARGUMENT},
        {"BOOK", "", 1000, 5, US_ERR_ARGUMENT},
        {"0123456789ABCDEFG", "Book", 1000, 5, US_ERR_RANGE},
        {"BOOK", "0123456789012345678901234567890123456789012345678901234567890123X",
         1000, 5, US_ERR_RANGE},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        ai_guarded_product_t guarded;
        int rc;
        memset(&guarded, 0, sizeof(guarded));
        rc = us_product_init(&guarded.value, cases[i].sku, cases[i].name, cases[i].price,
                             cases[i].stock);
        AI_ASSERT_MSG(rc == cases[i].expected, "case %u: expected %d, got %d",
                      (unsigned)i, cases[i].expected, rc);
        AI_ASSERT_MSG(ai_guard_is_clean(guarded.guard, sizeof(guarded.guard)),
                      "case %u: buffer overflow past product struct", (unsigned)i);
    }
}

AI_TEST("table", test_table_reserve_release_boundaries) {
    enum { OP_RESERVE, OP_RELEASE };
    static const struct {
        const char *name;
        int operation;
        int stock;
        int quantity;
        int expected;
        int expected_stock;
    } cases[] = {
        {"reserve all stock", OP_RESERVE, 5, 5, US_OK, 0},
        {"reserve one too many", OP_RESERVE, 5, 6, US_ERR_STOCK, 5},
        {"reserve zero from empty", OP_RESERVE, 0, 0, US_OK, 0},
        {"reserve zero", OP_RESERVE, 5, 0, US_OK, 5},
        {"reserve negative", OP_RESERVE, 5, -1, US_ERR_ARGUMENT, 5},
        {"release", OP_RELEASE, 5, 3, US_OK, 8},
        {"release zero", OP_RELEASE, 5, 0, US_OK, 5},
        {"release negative", OP_RELEASE, 5, -2, US_ERR_ARGUMENT, 5},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_product_t product;
        int rc;
        AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 100, cases[i].stock), US_OK);
        rc = cases[i].operation == OP_RESERVE
                 ? us_product_reserve(&product, cases[i].quantity)
                 : us_product_release(&product, cases[i].quantity);
        AI_ASSERT_MSG(rc == cases[i].expected, "case %s: expected %d, got %d", cases[i].name,
                      cases[i].expected, rc);
        AI_ASSERT_MSG(product.stock == cases[i].expected_stock,
                      "case %s: expected stock %d, got %d", cases[i].name,
                      cases[i].expected_stock, product.stock);
    }
}

AI_TEST("table", test_table_cart_add) {
    static const struct {
        const char *name;
        int preset_quantity; /* -1 means the product is absent */
        int add_quantity;
        int expected;
        int expected_quantity;
    } cases[] = {
        {"new line", -1, 2, US_OK, 2},
        {"accumulate", 2, 3, US_OK, 5},
        {"zero quantity", 2, 0, US_ERR_ARGUMENT, 2},
        {"negative quantity", 2, -1, US_ERR_ARGUMENT, 2},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_cart_t cart;
        us_product_t product;
        int rc;
        AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 100, 100), US_OK);
        us_cart_init(&cart);
        if (cases[i].preset_quantity >= 0) {
            AI_EQ_INT(us_cart_add(&cart, &product, cases[i].preset_quantity), US_OK);
        }
        rc = us_cart_add(&cart, &product, cases[i].add_quantity);
        AI_ASSERT_MSG(rc == cases[i].expected, "case %s: expected %d, got %d", cases[i].name,
                      cases[i].expected, rc);
        AI_ASSERT_MSG(cart.count == 1, "case %s: expected one line, got %u", cases[i].name,
                      (unsigned)cart.count);
        AI_ASSERT_MSG(cart.lines[0].quantity == cases[i].expected_quantity,
                      "case %s: expected quantity %d, got %d", cases[i].name,
                      cases[i].expected_quantity, cart.lines[0].quantity);
    }
}

AI_TEST("table", test_table_pricing_coupons) {
    static const struct {
        const char *coupon;
        int64_t subtotal;
        int vip;
        int64_t expected_discount;
        int64_t expected_shipping;
        int64_t expected_total;
    } cases[] = {
        {NULL, 1000, 0, 0, 499, 1499},
        {"SAVE10", 10000, 0, 0, 0, 10000},
        {"SAVE10", 10001, 0, 1000, 0, 9001},
        {"SAVE10", 5000, 0, 0, 499, 5499},
        {"FIXED5", 300, 0, 300, 499, 499},
        {"FIXED5", 5000, 0, 500, 499, 4999},
        {"UNKNOWN", 2000, 0, 0, 499, 2499},
        {NULL, 20000, 1, 1000, 0, 19000},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_cart_t cart;
        us_product_t product;
        us_price_t price;
        AI_EQ_INT(us_product_init(&product, "ITEM", "Item", cases[i].subtotal, 10), US_OK);
        us_cart_init(&cart);
        AI_EQ_INT(us_cart_add(&cart, &product, 1), US_OK);
        AI_EQ_INT(us_calculate_total(&cart, cases[i].coupon, cases[i].vip, 0, &price), US_OK);
        AI_ASSERT_MSG(price.discount == cases[i].expected_discount,
                      "case %u: expected discount %lld, got %lld", (unsigned)i,
                      (long long)cases[i].expected_discount, (long long)price.discount);
        AI_ASSERT_MSG(price.shipping == cases[i].expected_shipping,
                      "case %u: expected shipping %lld, got %lld", (unsigned)i,
                      (long long)cases[i].expected_shipping, (long long)price.shipping);
        AI_ASSERT_MSG(price.total == cases[i].expected_total,
                      "case %u: expected total %lld, got %lld", (unsigned)i,
                      (long long)cases[i].expected_total, (long long)price.total);
    }
}

AI_TEST("table", test_table_tax_basis_points) {
    static const struct {
        int basis_points;
        int expected;
        int64_t expected_tax;
        int64_t expected_total;
    } cases[] = {
        {0, US_OK, 0, 10000},
        {2000, US_OK, 2000, 12000},
        {10000, US_OK, 10000, 20000},
        {10001, US_ERR_ARGUMENT, 0, 0},
        {-1, US_ERR_ARGUMENT, 0, 0},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_cart_t cart;
        us_product_t product;
        us_price_t price;
        int rc;
        AI_EQ_INT(us_product_init(&product, "ITEM", "Item", 10000, 10), US_OK);
        us_cart_init(&cart);
        AI_EQ_INT(us_cart_add(&cart, &product, 1), US_OK);
        rc = us_calculate_total(&cart, NULL, 0, cases[i].basis_points, &price);
        AI_ASSERT_MSG(rc == cases[i].expected, "case %d bp: expected %d, got %d",
                      cases[i].basis_points, cases[i].expected, rc);
        if (rc == US_OK) {
            AI_ASSERT_MSG(price.tax == cases[i].expected_tax,
                          "case %d bp: expected tax %lld, got %lld", cases[i].basis_points,
                          (long long)cases[i].expected_tax, (long long)price.tax);
            AI_ASSERT_MSG(price.total == cases[i].expected_total,
                          "case %d bp: expected total %lld, got %lld", cases[i].basis_points,
                          (long long)cases[i].expected_total, (long long)price.total);
        }
    }
}

AI_TEST("table", test_table_auth_register) {
    static const struct {
        const char *username;
        const char *password;
        const char *email;
        int expected;
    } cases[] = {
        {"alice", "secret123", "alice@example.com", US_OK},
        {"bob", "12345678", "bob@example.com", US_OK},
        {"carol", "1234567", "carol@example.com", US_ERR_ARGUMENT},
        {"alice", "secret123", "alice2@example.com", US_ERR_STATE},
        {NULL, "secret123", "null@example.com", US_ERR_ARGUMENT},
    };
    us_auth_t auth;
    size_t i;

    us_auth_init(&auth);
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        int rc = us_auth_register(&auth, cases[i].username, cases[i].password,
                                  cases[i].email);
        AI_ASSERT_MSG(rc == cases[i].expected, "case %u: expected %d, got %d", (unsigned)i,
                      cases[i].expected, rc);
    }
}

AI_TEST("table", test_table_reset_token_expiry) {
    static const struct {
        const char *name;
        long offset;
        int wrong_token;
        int expected;
    } cases[] = {
        {"immediately", 0, 0, US_OK},
        {"just before expiry", 899, 0, US_OK},
        {"at expiry boundary", 900, 0, US_ERR_AUTH},
        {"after expiry", 901, 0, US_ERR_AUTH},
        {"wrong token", 100, 1, US_ERR_AUTH},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_auth_t auth;
        char token[US_TOKEN_MAX];
        char presented[US_TOKEN_MAX];
        int rc;
        us_auth_init(&auth);
        AI_EQ_INT(us_auth_register(&auth, "frank", "secret123", "frank@example.com"), US_OK);
        AI_EQ_INT(us_auth_issue_reset(&auth, "frank", 1000, token, sizeof(token)), US_OK);
        snprintf(presented, sizeof(presented), "%s", token);
        if (cases[i].wrong_token) {
            presented[0] = presented[0] == '0' ? '1' : '0';
        }
        rc = us_auth_reset_password(&auth, "frank", presented, "newsecret1",
                                    1000 + cases[i].offset);
        AI_ASSERT_MSG(rc == cases[i].expected, "case %s: expected %d, got %d", cases[i].name,
                      cases[i].expected, rc);
    }
}

AI_TEST("table", test_table_parse_product_line) {
    static const struct {
        const char *line;
        int expected;
        int64_t price;
        int stock;
    } cases[] = {
        {"BOOK,Book,1000,5", US_OK, 1000, 5},
        {"BOOK,Book,1000", US_ERR_FORMAT, 0, 0},
        {"BOOK,Book,1000,5,junk", US_ERR_FORMAT, 0, 0},
        {"", US_ERR_FORMAT, 0, 0},
        {"BOOK,Book,-100,5", US_ERR_FORMAT, 0, 0},
        {"BOOK,Book,1000,-1", US_ERR_ARGUMENT, 0, 0},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_product_t product;
        int rc;
        memset(&product, 0, sizeof(product));
        rc = us_parse_product_line((const uint8_t *)cases[i].line, strlen(cases[i].line),
                                   &product);
        AI_ASSERT_MSG(rc == cases[i].expected, "case %u (%s): expected %d, got %d",
                      (unsigned)i, cases[i].line, cases[i].expected, rc);
        if (rc == US_OK) {
            AI_ASSERT_MSG(product.price_cents == cases[i].price,
                          "case %u: expected price %lld, got %lld", (unsigned)i,
                          (long long)cases[i].price, (long long)product.price_cents);
            AI_ASSERT_MSG(product.stock == cases[i].stock, "case %u: expected stock %d, got %d",
                          (unsigned)i, cases[i].stock, product.stock);
        }
    }
}