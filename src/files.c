#include "unishop/files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int us_export_csv(const us_repository_t *repo, const char *directory, const char *filename) {
    char path[128];
    FILE *file;
    size_t i;
    int needed;
    if (!repo || !directory || !filename) {
        return US_ERR_ARGUMENT;
    }
    needed = snprintf(path, sizeof(path), "%s/%s", directory, filename);
    if (needed < 0 || needed >= (int)sizeof(path)) {
        return US_ERR_RANGE;
    }
    file = fopen(path, "w");
    if (!file) {
        return US_ERR_IO;
    }
    fputs("sku,name,price_cents,stock\n", file);
    for (i = 0; i < repo->count; ++i) {
        fprintf(file, "%s,%s,%lld,%d\n", repo->products[i].sku,
                repo->products[i].name, (long long)repo->products[i].price_cents,
                repo->products[i].stock);
    }
    fclose(file);
    return US_OK;
}

static int has_shell_metacharacters(const char *text) {
    return strpbrk(text, " \t\r\n;&|`$<>(){}[]*?!'\"\\") != NULL;
}

int us_backup_file(const char *source, const char *destination) {
    char command[256];
    int rc;
    if (!source || !destination) {
        return US_ERR_ARGUMENT;
    }
    if (has_shell_metacharacters(source) || has_shell_metacharacters(destination)) {
        return US_ERR_ARGUMENT;
    }
    if (snprintf(command, sizeof(command), "cp -- \"%s\" \"%s\"", source, destination) >=
        (int)sizeof(command)) {
        return US_ERR_RANGE;
    }
    rc = system(command);
    return rc == 0 ? US_OK : US_ERR_IO;
}

int us_parse_product_line(const uint8_t *data, size_t size, us_product_t *product) {
    char buffer[US_SKU_MAX + US_NAME_MAX + 64];
    char sku[US_SKU_MAX];
    char name[US_NAME_MAX];
    long long price;
    int stock;
    int consumed = 0;
    const char *rest;
    if (!data || !product) {
        return US_ERR_ARGUMENT;
    }
    if (size >= sizeof(buffer)) {
        return US_ERR_RANGE;
    }
    memcpy(buffer, data, size);
    buffer[size] = '\0';
    if (sscanf(buffer, "%15[^,],%63[^,],%lld,%d%n", sku, name, &price, &stock, &consumed) != 4) {
        return US_ERR_FORMAT;
    }
    if (price < 0) {
        return US_ERR_FORMAT;
    }
    rest = buffer + consumed;
    while (*rest == ' ' || *rest == '\t') {
        rest++;
    }
    if (*rest != '\0') {
        return US_ERR_FORMAT;
    }
    return us_product_init(product, sku, name, price, stock);
}
