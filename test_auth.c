#include "minitest.h"
#include "test_util.h"

#include <string.h>
#include <time.h>

#include "unishop/auth.h"

static int register_user(us_auth_t *auth, const char *username, const char *password) {
    return us_auth_register(auth, username, password, "user@example.com");
}

static void test_auth_register_login_and_normalization(void) {
    us_auth_t auth;
    us_auth_t auth2;

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth, "Alice", "Passw0rd"));
    MT_ASSERT_INT_EQ(1, auth.count);
    MT_ASSERT_STR_EQ("alice", auth.users[0].username);
    MT_ASSERT_INT_EQ(0, auth.users[0].failed_attempts);

    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "ALICE", "Passw0rd", 100));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "alice", "WrongPass1", 101));

    us_auth_init(&auth2);
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth2, "Bob", "Passw0rd"));
    MT_ASSERT_INT_EQ(US_ERR_STATE, register_user(&auth2, "bob", "Passw0rd"));
    MT_ASSERT_INT_EQ(US_ERR_STATE, register_user(&auth2, "BOB", "Passw0rd"));
}

static void test_auth_password_policy_table(void) {
    static const struct {
        const char *password;
        int expected;
    } cases[] = {
        {"Abcd1234", US_OK},
        {"A1bcdefg", US_OK},
        {"Abc123", US_ERR_ARGUMENT},
        {"Abcd123", US_ERR_ARGUMENT},
        {"abcdefgh", US_ERR_ARGUMENT},
        {"12345678", US_ERR_ARGUMENT},
        {"", US_ERR_ARGUMENT}
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        us_auth_t auth;
        us_auth_init(&auth);
        MT_ASSERT_INT_EQ(cases[i].expected,
                         register_user(&auth, "user", cases[i].password));
    }
}

static void test_auth_lockout_after_five_failures(void) {
    us_auth_t auth;
    time_t now = 1000;
    int i;

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth, "alice", "Passw0rd"));
    for (i = 0; i < 5; ++i) {
        MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "alice", "WrongPass1", now));
    }
    MT_ASSERT_INT_EQ(5, auth.users[0].failed_attempts);
    MT_ASSERT_INT64_EQ(now + 600, auth.users[0].locked_until);

    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "alice", "Passw0rd", now + 599));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "alice", "Passw0rd", now + 600));
    MT_ASSERT_INT_EQ(0, auth.users[0].failed_attempts);
    MT_ASSERT_INT64_EQ(0, auth.users[0].locked_until);
}

static void test_auth_success_resets_failure_counter(void) {
    us_auth_t auth;
    int i;

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth, "alice", "Passw0rd"));
    for (i = 0; i < 4; ++i) {
        MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "alice", "WrongPass1", 100 + i));
    }
    MT_ASSERT_INT_EQ(4, auth.users[0].failed_attempts);
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "alice", "Passw0rd", 200));
    MT_ASSERT_INT_EQ(0, auth.users[0].failed_attempts);

    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "alice", "WrongPass1", 201));
    MT_ASSERT_INT_EQ(1, auth.users[0].failed_attempts);
}

static void test_auth_reset_token_lifecycle(void) {
    us_auth_t auth;
    char first_token[64];
    char second_token[64];
    char small_token[4];

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth, "alice", "Passw0rd"));

    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "alice", 100, first_token, sizeof(first_token)));
    MT_ASSERT_INT_EQ(30, strlen(first_token));
    MT_ASSERT_INT64_EQ(1000, auth.users[0].reset_expires);

    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "alice", 100, second_token, sizeof(second_token)));
    MT_ASSERT_INT_EQ(30, strlen(second_token));
    MT_ASSERT_TRUE(strcmp(first_token, second_token) != 0);

    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(&auth, "alice", 100,
                                                          small_token, sizeof(small_token)));
    MT_ASSERT_INT_EQ(US_OK, us_auth_reset_password(&auth, "alice", second_token, "NewPass1", 999));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "alice", "Passw0rd", 1000));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "alice", "NewPass1", 1001));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "alice", second_token, "Other123", 1002));
}

static void test_auth_reset_token_expires(void) {
    us_auth_t auth;
    char token[64];

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth, "alice", "Passw0rd"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "alice", 100, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "alice", token, "NewPass1", 1000));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "alice", "invalid", "NewPass1", 999));
}

static void test_auth_reset_rejects_weak_password(void) {
    us_auth_t auth;
    char token[64];

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth, "alice", "Passw0rd"));
    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "alice", 100, token, sizeof(token)));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, "alice", token, "weak", 101));
    MT_ASSERT_INT_EQ(US_OK, us_auth_reset_password(&auth, "alice", token, "Strong123", 102));
}

static void test_auth_passwords_are_salted_and_hashed(void) {
    us_auth_t auth;

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth, "alice", "Passw0rd"));
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth, "bob", "Passw0rd"));
    MT_ASSERT_INT_EQ(64, strlen(auth.users[0].password_hash));
    MT_ASSERT_INT_EQ(64, strlen(auth.users[1].password_hash));
    MT_ASSERT_INT_EQ(32, strlen(auth.users[0].salt));
    MT_ASSERT_INT_EQ(32, strlen(auth.users[1].salt));
    MT_ASSERT_TRUE(strcmp(auth.users[0].password_hash, "Passw0rd") != 0);
    MT_ASSERT_TRUE(strcmp(auth.users[0].password_hash, auth.users[1].password_hash) != 0);
    MT_ASSERT_TRUE(strcmp(auth.users[0].salt, auth.users[1].salt) != 0);
}

static void test_auth_does_not_log_secrets(void) {
    us_auth_t auth;
    test_capture_t capture;
    char error[2048];
    char token[64];

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth, "alice", "Passw0rd"));

    test_capture_stderr_begin(&capture);
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "alice", "SecretWrong1", 100));
    MT_ASSERT_INT_EQ(US_OK, us_auth_issue_reset(&auth, "alice", 100, token, sizeof(token)));
    test_capture_stderr_end(&capture, error, sizeof(error));

    MT_ASSERT_NULL(strstr(error, "SecretWrong1"));
    MT_ASSERT_NULL(strstr(error, "Passw0rd"));
    MT_ASSERT_NULL(strstr(error, token));
}

static void test_auth_capacity_table(void) {
    us_auth_t auth;
    char username[16];
    size_t i;

    us_auth_init(&auth);
    for (i = 0; i < US_USERS_MAX; ++i) {
        snprintf(username, sizeof(username), "user%02zu", i);
        MT_ASSERT_INT_EQ(US_OK, register_user(&auth, username, "Passw0rd"));
    }
    MT_ASSERT_INT_EQ(US_USERS_MAX, auth.count);
    MT_ASSERT_INT_EQ(US_ERR_RANGE, register_user(&auth, "overflow", "Passw0rd"));
    MT_ASSERT_INT_EQ(US_USERS_MAX, auth.count);
}

static void test_auth_length_limits(void) {
    us_auth_t auth;
    char username[34];
    char email[98];

    us_auth_init(&auth);
    memset(username, 'u', 31);
    username[31] = '\0';
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, username, "Passw0rd", "a@b.c"));

    memset(username, 'u', 32);
    username[32] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, username, "Passw0rd", "a@b.c"));

    memset(email, 'a', 95);
    email[95] = '\0';
    MT_ASSERT_INT_EQ(US_OK, us_auth_register(&auth, "second", "Passw0rd", email));

    memset(email, 'a', 96);
    email[96] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "third", "Passw0rd", email));
}

static void test_auth_invalid_arguments(void) {
    us_auth_t auth;
    char long_username[US_USER_MAX + 2];

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(NULL, "a", "Passw0rd", "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, NULL, "Passw0rd", "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "a", NULL, "e"));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_register(&auth, "a", "Passw0rd", NULL));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(NULL, "a", "Passw0rd", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(&auth, NULL, "Passw0rd", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(&auth, "a", NULL, 0));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "missing", "Passw0rd", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(NULL, "a", 0, NULL, 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(NULL, "a", "t", "Passw0rd", 0));

    memset(long_username, 'u', sizeof(long_username));
    long_username[sizeof(long_username) - 1] = '\0';
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_login(&auth, long_username, "Passw0rd", 0));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_issue_reset(&auth, long_username, 0,
                                                          long_username, sizeof(long_username)));
    MT_ASSERT_INT_EQ(US_ERR_ARGUMENT, us_auth_reset_password(&auth, long_username, "t",
                                                             "Passw0rd", 0));
    MT_ASSERT_INT_EQ(US_ERR_NOT_FOUND, us_auth_issue_reset(&auth, "missing", 0,
                                                           long_username, sizeof(long_username)));
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_reset_password(&auth, "missing", "t",
                                                         "Passw0rd", 0));
}

static void test_auth_long_password_and_salt_forms(void) {
    us_auth_t auth;
    char password[121];
    size_t i;

    memset(password, 'a', sizeof(password) - 1);
    password[sizeof(password) - 2] = '1';
    password[sizeof(password) - 1] = '\0';

    us_auth_init(&auth);
    MT_ASSERT_INT_EQ(US_OK, register_user(&auth, "alice", password));
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "alice", password, 100));

    for (i = 0; i < strlen(auth.users[0].salt); ++i) {
        if (auth.users[0].salt[i] >= 'a' && auth.users[0].salt[i] <= 'f') {
            auth.users[0].salt[i] = (char)(auth.users[0].salt[i] - 'a' + 'A');
        }
    }
    MT_ASSERT_INT_EQ(US_OK, us_auth_login(&auth, "alice", password, 101));

    auth.users[0].salt[0] = 'z';
    MT_ASSERT_INT_EQ(US_ERR_AUTH, us_auth_login(&auth, "alice", password, 102));
}

void run_auth_tests(void) {
    MT_RUN(test_auth_register_login_and_normalization);
    MT_RUN(test_auth_password_policy_table);
    MT_RUN(test_auth_lockout_after_five_failures);
    MT_RUN(test_auth_success_resets_failure_counter);
    MT_RUN(test_auth_reset_token_lifecycle);
    MT_RUN(test_auth_reset_token_expires);
    MT_RUN(test_auth_reset_rejects_weak_password);
    MT_RUN(test_auth_passwords_are_salted_and_hashed);
    MT_RUN(test_auth_does_not_log_secrets);
    MT_RUN(test_auth_capacity_table);
    MT_RUN(test_auth_length_limits);
    MT_RUN(test_auth_invalid_arguments);
    MT_RUN(test_auth_long_password_and_salt_forms);
}