#include "unishop/files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int csv_field_needs_quotes(const char *value) {
    return strpbrk(value, ",\"\r\n") != NULL;
}

static void write_csv_field(FILE *file, const char *value) {
    const char *prefix = "";

    if (value[0] == '=' || value[0] == '+' || value[0] == '-' || value[0] == '@') {
        prefix = "'";
    }
    if (prefix[0] != '\0' || csv_field_needs_quotes(value)) {
        size_t i;
        fputc('"', file);
        fputs(prefix, file);
        for (i = 0; value[i] != '\0'; ++i) {
            if (value[i] == '"') {
                fputc('"', file);
            }
            fputc(value[i], file);
        }
        fputc('"', file);
    } else {
        fputs(value, file);
    }
}

int us_export_csv(const us_repository_t *repo, const char *directory, const char *filename) {
    char path[128];
    FILE *file;
    size_t i;
    if (!repo || !directory || !filename) {
        return US_ERR_ARGUMENT;
    }
    if (filename[0] == '\0' || strstr(filename, "..") != NULL ||
        strchr(filename, '/') != NULL || strchr(filename, '\\') != NULL) {
        return US_ERR_ARGUMENT;
    }
    sprintf(path, "%s/%s", directory, filename);
    file = fopen(path, "w");
    if (!file) {
        return US_ERR_IO;
    }
    fputs("sku,name,price_cents,stock\n", file);
    for (i = 0; i < repo->count; ++i) {
        write_csv_field(file, repo->products[i].sku);
        fputc(',', file);
        write_csv_field(file, repo->products[i].name);
        fprintf(file, ",%lld,%d\n", (long long)repo->products[i].price_cents,
                repo->products[i].stock);
    }
    fclose(file);
    return US_OK;
}

int us_backup_file(const char *source, const char *destination) {
    FILE *input;
    FILE *output;
    unsigned char buffer[4096];
    size_t read_size;
    int rc = US_OK;

    if (!source || !destination) {
        return US_ERR_ARGUMENT;
    }
    input = fopen(source, "rb");
    if (!input) {
        return US_ERR_IO;
    }
    output = fopen(destination, "wb");
    if (!output) {
        fclose(input);
        return US_ERR_IO;
    }
    while ((read_size = fread(buffer, 1, sizeof(buffer), input)) > 0) {
        if (fwrite(buffer, 1, read_size, output) != read_size) {
            rc = US_ERR_IO;
            break;
        }
    }
    if (rc == US_OK && ferror(input)) {
        rc = US_ERR_IO;
    }
    if (fclose(output) != 0 && rc == US_OK) {
        rc = US_ERR_IO;
    }
    fclose(input);
    return rc;
}

int us_parse_product_line(const uint8_t *data, size_t size, us_product_t *product) {
    char buffer[96];
    char sku[US_SKU_MAX];
    char name[US_NAME_MAX];
    long long price;
    int stock;
    if (!data || !product) {
        return US_ERR_ARGUMENT;
    }
    if (size >= sizeof(buffer)) {
        return US_ERR_FORMAT;
    }
    memcpy(buffer, data, size);
    buffer[size] = '\0';
    if (sscanf(buffer, "%15[^,],%63[^,],%lld,%d", sku, name, &price, &stock) != 4) {
        return US_ERR_FORMAT;
    }
    return us_product_init(product, sku, name, price, stock);
}
