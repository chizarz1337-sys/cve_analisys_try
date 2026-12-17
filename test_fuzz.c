#include "minitest.h"
#include "test_util.h"

#include <stdint.h>
#include <string.h>

#include "unishop/files.h"
#include "unishop/product.h"

static void check_product_invariants(const us_product_t *product) {
    size_t sku_length;
    size_t name_length;
    size_t i;

    MT_ASSERT_NOT_NULL(memchr(product->sku, '\0', US_SKU_MAX));
    MT_ASSERT_NOT_NULL(memchr(product->name, '\0', US_NAME_MAX));
    sku_length = strlen(product->sku);
    name_length = strlen(product->name);
    MT_ASSERT_TRUE(sku_length > 0);
    MT_ASSERT_TRUE(sku_length < US_SKU_MAX);
    MT_ASSERT_TRUE(name_length < US_NAME_MAX);
    MT_ASSERT_TRUE(product->price_cents >= 0);
    MT_ASSERT_TRUE(product->stock >= 0);

    MT_ASSERT_TRUE(product->sku[0] != ' ' && product->sku[0] != '\t');
    MT_ASSERT_TRUE(product->sku[sku_length - 1] != ' ' &&
                   product->sku[sku_length - 1] != '\t');
    for (i = 0; i < sku_length; ++i) {
        MT_ASSERT_TRUE(!(product->sku[i] >= 'a' && product->sku[i] <= 'z'));
    }
}

static void check_roundtrip(const us_product_t *product) {
    us_product_t again;

    memset(&again, 0, sizeof(again));
    MT_ASSERT_INT_EQ(US_OK, us_product_init(&again, product->sku, product->name,
                                            product->price_cents, product->stock));
    MT_ASSERT_STR_EQ(product->sku, again.sku);
    MT_ASSERT_STR_EQ(product->name, again.name);
    MT_ASSERT_INT64_EQ(product->price_cents, again.price_cents);
    MT_ASSERT_INT_EQ(product->stock, again.stock);
}

static void check_case(const uint8_t *data, size_t size, int expected) {
    us_product_t product;
    us_product_t untouched;
    int status;

    memset(&product, 0xA5, sizeof(product));
    memset(&untouched, 0xA5, sizeof(untouched));

    status = us_parse_product_line(data, size, &product);
    MT_ASSERT_INT_EQ(expected, status);

    if (status == US_OK) {
        check_product_invariants(&product);
        check_roundtrip(&product);
    } else {
        MT_ASSERT_MEM_EQ(&untouched, &product, sizeof(product));
        if (size == 0 || size >= US_PARSE_LINE_MAX || memchr(data, 0, size) != NULL) {
            MT_ASSERT_INT_EQ(US_ERR_FORMAT, status);
        }
    }
}

static void test_fuzz_corpus_invariants(void) {
    static const uint8_t with_nul[] = {'A', 0, 'B', ',', 'N', ',', '1', ',', '2'};
    static const uint8_t high_bytes[] = {'S', 'K', 0xFF, 'U', ',', 'N', 'a', 'm',
                                         0xFE, ',', '1', ',', '2'};
    static const uint8_t utf8_name[] = {'S', 'K', 'U', ',', 0xD0, 0x98, 0xD0, 0xBC,
                                        0xD1, 0x8F, ',', '1', ',', '2'};
    static const uint8_t tabs[] = {'\t', 'S', 'K', 'U', '\t', ',', 'N', ',', '1', ',', '2'};
#define TEXT_CASE(label, text, expected) \
    { label, (const uint8_t *)(text), sizeof(text) - 1U, (expected) }
    static const struct {
        const char *label;
        const uint8_t *data;
        size_t size;
        int expected;
    } cases[] = {
        TEXT_CASE("valid-basic", "SKU,Name,1000,5", US_OK),
        TEXT_CASE("valid-zero", "A,B,0,0", US_OK),
        TEXT_CASE("valid-trimmed", "  a-1  ,Name,10,2", US_OK),
        TEXT_CASE("valid-plus", "SKU,Name,+5,2", US_OK),
        TEXT_CASE("valid-crlf", "SKU,Name,1,2\r\n", US_OK),
        TEXT_CASE("valid-max-price", "SKU,Name,9223372036854775807,1", US_OK),
        TEXT_CASE("valid-max-stock", "SKU,Name,1,2147483647", US_OK),
        {"valid-high-bytes", high_bytes, sizeof(high_bytes), US_OK},
        {"valid-utf8-name", utf8_name, sizeof(utf8_name), US_OK},
        {"valid-tabs", tabs, sizeof(tabs), US_OK},
        TEXT_CASE("empty", "", US_ERR_FORMAT),
        {"embedded-nul", with_nul, sizeof(with_nul), US_ERR_FORMAT},
        TEXT_CASE("no-commas", "SKU", US_ERR_FORMAT),
        TEXT_CASE("missing-field", "SKU,Name,1", US_ERR_FORMAT),
        TEXT_CASE("extra-field", "SKU,Name,1,2,3", US_ERR_FORMAT),
        TEXT_CASE("empty-sku", ",Name,1,2", US_ERR_FORMAT),
        TEXT_CASE("empty-name", "SKU,,1,2", US_ERR_FORMAT),
        TEXT_CASE("negative-price", "SKU,Name,-1,2", US_ERR_FORMAT),
        TEXT_CASE("negative-stock", "SKU,Name,1,-2", US_ERR_FORMAT),
        TEXT_CASE("price-overflow", "SKU,Name,9223372036854775808,2", US_ERR_FORMAT),
        TEXT_CASE("stock-overflow", "SKU,Name,1,2147483648", US_ERR_FORMAT),
        TEXT_CASE("price-garbage", "SKU,Name,1x,2", US_ERR_FORMAT),
        TEXT_CASE("sku-16", "ABCDEFGHIJKLMNOP,Name,1,1", US_ERR_FORMAT),
        TEXT_CASE("only-commas", ",,,", US_ERR_FORMAT)
    };
#undef TEXT_CASE
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        check_case(cases[i].data, cases[i].size, cases[i].expected);
    }
}

static void test_fuzz_line_boundary(void) {
    char line[US_PARSE_LINE_MAX + 1];
    char name[US_NAME_MAX];
    size_t name_length;
    int written;

    memset(name, 'n', sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';

    /* 95 bytes are accepted, 96 bytes are rejected before parsing. */
    name_length = 60;
    written = snprintf(line, sizeof(line), "SKU,%.*s,9223372036854775807,2147483647",
                       (int)name_length, name);
    MT_ASSERT_INT_EQ(95, written);
    check_case((const uint8_t *)line, (size_t)written, US_OK);

    name_length = 61;
    written = snprintf(line, sizeof(line), "SKU,%.*s,9223372036854775807,2147483647",
                       (int)name_length, name);
    MT_ASSERT_INT_EQ(96, written);
    check_case((const uint8_t *)line, (size_t)written, US_ERR_FORMAT);
}

void run_fuzz_tests(void) {
    MT_RUN(test_fuzz_corpus_invariants);
    MT_RUN(test_fuzz_line_boundary);
}