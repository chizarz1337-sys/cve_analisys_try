#ifndef TEST_UTIL_H
#define TEST_UTIL_H

#include <stddef.h>
#include <stdio.h>

#include "unishop/product.h"

typedef struct {
    int saved_fd;
    FILE *temporary;
} test_capture_t;

char *test_temp_dir(void);
void test_remove_dir(const char *directory);
int test_write_file(const char *path, const void *data, size_t size);
int test_read_file(const char *path, void *buffer, size_t capacity, size_t *size);
void test_capture_stderr_begin(test_capture_t *capture);
void test_capture_stderr_end(test_capture_t *capture, char *buffer, size_t capacity);
void test_make_product(us_product_t *product, const char *sku, const char *name,
                       int64_t price_cents, int stock);

#endif