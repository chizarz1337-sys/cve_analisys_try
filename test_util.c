#include "test_util.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

char *test_temp_dir(void) {
    char template[] = "/tmp/unishop_test_XXXXXX";
    char *directory = mkdtemp(template);

    if (!directory) {
        return NULL;
    }
    return strdup(directory);
}

void test_remove_dir(const char *directory) {
    DIR *dir;
    struct dirent *entry;

    if (!directory) {
        return;
    }
    dir = opendir(directory);
    if (dir) {
        while ((entry = readdir(dir)) != NULL) {
            char path[1024];

            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
                continue;
            }
            snprintf(path, sizeof(path), "%s/%s", directory, entry->d_name);
            (void)remove(path);
        }
        closedir(dir);
    }
    (void)rmdir(directory);
}

int test_write_file(const char *path, const void *data, size_t size) {
    FILE *file = fopen(path, "wb");
    size_t written;

    if (!file) {
        return -1;
    }
    written = fwrite(data, 1, size, file);
    if (fclose(file) != 0) {
        return -1;
    }
    return written == size ? 0 : -1;
}

int test_read_file(const char *path, void *buffer, size_t capacity, size_t *size) {
    FILE *file = fopen(path, "rb");
    size_t read_count;

    if (!file) {
        return -1;
    }
    read_count = fread(buffer, 1, capacity, file);
    if (ferror(file)) {
        fclose(file);
        return -1;
    }
    if (fclose(file) != 0) {
        return -1;
    }
    if (size) {
        *size = read_count;
    }
    return 0;
}

void test_capture_stderr_begin(test_capture_t *capture) {
    fflush(stderr);
    capture->saved_fd = dup(STDERR_FILENO);
    capture->temporary = tmpfile();
    if (capture->saved_fd < 0 || !capture->temporary) {
        return;
    }
    (void)dup2(fileno(capture->temporary), STDERR_FILENO);
}

void test_capture_stderr_end(test_capture_t *capture, char *buffer, size_t capacity) {
    size_t read_count = 0;

    fflush(stderr);
    if (capture->saved_fd >= 0) {
        (void)dup2(capture->saved_fd, STDERR_FILENO);
        close(capture->saved_fd);
    }
    if (capture->temporary) {
        rewind(capture->temporary);
        if (capacity > 0) {
            read_count = fread(buffer, 1, capacity - 1, capture->temporary);
            buffer[read_count] = '\0';
        }
        fclose(capture->temporary);
    } else if (capacity > 0) {
        buffer[0] = '\0';
    }
}

void test_make_product(us_product_t *product, const char *sku, const char *name,
                       int64_t price_cents, int stock) {
    (void)us_product_init(product, sku, name, price_cents, stock);
}