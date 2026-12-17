#include "minitest.h"

int mt_failures = 0;
int mt_tests = 0;

void run_product_cart_tests(void);
void run_pricing_tests(void);
void run_auth_tests(void);
void run_order_tests(void);
void run_storage_files_tests(void);
void run_fuzz_tests(void);
void run_mutation_regression_tests(void);
void run_mull_regression_tests(void);
void run_integration_tests(void);

int main(void) {
    run_product_cart_tests();
    run_pricing_tests();
    run_auth_tests();
    run_order_tests();
    run_storage_files_tests();
    run_fuzz_tests();
    run_mutation_regression_tests();
    run_mull_regression_tests();
    run_integration_tests();
    return MT_RESULT();
}