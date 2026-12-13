#include "unishop/storage.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define US_STORAGE_MAGIC 0x55534f50u /* "USOP" */
#define US_STORAGE_VERSION 1u

static int write_exact(FILE *file, const void *data, size_t size) {
    return fwrite(data, 1, size, file) == size ? US_OK : US_ERR_IO;
}

static int read_exact(FILE *file, void *data, size_t size) {
    return fread(data, 1, size, file) == size ? US_OK : US_ERR_FORMAT;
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
        *existing = *product;
        return US_OK;
    }
    repo->products[repo->count++] = *product;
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
    uint32_t magic = US_STORAGE_MAGIC;
    uint32_t version = US_STORAGE_VERSION;
    uint32_t count;
    size_t i;
    int rc = US_OK;

    if (!repo || !path) {
        return US_ERR_ARGUMENT;
    }
    file = fopen(path, "wb");
    if (!file) {
        return US_ERR_IO;
    }
    count = (uint32_t)repo->count;
    rc = write_exact(file, &magic, sizeof(magic));
    if (rc == US_OK) {
        rc = write_exact(file, &version, sizeof(version));
    }
    if (rc == US_OK) {
        rc = write_exact(file, &count, sizeof(count));
    }
    for (i = 0; rc == US_OK && i < repo->count; ++i) {
        uint16_t sku_length = (uint16_t)strlen(repo->products[i].sku);
        uint16_t name_length = (uint16_t)strlen(repo->products[i].name);
        int64_t price = repo->products[i].price_cents;
        int32_t stock = (int32_t)repo->products[i].stock;
        rc = write_exact(file, &sku_length, sizeof(sku_length));
        if (rc == US_OK) {
            rc = write_exact(file, &name_length, sizeof(name_length));
        }
        if (rc == US_OK) {
            rc = write_exact(file, &price, sizeof(price));
        }
        if (rc == US_OK) {
            rc = write_exact(file, &stock, sizeof(stock));
        }
        if (rc == US_OK) {
            rc = write_exact(file, repo->products[i].sku, sku_length);
        }
        if (rc == US_OK) {
            rc = write_exact(file, repo->products[i].name, name_length);
        }
    }
    if (fclose(file) != 0 && rc == US_OK) {
        rc = US_ERR_IO;
    }
    return rc;
}

int us_repository_load(us_repository_t *repo, const char *path) {
    FILE *file;
    uint32_t magic;
    uint32_t version;
    uint32_t count;
    us_repository_t temp;
    size_t i;
    int rc;

    if (!repo || !path) {
        return US_ERR_ARGUMENT;
    }
    file = fopen(path, "rb");
    if (!file) {
        return US_ERR_IO;
    }

    rc = read_exact(file, &magic, sizeof(magic));
    if (rc == US_OK && magic != US_STORAGE_MAGIC) {
        rc = US_ERR_FORMAT;
    }
    if (rc == US_OK) {
        rc = read_exact(file, &version, sizeof(version));
    }
    if (rc == US_OK && version != US_STORAGE_VERSION) {
        rc = US_ERR_FORMAT;
    }
    if (rc == US_OK) {
        rc = read_exact(file, &count, sizeof(count));
    }
    if (rc == US_OK && count > US_PRODUCTS_MAX) {
        rc = US_ERR_FORMAT;
    }

    us_repository_init(&temp);
    for (i = 0; rc == US_OK && i < count; ++i) {
        uint16_t sku_length;
        uint16_t name_length;
        int64_t price;
        int32_t stock;
        char sku[US_SKU_MAX];
        char name[US_NAME_MAX];

        rc = read_exact(file, &sku_length, sizeof(sku_length));
        if (rc == US_OK) {
            rc = read_exact(file, &name_length, sizeof(name_length));
        }
        if (rc == US_OK) {
            rc = read_exact(file, &price, sizeof(price));
        }
        if (rc == US_OK) {
            rc = read_exact(file, &stock, sizeof(stock));
        }
        if (rc == US_OK && (sku_length >= US_SKU_MAX || name_length >= US_NAME_MAX)) {
            rc = US_ERR_FORMAT;
        }
        if (rc == US_OK) {
            rc = read_exact(file, sku, sku_length);
        }
        if (rc == US_OK) {
            rc = read_exact(file, name, name_length);
        }
        if (rc == US_OK) {
            sku[sku_length] = '\0';
            name[name_length] = '\0';
            rc = us_product_init(&temp.products[i], sku, name, price, stock);
            if (rc == US_ERR_ARGUMENT || rc == US_ERR_RANGE) {
                rc = US_ERR_FORMAT;
            }
            if (rc == US_OK) {
                temp.count++;
            }
        }
    }
    if (rc == US_OK && fgetc(file) != EOF) {
        rc = US_ERR_FORMAT;
    }
    fclose(file);
    if (rc == US_OK) {
        *repo = temp;
    }
    return rc;
}
