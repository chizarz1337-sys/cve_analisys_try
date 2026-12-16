#include "test_framework.h"
#include "support.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

AI_TEST("unit", test_storage_put_find_roundtrip) {
    us_repository_t repo;
    us_product_t book;
    us_product_t pen;
    us_product_t *found;
    us_product_t updated;

    us_repository_init(&repo);
    AI_EQ_INT(us_product_init(&book, "BOOK", "Testing in C", 4999, 10), US_OK);
    AI_EQ_INT(us_product_init(&pen, "PEN", "Blue pen", 150, 20), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &book), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &pen), US_OK);
    AI_EQ_INT(repo.count, 2);

    found = us_repository_find(&repo, "BOOK");
    AI_ASSERT(found != NULL);
    AI_EQ_STR(found->name, "Testing in C");
    AI_ASSERT(us_repository_find(&repo, "MISSING") == NULL);

    AI_EQ_INT(us_product_init(&updated, "BOOK", "Testing in C, 2nd ed", 5999, 3), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &updated), US_OK);
    AI_EQ_INT(repo.count, 2);
    AI_EQ_STR(us_repository_find(&repo, "BOOK")->name, "Testing in C, 2nd ed");
}

AI_TEST("unit", test_storage_capacity_limit) {
    ai_guarded_repository_t guarded;
    us_product_t products[US_PRODUCTS_MAX + 1];
    char sku[US_SKU_MAX];
    size_t i;

    memset(&guarded, 0, sizeof(guarded));
    us_repository_init(&guarded.value);
    for (i = 0; i < US_PRODUCTS_MAX; ++i) {
        snprintf(sku, sizeof(sku), "SKU%02u", (unsigned)i);
        AI_EQ_INT(us_product_init(&products[i], sku, "Item", 100, 10), US_OK);
        AI_EQ_INT(us_repository_put(&guarded.value, &products[i]), US_OK);
    }
    AI_EQ_INT(guarded.value.count, US_PRODUCTS_MAX);

    AI_EQ_INT(us_product_init(&products[US_PRODUCTS_MAX], "OVERFLOW", "Item", 100, 10), US_OK);
    AI_EQ_INT(us_repository_put(&guarded.value, &products[US_PRODUCTS_MAX]), US_ERR_RANGE);
    AI_EQ_INT(guarded.value.count, US_PRODUCTS_MAX);
    AI_ASSERT_MSG(ai_guard_is_clean(guarded.guard, sizeof(guarded.guard)),
                  "repository capacity overflow wrote past products[US_PRODUCTS_MAX]");
}

AI_TEST("unit", test_storage_load_truncated_file) {
    char path[] = "/tmp/ai_unishop_load_XXXXXX";
    us_repository_t repo;
    int fd;
    const char *payload = "truncated";

    fd = mkstemp(path);
    AI_ASSERT_MSG(fd >= 0, "mkstemp failed for %s", path);
    AI_ASSERT(write(fd, payload, strlen(payload)) == (ssize_t)strlen(payload));
    close(fd);

    us_repository_init(&repo);
    AI_EQ_INT(us_repository_load(&repo, path), US_ERR_FORMAT);
    unlink(path);
}