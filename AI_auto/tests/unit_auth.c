#include "test_framework.h"
#include "support.h"

#include <stdio.h>
#include <unistd.h>

AI_TEST("unit", test_auth_register_and_login) {
    us_auth_t auth;

    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(&auth, "alice", "secret123", "alice@example.com"), US_OK);
    AI_EQ_INT(auth.count, 1);
    AI_EQ_INT(us_auth_login(&auth, "alice", "secret123", 1000), US_OK);
    AI_EQ_INT(us_auth_login(&auth, "alice", "wrong-password", 1000), US_ERR_AUTH);
    AI_EQ_INT(us_auth_login(&auth, "unknown", "secret123", 1000), US_ERR_AUTH);
}

AI_TEST("unit", test_auth_register_password_boundary) {
    us_auth_t auth;

    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(&auth, "bob", "1234567", "bob@example.com"), US_ERR_ARGUMENT);
    AI_EQ_INT(auth.count, 0);
    AI_EQ_INT(us_auth_register(&auth, "bob", "12345678", "bob@example.com"), US_OK);
    AI_EQ_INT(us_auth_login(&auth, "bob", "12345678", 1000), US_OK);
}

AI_TEST("unit", test_auth_register_rejects_long_username) {
    ai_guarded_auth_t guarded;
    char long_username[48];

    memset(&guarded, 0, sizeof(guarded));
    memset(long_username, 'u', sizeof(long_username) - 1);
    long_username[sizeof(long_username) - 1] = '\0';

    us_auth_init(&guarded.value);
    AI_EQ_INT(us_auth_register(&guarded.value, long_username, "secret123",
                               "long@example.com"), US_ERR_RANGE);
    AI_EQ_INT(guarded.value.count, 0);
    AI_ASSERT_MSG(ai_guard_is_clean(guarded.guard, sizeof(guarded.guard)),
                  "oversized username was copied past the user struct");
}

AI_TEST("unit", test_auth_login_locks_after_failures) {
    us_auth_t auth;
    int i;

    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(&auth, "carol", "secret123", "carol@example.com"), US_OK);
    for (i = 0; i < 6; ++i) {
        AI_EQ_INT(us_auth_login(&auth, "carol", "nope", 1000), US_ERR_AUTH);
    }
    /* Account is locked for 600 seconds: even the right password must fail. */
    AI_EQ_INT(us_auth_login(&auth, "carol", "secret123", 1001), US_ERR_AUTH);
    AI_EQ_INT(us_auth_login(&auth, "carol", "secret123", 1601), US_OK);
}

AI_TEST("unit", test_auth_login_does_not_leak_password) {
    us_auth_t auth;
    FILE *capture;
    char buffer[256];
    int saved_fd;
    size_t bytes;

    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(&auth, "harry", "secret123", "harry@example.com"), US_OK);
    capture = tmpfile();
    AI_ASSERT_MSG(capture != NULL, "tmpfile failed");
    saved_fd = dup(fileno(stderr));
    AI_ASSERT(saved_fd >= 0);
    AI_ASSERT(dup2(fileno(capture), fileno(stderr)) >= 0);

    AI_EQ_INT(us_auth_login(&auth, "harry", "LeakMe123!", 1000), US_ERR_AUTH);
    fflush(stderr);
    AI_ASSERT(dup2(saved_fd, fileno(stderr)) >= 0);
    close(saved_fd);

    rewind(capture);
    bytes = fread(buffer, 1, sizeof(buffer) - 1, capture);
    buffer[bytes] = '\0';
    fclose(capture);
    AI_ASSERT_MSG(strstr(buffer, "LeakMe123!") == NULL,
                  "password was written to stderr: %s", buffer);
}

AI_TEST("unit", test_auth_reset_token_respects_buffer_size) {
    us_auth_t auth;
    ai_guarded_small_token_t token;

    memset(&token, 0, sizeof(token));
    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(&auth, "dave", "secret123", "dave@example.com"), US_OK);
    AI_EQ_INT(us_auth_issue_reset(&auth, "dave", 1000, token.value, sizeof(token.value)),
              US_ERR_RANGE);
    AI_ASSERT_MSG(ai_guard_is_clean(token.guard, sizeof(token.guard)),
                  "reset token overflowed the caller supplied buffer");
}

AI_TEST("unit", test_auth_reset_password_rejects_short_password) {
    us_auth_t auth;
    char token[US_TOKEN_MAX];

    us_auth_init(&auth);
    AI_EQ_INT(us_auth_register(&auth, "erin", "secret123", "erin@example.com"), US_OK);
    AI_EQ_INT(us_auth_issue_reset(&auth, "erin", 1000, token, sizeof(token)), US_OK);
    AI_EQ_INT(us_auth_reset_password(&auth, "erin", token, "short", 1100), US_ERR_ARGUMENT);
    AI_EQ_INT(us_auth_login(&auth, "erin", "short", 1100), US_ERR_AUTH);
    AI_EQ_INT(us_auth_login(&auth, "erin", "secret123", 1100), US_OK);
}