#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include "mongoose.h"

/* 从 mg_str 提取字符串指针（不依赖成员名） */
static inline const char *mg_str_ptr(const struct mg_str *s) {
    const char *ptr;
    memcpy(&ptr, s, sizeof(ptr));
    return ptr;
}

/* URL 解码 */
static int url_decode(const char *src, int src_len, char *dst, int dst_len) {
    int i = 0, j = 0;
    while (i < src_len && j < dst_len - 1) {
        if (src[i] == '%' && i + 2 < src_len && isxdigit(src[i+1]) && isxdigit(src[i+2])) {
            char hex[3] = { src[i+1], src[i+2], '\0' };
            dst[j++] = (char) strtol(hex, NULL, 16);
            i += 3;
        } else if (src[i] == '+') {
            dst[j++] = ' ';
            i++;
        } else {
            dst[j++] = src[i++];
        }
    }
    dst[j] = '\0';
    return j;
}

int get_form_var(struct mg_http_message *hm, const char *name,
                 char *out, int out_size) {
    if (!hm || !name || !out || out_size <= 0) return 0;

    // 数据来源：body 或 query
    struct mg_str data = hm->body.len > 0 ? hm->body : hm->query;
    if (data.len == 0) return 0;

    char buf[512] = {0};
    int len = data.len < (int)sizeof(buf) - 1 ? data.len : (int)sizeof(buf) - 1;
    memcpy(buf, mg_str_ptr(&data), len);   // 用辅助函数取指针
    buf[len] = '\0';

    char *pair = strtok(buf, "&");
    while (pair) {
        char key[128] = {0};
        char value[128] = {0};
        char *eq = strchr(pair, '=');
        if (eq) {
            int key_len = eq - pair;
            if (key_len > (int)sizeof(key) - 1) key_len = sizeof(key) - 1;
            memcpy(key, pair, key_len);
            key[key_len] = '\0';
            url_decode(eq + 1, strlen(eq + 1), value, sizeof(value));
        } else {
            strncpy(key, pair, sizeof(key) - 1);
        }
        if (strcmp(key, name) == 0) {
            int out_len = strlen(value);
            if (out_len >= out_size) out_len = out_size - 1;
            memcpy(out, value, out_len);
            out[out_len] = '\0';
            return out_len;
        }
        pair = strtok(NULL, "&");
    }
    return 0;
}

// 自定义安全文件发送函数（放在 main.c 或公共文件）
void serve_simple_file(struct mg_connection *c, const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        mg_http_reply(c, 404, "", "File not found");
        return;
    }
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    char *buf = (char*)malloc(size);
    if (!buf) {
        fclose(fp);
        mg_http_reply(c, 500, "", "Memory error");
        return;
    }
    fread(buf, 1, size, fp);
    fclose(fp);

    mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
                  "%.*s", (int)size, buf);
    free(buf);
}