#include "minitest.h"
#include "test_util.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "unishop/auth.h"
#include "unishop/files.h"
#include "unishop/order.h"
#include "unishop/storage.h"

static void test_integration_purchase_flow(void) {
    us_product_t a;
    us_product_t b;
    us_cart_t cart;
    us_order_t order;

    test_make_product(&a, "A", "Alpha", 1000, 5);
    test_make_product(&b, "B", "Beta", 2500, 4);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &a, 2));
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &b, 1));

    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 1, "student", &cart, "SAVE10", 0, 2000));
    MT_ASSERT_INT_EQ(US_ORDER_NEW, order.status);
    MT_ASSERT_INT_EQ(3, a.stock);
    MT_ASSERT_INT_EQ(3, b.stock);
    MT_ASSERT_INT_EQ(0, cart.count);
    MT_ASSERT_INT64_EQ(4500, order.price.subtotal);

    MT_ASSERT_INT_EQ(US_OK, us_order_pay(&order));
    MT_ASSERT_INT_EQ(US_ORDER_PAID, order.status);
    MT_ASSERT_INT_EQ(US_OK, us_order_ship(&order));
    MT_ASSERT_INT_EQ(US_ORDER_SHIPPED, order.status);
}

static void test_integration_cancel_releases_stock(void) {
    us_product_t product;
    us_cart_t cart;
    us_order_t order;

    test_make_product(&product, "A", "Alpha", 1000, 8);
    us_cart_init(&cart);
    MT_ASSERT_INT_EQ(US_OK, us_cart_add(&cart, &product, 3));
    MT_ASSERT_INT_EQ(US_OK, us_order_create(&order, 1, "student", &cart, NULL, 0, 0));
    MT_ASSERT_INT_EQ(5, product.stock);
    MT_ASSERT_INT_EQ(US_OK, us_order_cancel(&order));
    MT_ASSERT_INT_EQ(8, product.stock);
    MT_ASSERT_INT_EQ(US_ORDER_CANCELLED, order.status);
}

static void test_integration_storage_csv_parse_roundtrip(void) {
    char *directory = test_temp_dir();
    char binary_path[1024];
    char csv_path[1024];
    char content[4096];
    size_t size = 0;
    us_repository_t repo;
    us_repository_t loaded;
    us_product_t product;
    us_product_t parsed;

    MT_ASSERT_NOT_NULL(directory);
    snprintf(binary_path, sizeof(binary_path), "%s/products.bin", directory);
    snprintf(csv_path, sizeof(csv_path), "%s/products.csv", directory);

    us_repository_init(&repo);
    test_make_product(&product, "A-1", "Keyboard", 2000, 5);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, binary_path));

    us_repository_init(&loaded);
    MT_ASSERT_INT_EQ(US_OK, us_repository_load(&loaded, binary_path));
    MT_ASSERT_INT_EQ(1, loaded.count);

    MT_ASSERT_INT_EQ(US_OK, us_export_csv(&loaded, directory, "products.csv"));
    MT_ASSERT_INT_EQ(0, test_read_file(csv_path, content, sizeof(content) - 1, &size));
    content[size] = '\0';
    MT_ASSERT_STR_EQ("sku,name,price_cents,stock\nA-1,Keyboard,2000,5\n", content);
    MT_ASSERT_INT_EQ(US_OK, us_parse_product_line((const uint8_t *)"A-1,Keyboard,2000,5", 19, &parsed));
    MT_ASSERT_STR_EQ("A-1", parsed.sku);
    MT_ASSERT_STR_EQ("Keyboard", parsed.name);
    MT_ASSERT_INT64_EQ(2000, parsed.price_cents);

    test_remove_dir(directory);
    free(directory);
}

static void test_integration_auth_reset_flow(void) {
    us_auth_t auth;
    char token[64];

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "Alice", "Passw0rd", "a@b.c"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "alice", "Passw0rd", 10));
    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "alice", 20, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_OK, us_auth_reset_password(&auth, "alice", token, "NewPass1", 30));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "alice", "Passw0rd", 40));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "alice", "NewPass1", 50));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "alice", token, "Other123", 60));
}

static void test_integration_corrupted_storage_recovery(void) {
    char *directory = test_temp_dir();
    char path[1024];
    char content[4096];
    size_t size = 0;
    us_repository_t repo;
    us_repository_t loaded;
    us_product_t product;
    us_product_t sentinel;

    MT_ASSERT_NOT_NULL(directory);
    snprintf(path, sizeof(path), "%s/products.bin", directory);

    us_repository_init(&repo);
    test_make_product(&product, "A", "Alpha", 1000, 5);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&repo, &product));
    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, path));
    MT_ASSERT_INT_EQ(0, test_read_file(path, content, sizeof(content), &size));
    MT_ASSERT_TRUE(size > 1);
    MT_ASSERT_INT_EQ(0, test_write_file(path, content, size - 1));

    us_repository_init(&loaded);
    test_make_product(&sentinel, "KEEP", "Keep", 100, 1);
    MT_ASSERT_INT_EQ(US_OK, us_repository_put(&loaded, &sentinel));
    MT_ASSERT_INT_EQ(US_ERR_FORMAT, us_repository_load(&loaded, path));
    MT_ASSERT_INT_EQ(1, loaded.count);
    MT_ASSERT_STR_EQ("KEEP", loaded.products[0].sku);

    MT_ASSERT_INT_EQ(US_OK, us_repository_save(&repo, path));
    MT_ASSERT_INT_EQ(US_OK, us_repository_load(&loaded, path));
    MT_ASSERT_INT_EQ(1, loaded.count);
    MT_ASSERT_STR_EQ("A", loaded.products[0].sku);

    test_remove_dir(directory);
    free(directory);
}

static void test_integration_fuzz_corpus_parser(void) {
    static const char *cases[] = {
        "SKU,Name,1000,5",
        "A,B,0,0",
        "A,B,-1,5",
        "A,B,1000,-1",
        "A,B,999999999999999999999999,5",
        "A,B,1000",
        "A,B",
        "A",
        "",
        "A,B,1000,5,garbage",
        "A,,1000,5",
        ",B,1000,5"
    };
    uint8_t large[1024];
    size_t i;

    memset(large, 'A', sizeof(large));
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_product_t product;
        (void)us_parse_product_line((const uint8_t *)cases[i], strlen(cases[i]), &product);
    }
    MT_ASSERT_INT_EQ(US_ERR_FORMAT,
                     us_parse_product_line(large, sizeof(large), &(us_product_t){0}));
}

void run_integration_tests(void) {
    MT_RUN(test_integration_purchase_flow);
    MT_RUN(test_integration_cancel_releases_stock);
    MT_RUN(test_integration_storage_csv_parse_roundtrip);
    MT_RUN(test_integration_auth_reset_flow);
    MT_RUN(test_integration_corrupted_storage_recovery);
    MT_RUN(test_integration_fuzz_corpus_parser);
}