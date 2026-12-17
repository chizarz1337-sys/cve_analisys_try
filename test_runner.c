#include "minitest.h"

int mt_failures = 0;
int mt_tests = 0;

void RUN_FN(void);

int main(void) {
    RUN_FN();
    return MT_RESULT();
}