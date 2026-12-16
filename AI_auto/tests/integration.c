#include "test_framework.h"
#include "support.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

AI_TEST("integration", test_integration_checkout_lifecycle) {
    us_product_t book;
    us_cart_t cart;
    us_order_t order;
    int64_t stock_before;

    AI_EQ_INT(us_product_init(&book, "BOOK", "Testing in C", 4999, 10), US_OK);
    stock_before = book.stock;
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &book, 2), US_OK);

    AI_EQ_INT(us_order_create(&order, 1, "student", &cart, NULL, 0, 2000), US_OK);
    AI_EQ_INT(order.id, 1);
    AI_EQ_STR(order.username, "student");
    AI_EQ_INT(order.status, US_ORDER_NEW);
    AI_EQ_LL(order.price.subtotal, 9998);
    AI_EQ_LL(order.price.tax, 1999);
    AI_EQ_LL(order.price.total, 11997);
    AI_EQ_INT(cart.count, 0);
    AI_EQ_LL(book.stock, stock_before - 2);

    AI_EQ_INT(us_order_pay(&order), US_OK);
    AI_EQ_INT(order.status, US_ORDER_PAID);
    AI_EQ_INT(us_order_ship(&order), US_OK);
    AI_EQ_INT(order.status, US_ORDER_SHIPPED);
}

AI_TEST("integration", test_integration_order_rolls_back_reserved_stock) {
    us_product_t first;
    us_product_t second;
    us_cart_t cart;
    us_order_t order;

    AI_EQ_INT(us_product_init(&first, "FIRST", "First", 1000, 5), US_OK);
    AI_EQ_INT(us_product_init(&second, "SECOND", "Second", 1000, 0), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &first, 2), US_OK);
    AI_EQ_INT(us_cart_add(&cart, &second, 1), US_OK);

    AI_EQ_INT(us_order_create(&order, 2, "student", &cart, NULL, 0, 0), US_ERR_STOCK);
    AI_ASSERT_MSG(first.stock == 5, "reserved stock of FIRST was not rolled back: %d",
                  first.stock);
    AI_ASSERT_MSG(second.stock == 0, "SECOND stock changed: %d", second.stock);
    AI_EQ_INT(cart.count, 2);
}

AI_TEST("integration", test_integration_cancel_restocks_once) {
    us_product_t book;
    us_cart_t cart;
    us_order_t order;

    AI_EQ_INT(us_product_init(&book, "BOOK", "Book", 1000, 10), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &book, 3), US_OK);
    AI_EQ_INT(us_order_create(&order, 3, "student", &cart, NULL, 0, 0), US_OK);
    AI_EQ_INT(book.stock, 7);

    AI_EQ_INT(us_order_cancel(&order), US_OK);
    AI_EQ_INT(order.status, US_ORDER_CANCELLED);
    AI_EQ_INT(book.stock, 10);

    AI_EQ_INT(us_order_cancel(&order), US_ERR_STATE);
    AI_EQ_INT(book.stock, 10);
}

AI_TEST("integration", test_integration_repository_persist_and_export) {
    char directory[] = "/tmp/ai_unishop_flow_XXXXXX";
    char csv_path[160];
    char saved_path[160];
    char line[256];
    FILE *file;
    us_repository_t repo;
    us_repository_t loaded;
    us_product_t book;
    us_product_t pen;
    size_t lines = 0;

    AI_ASSERT_MSG(mkdtemp(directory) != NULL, "mkdtemp failed for %s", directory);
    snprintf(saved_path, sizeof(saved_path), "%s/repo.bin", directory);

    us_repository_init(&repo);
    AI_EQ_INT(us_product_init(&book, "BOOK", "Book", 1000, 5), US_OK);
    AI_EQ_INT(us_product_init(&pen, "PEN", "Pen", 250, 10), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &book), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &pen), US_OK);

    AI_EQ_INT(us_repository_save(&repo, saved_path), US_OK);
    us_repository_init(&loaded);
    AI_EQ_INT(us_repository_load(&loaded, saved_path), US_OK);
    AI_EQ_INT(loaded.count, 2);
    AI_EQ_STR(loaded.products[0].sku, "BOOK");
    AI_EQ_STR(loaded.products[1].name, "Pen");

    AI_EQ_INT(us_export_csv(&repo, directory, "export.csv"), US_OK);
    snprintf(csv_path, sizeof(csv_path), "%s/export.csv", directory);
    file = fopen(csv_path, "rb");
    AI_ASSERT_MSG(file != NULL, "csv export missing at %s", csv_path);
    while (fgets(line, sizeof(line), file) != NULL) {
        lines++;
    }
    fclose(file);
    AI_EQ_INT(lines, 3);

    unlink(csv_path);
    unlink(saved_path);
    rmdir(directory);
}

AI_TEST("integration", test_integration_search_respects_capacity) {
    struct {
        us_product_t items[1];
        unsigned char guard[256];
    } results;
    us_repository_t repo;
    us_product_t book1;
    us_product_t book2;
    us_product_t pen;
    size_t found;

    memset(&results, 0, sizeof(results));
    us_repository_init(&repo);
    AI_EQ_INT(us_product_init(&book1, "BOOK1", "Book one", 1000, 5), US_OK);
    AI_EQ_INT(us_product_init(&book2, "BOOK2", "Book two", 2000, 5), US_OK);
    AI_EQ_INT(us_product_init(&pen, "PEN1", "Pen", 500, 5), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &book1), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &book2), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &pen), US_OK);

    found = us_repository_search(&repo, "Book", results.items, 1);
    AI_EQ_INT(found, 1);
    AI_ASSERT_MSG(strcmp(results.items[0].sku, "BOOK1") == 0,
                  "unexpected first match: %s", results.items[0].sku);
    AI_ASSERT_MSG(ai_guard_is_clean(results.guard, sizeof(results.guard)),
                  "search wrote more results than the capacity allows");
    AI_EQ_INT(us_repository_search(&repo, "Pen", results.items, 1), 1);
    AI_EQ_INT(us_repository_search(&repo, "Absent", results.items, 1), 0);
}

AI_TEST("integration", test_integration_auth_reset_flow) {
    us_auth_t auth;
    char token[US_TOKEN_MAX];

    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(&auth, "gina", "secret123", "gina@example.com"), US_OK);
    AI_EQ_INT(us_auth_issue_reset(&auth, "gina", 1000, token, sizeof(token)), US_OK);
    AI_EQ_INT(us_auth_reset_password(&auth, "gina", token, "newsecret1", 1100), US_OK);

    AI_EQ_INT(us_auth_login(&auth, "gina", "newsecret1", 1200), US_OK);
    AI_EQ_INT(us_auth_login(&auth, "gina", "secret123", 1200), US_ERR_AUTH);
    /* The reset token is single-use and must not be accepted twice. */
    AI_EQ_INT(us_auth_reset_password(&auth, "gina", token, "another123", 1300),
              US_ERR_AUTH);
}