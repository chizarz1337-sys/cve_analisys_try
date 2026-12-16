#ifndef AI_TEST_FRAMEWORK_H
#define AI_TEST_FRAMEWORK_H

/*
 * Minimal test framework for the AI_auto UniShop test suite.
 *
 * Every test registers itself through AI_TEST(). The runner supports
 * selecting tests from the command line, so no source modifications are
 * required to execute a single test.
 */

#include <stddef.h>
#include <stdint.h>

#define AI_MAX_TESTS 256

typedef void (*ai_test_fn)(void);

/* Registration is performed by AI_TEST() through a constructor function. */
void ai_register_test(const char *name, const char *suite, ai_test_fn fn);

/* Reports a failure and aborts the current test. */
void ai_fail_at(const char *file, int line, const char *fmt, ...);

/* String comparison helper used by AI_EQ_STR(). */
void ai_check_str(const char *actual, const char *expected, const char *file, int line);

#define AI_TEST(suite_name, test_name)                                         \
    static void test_name(void);                                               \
    static void test_name##_registration(void) __attribute__((constructor));   \
    static void test_name##_registration(void) {                               \
        ai_register_test(#test_name, (suite_name), test_name);                 \
    }                                                                          \
    static void test_name(void)

#define AI_ASSERT(cond)                                                        \
    do {                                                                       \
        if (!(cond)) {                                                         \
            ai_fail_at(__FILE__, __LINE__, "assertion failed: %s", #cond);     \
        }                                                                      \
    } while (0)

#define AI_ASSERT_MSG(cond, ...)                                               \
    do {                                                                       \
        if (!(cond)) {                                                         \
            ai_fail_at(__FILE__, __LINE__, __VA_ARGS__);                       \
        }                                                                      \
    } while (0)

#define AI_EQ_LL(actual, expected)                                             \
    do {                                                                       \
        long long ai_actual_ = (long long)(actual);                            \
        long long ai_expected_ = (long long)(expected);                        \
        if (ai_actual_ != ai_expected_) {                                      \
            ai_fail_at(__FILE__, __LINE__, "%s: expected %lld, got %lld",      \
                       #actual, ai_expected_, ai_actual_);                     \
        }                                                                      \
    } while (0)

#define AI_EQ_INT(actual, expected) AI_EQ_LL((actual), (expected))
#define AI_EQ_U64(actual, expected) AI_EQ_LL((actual), (expected))

#define AI_NEQ_LL(actual, unexpected)                                          \
    do {                                                                       \
        long long ai_actual_ = (long long)(actual);                            \
        long long ai_unexpected_ = (long long)(unexpected);                    \
        if (ai_actual_ == ai_unexpected_) {                                    \
            ai_fail_at(__FILE__, __LINE__, "%s: unexpected %lld", #actual,     \
                       ai_unexpected_);                                        \
        }                                                                      \
    } while (0)

#define AI_EQ_STR(actual, expected)                                            \
    ai_check_str((actual), (expected), __FILE__, __LINE__)

#endif /* AI_TEST_FRAMEWORK_H */