#include "test_framework.h"
#include "support.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
 * Extra tests added during the coverage extension. They exercise defensive
 * branches and error paths that the behaviour-oriented suite did not reach.
 */

AI_TEST("unit", test_cart_null_guards) {
    us_cart_t cart;
    us_product_t product;

    us_cart_init(NULL);
    us_cart_init(&cart);
    AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 100, 5), US_OK);
    AI_EQ_INT(us_cart_add(NULL, &product, 1), US_ERR_ARGUMENT);
    AI_EQ_INT(us_cart_add(&cart, NULL, 1), US_ERR_ARGUMENT);
    AI_EQ_INT(us_cart_remove(NULL, "BOOK"), US_ERR_ARGUMENT);
    AI_EQ_INT(us_cart_remove(&cart, NULL), US_ERR_ARGUMENT);
    AI_EQ_LL(us_cart_subtotal(NULL), 0);
    us_cart_clear(NULL);
    us_cart_clear(&cart);
}

AI_TEST("unit", test_storage_null_guards) {
    us_repository_t repo;
    us_product_t product;
    us_product_t results[2];

    us_repository_init(NULL);
    us_repository_init(&repo);
    AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 100, 5), US_OK);
    AI_EQ_INT(us_repository_put(NULL, &product), US_ERR_ARGUMENT);
    AI_EQ_INT(us_repository_put(&repo, NULL), US_ERR_ARGUMENT);
    AI_EQ_INT(us_repository_put(&repo, &product), US_OK);
    AI_ASSERT(us_repository_find(NULL, "BOOK") == NULL);
    AI_ASSERT(us_repository_find(&repo, NULL) == NULL);
    AI_EQ_INT(us_repository_search(NULL, "Book", results, 2), 0);
    AI_EQ_INT(us_repository_search(&repo, NULL, results, 2), 0);
    AI_EQ_INT(us_repository_search(&repo, "Book", NULL, 2), 0);
    AI_EQ_INT(us_repository_search(&repo, "Book", results, 0), 0);
}

AI_TEST("unit", test_storage_io_errors) {
    us_repository_t repo;
    us_product_t product;

    us_repository_init(&repo);
    AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 100, 5), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &product), US_OK);

    AI_EQ_INT(us_repository_save(NULL, "/tmp/ai_unishop_save.bin"), US_ERR_ARGUMENT);
    AI_EQ_INT(us_repository_save(&repo, NULL), US_ERR_ARGUMENT);
    AI_EQ_INT(us_repository_save(&repo, "/tmp/ai_no_such_dir_xyz/file.bin"), US_ERR_IO);

    AI_EQ_INT(us_repository_load(NULL, "/tmp/ai_unishop_save.bin"), US_ERR_ARGUMENT);
    AI_EQ_INT(us_repository_load(&repo, NULL), US_ERR_ARGUMENT);
    AI_EQ_INT(us_repository_load(&repo, "/tmp/ai_no_such_dir_xyz/file.bin"), US_ERR_IO);
}

AI_TEST("unit", test_files_error_paths) {
    char source[] = "/tmp/ai_unishop_src_XXXXXX";
    char destination[] = "/tmp/ai_unishop_dst_XXXXXX";
    char long_name[300];
    us_product_t product;
    us_product_t parsed;
    char content[16];
    char line[] = "BOOK,Book,1000,5   \t";
    uint8_t big[200];
    int src_fd;
    int dst_fd;
    FILE *file;
    size_t bytes;

    us_repository_t repo;
    us_repository_init(&repo);

    AI_EQ_INT(us_export_csv(NULL, "/tmp", "x.csv"), US_ERR_ARGUMENT);
    AI_EQ_INT(us_export_csv(&repo, NULL, "x.csv"), US_ERR_ARGUMENT);
    AI_EQ_INT(us_export_csv(&repo, "/tmp", NULL), US_ERR_ARGUMENT);
    AI_EQ_INT(us_export_csv(&repo, "/tmp/ai_no_such_dir_xyz", "x.csv"), US_ERR_IO);

    AI_EQ_INT(us_backup_file(NULL, "/tmp/x"), US_ERR_ARGUMENT);
    AI_EQ_INT(us_backup_file("/tmp/x", NULL), US_ERR_ARGUMENT);
    memset(long_name, 'a', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    AI_EQ_INT(us_backup_file(long_name, "b"), US_ERR_RANGE);
    AI_EQ_INT(us_backup_file("/tmp/ai_no_such_file_xyz", "/tmp/ai_out_xyz"), US_ERR_IO);

    src_fd = mkstemp(source);
    dst_fd = mkstemp(destination);
    AI_ASSERT(src_fd >= 0 && dst_fd >= 0);
    close(dst_fd);
    AI_ASSERT(write(src_fd, "payload", 7) == 7);
    close(src_fd);
    AI_EQ_INT(us_backup_file(source, destination), US_OK);
    file = fopen(destination, "rb");
    AI_ASSERT(file != NULL);
    bytes = fread(content, 1, sizeof(content) - 1, file);
    content[bytes] = '\0';
    fclose(file);
    unlink(source);
    unlink(destination);
    AI_EQ_STR(content, "payload");

    AI_EQ_INT(us_parse_product_line(NULL, 0, &parsed), US_ERR_ARGUMENT);
    AI_EQ_INT(us_parse_product_line((const uint8_t *)line, strlen(line), NULL),
              US_ERR_ARGUMENT);
    memset(big, 'x', sizeof(big));
    AI_EQ_INT(us_parse_product_line(big, sizeof(big), &parsed), US_ERR_RANGE);
    AI_EQ_INT(us_parse_product_line((const uint8_t *)line, strlen(line), &parsed), US_OK);
    AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 1000, 5), US_OK);
    AI_EQ_STR(parsed.sku, product.sku);
}

AI_TEST("unit", test_auth_null_and_capacity) {
    us_auth_t auth;
    char username[US_USER_MAX];
    char email[US_EMAIL_MAX];
    char token[US_TOKEN_MAX];
    size_t i;

    us_auth_init(NULL);
    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(NULL, "u", "secret123", "u@x"), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_register(&auth, NULL, "secret123", "u@x"), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_register(&auth, "u", NULL, "u@x"), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_register(&auth, "u", "secret123", NULL), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_login(NULL, "u", "secret123", 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_login(&auth, NULL, "secret123", 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_login(&auth, "u", NULL, 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_issue_reset(NULL, "u", 0, token, sizeof(token)), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_issue_reset(&auth, NULL, 0, token, sizeof(token)), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_issue_reset(&auth, "u", 0, NULL, 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_issue_reset(&auth, "ghost", 0, token, sizeof(token)),
              US_ERR_NOT_FOUND);
    AI_EQ_INT(us_auth_reset_password(NULL, "u", token, "newsecret1", 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_reset_password(&auth, NULL, token, "newsecret1", 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_reset_password(&auth, "u", NULL, "newsecret1", 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_reset_password(&auth, "u", token, NULL, 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_reset_password(&auth, "ghost", "token", "newsecret1", 0),
              US_ERR_AUTH);

    for (i = 0; i < US_USERS_MAX; ++i) {
        snprintf(username, sizeof(username), "user%02u", (unsigned)i);
        snprintf(email, sizeof(email), "user%02u@example.com", (unsigned)i);
        AI_EQ_INT(us_auth_register(&auth, username, "secret123", email), US_OK);
    }
    AI_EQ_INT(us_auth_register(&auth, "overflow", "secret123", "o@x"), US_ERR_RANGE);
}

AI_TEST("unit", test_order_null_and_total_failure) {
    us_order_t order;
    us_cart_t cart;
    us_product_t product;

    AI_EQ_INT(us_order_create(NULL, 1, "u", &cart, NULL, 0, 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_order_create(&order, 1, NULL, &cart, NULL, 0, 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_order_create(&order, 1, "u", NULL, NULL, 0, 0), US_ERR_ARGUMENT);
    AI_EQ_INT(us_order_pay(NULL), US_ERR_ARGUMENT);
    AI_EQ_INT(us_order_ship(NULL), US_ERR_STATE);
    AI_EQ_INT(us_order_cancel(NULL), US_ERR_STATE);

    AI_EQ_INT(us_product_init(&product, "BOOK", "Book", 1000, 5), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &product, 2), US_OK);
    AI_EQ_INT(us_order_create(&order, 2, "u", &cart, NULL, 0, 10001), US_ERR_ARGUMENT);
    AI_EQ_INT(product.stock, 5);
    AI_EQ_INT(cart.count, 1);
}

AI_TEST("unit", test_cart_subtotal_saturates_on_add) {
    us_product_t first;
    us_product_t second;
    us_cart_t cart;

    AI_EQ_INT(us_product_init(&first, "A", "A", INT64_MAX / 2 + 1, 10), US_OK);
    AI_EQ_INT(us_product_init(&second, "B", "B", INT64_MAX / 2 + 1, 10), US_OK);
    us_cart_init(&cart);
    AI_EQ_INT(us_cart_add(&cart, &first, 1), US_OK);
    AI_EQ_INT(us_cart_add(&cart, &second, 1), US_OK);
    AI_EQ_LL(us_cart_subtotal(&cart), INT64_MAX);
}

AI_TEST("unit", test_product_null_guards) {
    AI_EQ_INT(us_product_reserve(NULL, 1), US_ERR_ARGUMENT);
    AI_EQ_INT(us_product_release(NULL, 1), US_ERR_ARGUMENT);
}