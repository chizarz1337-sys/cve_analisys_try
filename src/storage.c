#include "unishop/storage.h"

#include <stdio.h>
#include <string.h>

static void copy_product(us_product_t *destination, const us_product_t *source) {
    memset(destination, 0, sizeof(*destination));
    snprintf(destination->sku, sizeof(destination->sku), "%s", source->sku);
    snprintf(destination->name, sizeof(destination->name), "%s", source->name);
    destination->price_cents = source->price_cents;
    destination->stock = source->stock;
}

void us_repository_init(us_repository_t *repo) {
    if (repo) {
        repo->count = 0;
    }
}

int us_repository_put(us_repository_t *repo, const us_product_t *product) {
    us_product_t *existing;
    if (!repo || !product) {
        return US_ERR_ARGUMENT;
    }
    existing = us_repository_find(repo, product->sku);
    if (existing) {
        copy_product(existing, product);
        return US_OK;
    }
    if (repo->count >= US_PRODUCTS_MAX) {
        return US_ERR_RANGE;
    }
    copy_product(&repo->products[repo->count], product);
    repo->count++;
    return US_OK;
}

us_product_t *us_repository_find(us_repository_t *repo, const char *sku) {
    size_t i;
    if (!repo || !sku) {
        return NULL;
    }
    for (i = 0; i < repo->count; ++i) {
        if (strcmp(repo->products[i].sku, sku) == 0) {
            return &repo->products[i];
        }
    }
    return NULL;
}

size_t us_repository_search(const us_repository_t *repo, const char *text,
                            us_product_t *results, size_t capacity) {
    size_t i;
    size_t found = 0;
    if (!repo || !text || !results) {
        return 0;
    }
    for (i = 0; i < repo->count; ++i) {
        if (strstr(repo->products[i].name, text)) {
            if (found >= capacity) {
                break;
            }
            results[found++] = repo->products[i];
        }
    }
    return found;
}

int us_repository_save(const us_repository_t *repo, const char *path) {
    FILE *file;
    size_t count;
    if (!repo || !path) {
        return US_ERR_ARGUMENT;
    }
    file = fopen(path, "wb");
    if (!file) {
        return US_ERR_IO;
    }
    count = repo->count;
    if (fwrite(&count, sizeof(count), 1, file) != 1 ||
        (count > 0 && fwrite(repo->products, sizeof(us_product_t), count, file) != count)) {
        fclose(file);
        return US_ERR_IO;
    }
    fclose(file);
    return US_OK;
}

int us_repository_load(us_repository_t *repo, const char *path) {
    FILE *file;
    size_t count;
    if (!repo || !path) {
        return US_ERR_ARGUMENT;
    }
    file = fopen(path, "rb");
    if (!file) {
        return US_ERR_IO;
    }
    if (fread(&count, sizeof(count), 1, file) != 1 || count > US_PRODUCTS_MAX) {
        fclose(file);
        return US_ERR_FORMAT;
    }
    memset(repo, 0, sizeof(*repo));
    if (count > 0 && fread(repo->products, sizeof(us_product_t), count, file) != count) {
        fclose(file);
        return US_ERR_FORMAT;
    }
    repo->count = count;
    fclose(file);
    return US_OK;
}
