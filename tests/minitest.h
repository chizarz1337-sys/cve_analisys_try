#ifndef MINITEST_H
#define MINITEST_H

/* POSIX API (fork/waitpid/mkdtemp) нужен для изоляции тестов. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/*
 * В coverage-сборке дочерний тестовый процесс завершается через _exit(),
 * который обходит atexit-обработчики gcov. Поэтому счётчики сбрасываем явно.
 * В обычных сборках макрос раскрывается в no-op, символ libgcov не нужен.
 */
#if defined(UNISHOP_COVERAGE)
void __gcov_dump(void);
#define MT_GCOV_DUMP() __gcov_dump()
#else
#define MT_GCOV_DUMP() ((void)0)
#endif

static int mt_failures = 0;
static int mt_tests = 0;
static const char *mt_filter = NULL;

#define MT_ASSERT_TRUE(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: assertion failed: %s\n", __FILE__, __LINE__, #expr); \
        mt_failures++; \
        return; \
    } \
} while (0)

#define MT_ASSERT_INT_EQ(expected, actual) \
    MT_ASSERT_TRUE((long long)(expected) == (long long)(actual))

#define MT_ASSERT_STR_EQ(expected, actual) do { \
    const char *mt_actual_str_ = (actual); \
    MT_ASSERT_TRUE(mt_actual_str_ != NULL && strcmp((expected), mt_actual_str_) == 0); \
} while (0)

#define MT_ASSERT_MEM_EQ(expected, actual, size) \
    MT_ASSERT_TRUE(memcmp((expected), (actual), (size)) == 0)

/*
 * Каждый тест выполняется в дочернем процессе. Это важно для курсовой:
 * исходная реализация содержит ошибки работы с памятью, и падение одного
 * теста (в том числе аварийное завершение под ASan) не должно скрывать
 * результаты остальных тестов.
 */
#define MT_RUN(test_fn) do { \
    if (!mt_filter || strcmp(mt_filter, #test_fn) == 0) { \
        pid_t mt_pid_; \
        int mt_status_ = 0; \
        mt_tests++; \
        fflush(NULL); \
        mt_pid_ = fork(); \
        if (mt_pid_ < 0) { \
            perror("fork"); \
            mt_failures++; \
        } else if (mt_pid_ == 0) { \
            int mt_before_ = mt_failures; \
            test_fn(); \
            fflush(NULL); \
            MT_GCOV_DUMP(); \
            _exit(mt_failures == mt_before_ ? EXIT_SUCCESS : EXIT_FAILURE); \
        } else if (waitpid(mt_pid_, &mt_status_, 0) < 0) { \
            perror("waitpid"); \
            mt_failures++; \
        } else if (WIFSIGNALED(mt_status_)) { \
            printf("[FAIL] %s (signal %d)\n", #test_fn, WTERMSIG(mt_status_)); \
            mt_failures++; \
        } else if (WEXITSTATUS(mt_status_) != 0) { \
            printf("[FAIL] %s\n", #test_fn); \
            mt_failures++; \
        } else { \
            printf("[PASS] %s\n", #test_fn); \
        } \
    } \
} while (0)

#define MT_RESULT() (printf("%d tests, %d failures\n", mt_tests, mt_failures), \
                     mt_failures == 0 ? 0 : 1)

#endif