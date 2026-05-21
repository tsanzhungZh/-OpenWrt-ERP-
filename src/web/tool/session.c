#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "session.h"

session_t g_sessions[MAX_SESSIONS];
int g_session_count = 0;

/* ---------- 安全的随机数生成（嵌入式兼容） ---------- */
static void random_bytes(unsigned char *buf, int len) {
    FILE *fp = fopen("/dev/urandom", "rb");
    if (!fp) {
        // 极端情况：无 /dev/urandom，使用时间+地址做种子，降低安全性但不会卡死
        srand(time(NULL) ^ (unsigned long)buf);
        for (int i = 0; i < len; i++) buf[i] = rand() & 0xFF;
        return;
    }
    fread(buf, 1, len, fp);
    fclose(fp);
}

static void generate_token(char *buf, int len) {
    const char hex[] = "0123456789abcdef";
    unsigned char rand[TOKEN_LEN / 2];
    random_bytes(rand, sizeof(rand));
    for (int i = 0; i < (int)sizeof(rand); i++) {
        buf[i*2]   = hex[(rand[i] >> 4) & 0xF];
        buf[i*2+1] = hex[rand[i] & 0xF];
    }
    buf[TOKEN_LEN] = '\0';
}

/* ---------- 公共函数 ---------- */
int session_create(const char *username, char *out_token, int out_len) {
    session_cleanup_expired();
    if (g_session_count >= MAX_SESSIONS) return -1;

    generate_token(g_sessions[g_session_count].token, TOKEN_LEN);
    strncpy(g_sessions[g_session_count].username, username, ACCOUNT_MAX_NAME-1);
    g_sessions[g_session_count].expire = time(NULL) + SESSION_EXPIRE;
    g_session_count++;

    if (out_token && out_len > 0) {
        strncpy(out_token, g_sessions[g_session_count-1].token, out_len-1);
        out_token[out_len-1] = '\0';
    }
    return 0;
}

int session_validate(const char *token, char *username_out, int size) {
    if (!token) return 0;
    time_t now = time(NULL);
    for (int i = 0; i < g_session_count; i++) {
        if (g_sessions[i].expire > now &&
            strcmp(g_sessions[i].token, token) == 0) {
            if (username_out && size > 0) {
                strncpy(username_out, g_sessions[i].username, size-1);
                username_out[size-1] = '\0';
            }
            // 可选：续期
            g_sessions[i].expire = now + SESSION_EXPIRE;
            return 1;
        }
    }
    return 0;
}

void session_destroy(const char *token) {
    for (int i = 0; i < g_session_count; i++) {
        if (strcmp(g_sessions[i].token, token) == 0) {
            g_sessions[i] = g_sessions[g_session_count-1];
            g_session_count--;
            break;
        }
    }
}

void session_cleanup_expired(void) {
    time_t now = time(NULL);
    int i = 0;
    while (i < g_session_count) {
        if (g_sessions[i].expire <= now) {
            g_sessions[i] = g_sessions[g_session_count-1];
            g_session_count--;
        } else {
            i++;
        }
    }
}

/* ---------- 从 Cookie 中提取会话 token ---------- */
int session_get_token(struct mg_http_message *hm, char *token, int size) {
    struct mg_str *cookie_hdr = mg_http_get_header(hm, "Cookie");
    if (cookie_hdr == NULL) return -1;
    if (cookie_hdr->buf == NULL || cookie_hdr->len == 0) return -1;

    size_t cookie_len = cookie_hdr->len;
    char buf[512] = {0};
    size_t len = cookie_len < sizeof(buf)-1 ? cookie_len : sizeof(buf)-1;
    memcpy(buf, cookie_hdr->buf, len);
    buf[len] = '\0';

    char *start = strstr(buf, COOKIE_NAME "=");
    if (!start) return -1;
    start += strlen(COOKIE_NAME "=");

    char *end = strchr(start, ';');
    len = end ? (size_t)(end - start) : strlen(start);
    if (len >= (size_t)size) len = size - 1;
    memcpy(token, start, len);
    token[len] = '\0';
    return (int)len;
}