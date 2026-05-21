#ifndef SESSION_H
#define SESSION_H

#include "mongoose.h"        // 必须！否则 struct mg_str 未知
#include "account.h"         // 你需要 ACCOUNT_MAX_NAME 定义

#define MAX_SESSIONS    10
#define TOKEN_LEN       32
#define COOKIE_NAME     "session_token"
#define SESSION_EXPIRE  (345600)   // 96小时

typedef struct {
    char token[TOKEN_LEN + 1];
    char username[ACCOUNT_MAX_NAME];
    time_t expire;
} session_t;

extern session_t g_sessions[MAX_SESSIONS];
extern int g_session_count;

int  session_create(const char *username, char *out_token, int out_len);
int  session_validate(const char *token, char *username_out, int size);
void session_destroy(const char *token);
void session_cleanup_expired(void);
int  session_get_token(struct mg_http_message *hm, char *token, int size);

#endif