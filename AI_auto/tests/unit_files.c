#include "test_framework.h"
#include "support.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

AI_TEST("unit", test_files_export_csv_writes_rows) {
    char directory[] = "/tmp/ai_unishop_csv_XXXXXX";
    char path[160];
    char expected[512];
    char actual[512];
    FILE *file;
    size_t bytes;
    us_repository_t repo;
    us_product_t book;
    us_product_t pen;

    AI_ASSERT_MSG(mkdtemp(directory) != NULL, "mkdtemp failed for %s", directory);
    us_repository_init(&repo);
    AI_EQ_INT(us_product_init(&book, "BOOK", "Book", 1000, 5), US_OK);
    AI_EQ_INT(us_product_init(&pen, "PEN", "Pen", 250, 10), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &book), US_OK);
    AI_EQ_INT(us_repository_put(&repo, &pen), US_OK);

    AI_EQ_INT(us_export_csv(&repo, directory, "products.csv"), US_OK);
    snprintf(expected, sizeof(expected),
             "sku,name,price_cents,stock\n"
             "BOOK,Book,1000,5\n"
             "PEN,Pen,250,10\n");
    snprintf(path, sizeof(path), "%s/products.csv", directory);
    file = fopen(path, "rb");
    AI_ASSERT_MSG(file != NULL, "exported csv not found at %s", path);
    bytes = fread(actual, 1, sizeof(actual) - 1, file);
    actual[bytes] = '\0';
    fclose(file);
    unlink(path);
    rmdir(directory);
    AI_EQ_STR(actual, expected);
}

AI_TEST("unit", test_files_backup_rejects_shell_injection) {
    AI_EQ_INT(us_backup_file("no_such_file;true", "/tmp/ai_unishop_backup_out"), US_ERR_ARGUMENT);
    AI_EQ_INT(us_backup_file("source", "destination;true"), US_ERR_ARGUMENT);
}

AI_TEST("unit", test_files_export_csv_rejects_long_path) {
    us_repository_t repo;
    char directory[160];
    char filename[80];

    us_repository_init(&repo);
    memset(directory, 'd', sizeof(directory) - 1);
    directory[sizeof(directory) - 1] = '\0';
    memset(filename, 'f', sizeof(filename) - 1);
    filename[sizeof(filename) - 1] = '\0';

    AI_EQ_INT(us_export_csv(&repo, directory, filename), US_ERR_RANGE);
}