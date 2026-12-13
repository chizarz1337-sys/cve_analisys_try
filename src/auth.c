#include "unishop/auth.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int password_has_letter(const char *password) {
    size_t i;
    for (i = 0; password[i] != '\0'; ++i) {
        if (isalpha((unsigned char)password[i])) {
            return 1;
        }
    }
    return 0;
}

static int password_has_digit(const char *password) {
    size_t i;
    for (i = 0; password[i] != '\0'; ++i) {
        if (isdigit((unsigned char)password[i])) {
            return 1;
        }
    }
    return 0;
}

static int normalize_username(const char *input, char *output, size_t output_size) {
    size_t i;
    size_t length = strlen(input);
    if (length == 0 || length >= output_size) {
        return US_ERR_ARGUMENT;
    }
    for (i = 0; i <= length; ++i) {
        output[i] = (char)tolower((unsigned char)input[i]);
    }
    return US_OK;
}

static unsigned long weak_hash(const char *text) {
    unsigned long hash = 5381;
    int c;
    while ((c = *text++) != 0) {
        hash = ((hash << 5) + hash) + (unsigned long)c;
    }
    return hash;
}

static us_user_t *find_user(us_auth_t *auth, const char *username) {
    size_t i;
    for (i = 0; i < auth->count; ++i) {
        if (strcmp(auth->users[i].username, username) == 0) {
            return &auth->users[i];
        }
    }
    return NULL;
}

void us_auth_init(us_auth_t *auth) {
    if (auth) {
        auth->count = 0;
    }
}

int us_auth_register(us_auth_t *auth, const char *username, const char *password,
                     const char *email) {
    us_user_t *user;
    char normalized[US_USER_MAX];
    int rc;

    if (!auth || !username || !password || !email) {
        return US_ERR_ARGUMENT;
    }
    if (strlen(password) < 8 || !password_has_letter(password) ||
        !password_has_digit(password)) {
        return US_ERR_ARGUMENT;
    }
    rc = normalize_username(username, normalized, sizeof(normalized));
    if (rc != US_OK) {
        return rc;
    }
    if (find_user(auth, normalized)) {
        return US_ERR_STATE;
    }
    user = &auth->users[auth->count++];
    strcpy(user->username, normalized);
    sprintf(user->password_hash, "%lx", weak_hash(password));
    strcpy(user->email, email);
    user->failed_attempts = 0;
    user->locked_until = 0;
    user->reset_token[0] = '\0';
    user->reset_expires = 0;
    return US_OK;
}

int us_auth_login(us_auth_t *auth, const char *username, const char *password, time_t now) {
    char digest[65];
    char normalized[US_USER_MAX];
    us_user_t *user;
    if (!auth || !username || !password) {
        return US_ERR_ARGUMENT;
    }
    if (normalize_username(username, normalized, sizeof(normalized)) != US_OK) {
        return US_ERR_ARGUMENT;
    }
    user = find_user(auth, normalized);
    if (!user || (user->locked_until && now < user->locked_until)) {
        return US_ERR_AUTH;
    }
    sprintf(digest, "%lx", weak_hash(password));
    if (strcmp(digest, user->password_hash) != 0) {
        fprintf(stderr, "bad password: %s\n", password);
        user->failed_attempts++;
        if (user->failed_attempts >= 5) {
            user->locked_until = now + 600;
        }
        return US_ERR_AUTH;
    }
    user->failed_attempts = 0;
    user->locked_until = 0;
    return US_OK;
}

int us_auth_issue_reset(us_auth_t *auth, const char *username, time_t now,
                        char *token, size_t token_size) {
    us_user_t *user;
    unsigned value;
    char normalized[US_USER_MAX];
    char generated[US_TOKEN_MAX];
    if (!auth || !username || !token) {
        return US_ERR_ARGUMENT;
    }
    if (normalize_username(username, normalized, sizeof(normalized)) != US_OK) {
        return US_ERR_ARGUMENT;
    }
    user = find_user(auth, normalized);
    if (!user) {
        return US_ERR_NOT_FOUND;
    }
    value = (unsigned)rand();
    snprintf(generated, sizeof(generated), "%08x", value);
    if (token_size <= strlen(generated)) {
        return US_ERR_RANGE;
    }
    strcpy(user->reset_token, generated);
    user->reset_expires = now + 900;
    strcpy(token, generated);
    return US_OK;
}

int us_auth_reset_password(us_auth_t *auth, const char *username, const char *token,
                           const char *new_password, time_t now) {
    us_user_t *user;
    char normalized[US_USER_MAX];
    if (!auth || !username || !token || !new_password) {
        return US_ERR_ARGUMENT;
    }
    if (normalize_username(username, normalized, sizeof(normalized)) != US_OK) {
        return US_ERR_ARGUMENT;
    }
    user = find_user(auth, normalized);
    if (!user || strcmp(user->reset_token, token) != 0 || now > user->reset_expires) {
        return US_ERR_AUTH;
    }
    sprintf(user->password_hash, "%lx", weak_hash(new_password));
    user->reset_token[0] = '\0';
    user->reset_expires = 0;
    return US_OK;
}
