#include "test_framework.h"

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    const char *name;
    const char *suite;
    ai_test_fn fn;
} ai_entry_t;

static ai_entry_t g_tests[AI_MAX_TESTS];
static size_t g_test_count;

static jmp_buf g_abort_env;
static int g_abort_armed;
static char g_failure_message[512];
static char g_report_message[512];

void ai_register_test(const char *name, const char *suite, ai_test_fn fn) {
    if (g_test_count >= AI_MAX_TESTS) {
        fprintf(stderr, "test registry overflow while adding %s\n", name);
        exit(2);
    }
    g_tests[g_test_count].name = name;
    g_tests[g_test_count].suite = suite;
    g_tests[g_test_count].fn = fn;
    g_test_count++;
}

void ai_fail_at(const char *file, int line, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(g_failure_message, sizeof(g_failure_message), fmt, args);
    va_end(args);
    if (g_abort_armed) {
        longjmp(g_abort_env, 1);
    }
    fprintf(stderr, "%s:%d: %s\n", file, line, g_failure_message);
    abort();
}

void ai_check_str(const char *actual, const char *expected, const char *file, int line) {
    const char *left = actual ? actual : "(null)";
    const char *right = expected ? expected : "(null)";
    if (!actual || !expected || strcmp(actual, expected) != 0) {
        ai_fail_at(file, line, "expected string \"%s\", got \"%s\"", right, left);
    }
}

static void print_usage(const char *program) {
    printf("Usage: %s [options]\n", program);
    printf("  --list               list registered tests and exit\n");
    printf("  --test <name>        run one test (repeatable)\n");
    printf("  --suite <name>       run a suite: unit, table, integration, order\n");
    printf("  --filter <substr>    run tests whose name contains <substr>\n");
    printf("  --no-fork            run tests in this process (debugging only)\n");
    printf("  --help               show this help\n");
    printf("\nWithout options every registered test is executed.\n");
    printf("Every test runs in its own child process, so a crash is reported\n");
    printf("as a failed test and the remaining tests keep running.\n");
}

static int matches_request(const ai_entry_t *entry, const char *suite,
                           const char *filter, char tests[][64], int test_count) {
    int i;
    if (suite && strcmp(entry->suite, suite) != 0) {
        return 0;
    }
    if (filter && strstr(entry->name, filter) == NULL) {
        return 0;
    }
    if (test_count > 0) {
        for (i = 0; i < test_count; ++i) {
            if (strcmp(entry->name, tests[i]) == 0) {
                return 1;
            }
        }
        return 0;
    }
    return 1;
}

static void print_environment_hint(void) {
    printf("---------------------------------------------------------------\n");
    printf("Build project : cmake -S AI_auto -B AI_auto/build && cmake --build AI_auto/build\n");
    printf("Run all tests : ./AI_auto/build/unishop_tests_ai\n");
    printf("Run one test  : ./AI_auto/build/unishop_tests_ai --test <test_name>\n");
    printf("Run a suite   : ./AI_auto/build/unishop_tests_ai --suite unit|table|integration|order\n");
    printf("List tests    : ./AI_auto/build/unishop_tests_ai --list\n");
    printf("API map       : cat AI_auto/api_map.md && ./AI_auto/tools/api_map.sh\n");
    printf("---------------------------------------------------------------\n");
}

/*
 * Executes one test in a child process. Returns 0 on success, 1 on assertion
 * failure, 2 when the test crashed or the harness failed. The child reports
 * the failure message through a pipe, which keeps the parent output ordered.
 */
static int execute_test(const ai_entry_t *entry, int use_fork) {
    int pipe_fds[2];
    pid_t pid;
    int status;
    ssize_t bytes;
    char message[512];

    if (!use_fork) {
        g_abort_armed = 1;
        if (setjmp(g_abort_env) == 0) {
            entry->fn();
            g_abort_armed = 0;
            return 0;
        }
        g_abort_armed = 0;
        snprintf(g_report_message, sizeof(g_report_message), "%s", g_failure_message);
        return 1;
    }

    if (pipe(pipe_fds) != 0) {
        perror("pipe");
        return 2;
    }
    fflush(stdout);
    fflush(stderr);
    pid = fork();
    if (pid < 0) {
        perror("fork");
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        return 2;
    }
    if (pid == 0) {
        close(pipe_fds[0]);
        g_abort_armed = 1;
        if (setjmp(g_abort_env) == 0) {
            entry->fn();
            close(pipe_fds[1]);
            _exit(0);
        }
        bytes = write(pipe_fds[1], g_failure_message,
                      strnlen(g_failure_message, sizeof(g_failure_message)));
        (void)bytes;
        close(pipe_fds[1]);
        _exit(1);
    }

    close(pipe_fds[1]);
    message[0] = '\0';
    bytes = read(pipe_fds[0], message, sizeof(message) - 1);
    if (bytes > 0) {
        message[bytes] = '\0';
    }
    close(pipe_fds[0]);
    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return 2;
    }
    g_report_message[0] = '\0';
    if (WIFSIGNALED(status)) {
        snprintf(g_report_message, sizeof(g_report_message),
                 "test crashed with signal %d (%s)", WTERMSIG(status),
                 strsignal(WTERMSIG(status)));
        return 2;
    }
    if (WEXITSTATUS(status) != 0) {
        snprintf(g_report_message, sizeof(g_report_message), "%s", message);
        return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    const char *suite = NULL;
    const char *filter = NULL;
    char selected[16][64];
    int selected_count = 0;
    int list_only = 0;
    int use_fork = 1;
    int i;
    int ran = 0;
    int failed = 0;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--list") == 0) {
            list_only = 1;
        } else if (strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--no-fork") == 0) {
            use_fork = 0;
        } else if (strcmp(argv[i], "--suite") == 0 && i + 1 < argc) {
            suite = argv[++i];
        } else if (strcmp(argv[i], "--filter") == 0 && i + 1 < argc) {
            filter = argv[++i];
        } else if (strcmp(argv[i], "--test") == 0 && i + 1 < argc) {
            if (selected_count >= 16) {
                fprintf(stderr, "too many --test arguments\n");
                return 2;
            }
            snprintf(selected[selected_count], sizeof(selected[0]), "%s", argv[++i]);
            selected_count++;
        } else {
            fprintf(stderr, "unknown argument: %s\n", argv[i]);
            print_usage(argv[0]);
            return 2;
        }
    }

    if (list_only) {
        for (i = 0; i < (int)g_test_count; ++i) {
            printf("%-12s %s\n", g_tests[i].suite, g_tests[i].name);
        }
        printf("\ntotal: %d tests\n", (int)g_test_count);
        return 0;
    }

    printf("UniShop AI_auto test runner (%d registered tests)\n", (int)g_test_count);
    print_environment_hint();

    for (i = 0; i < (int)g_test_count; ++i) {
        int result;
        if (!matches_request(&g_tests[i], suite, filter, selected, selected_count)) {
            continue;
        }
        ran++;
        result = execute_test(&g_tests[i], use_fork);
        if (result == 0) {
            printf("[ PASS ] %-12s %s\n", g_tests[i].suite, g_tests[i].name);
        } else {
            failed++;
            printf("[ FAIL ] %-12s %s\n", g_tests[i].suite, g_tests[i].name);
            if (g_report_message[0] != '\0') {
                printf("         %s\n", g_report_message);
            }
        }
    }

    printf("---------------------------------------------------------------\n");
    printf("ran: %d  passed: %d  failed: %d\n", ran, ran - failed, failed);
    if (failed > 0) {
        printf("rerun a single failure with: %s --test <test_name>\n", argv[0]);
    }
    printf("---------------------------------------------------------------\n");
    return failed > 0 ? 1 : 0;
}