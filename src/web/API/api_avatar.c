#include "mongoose.h"
#include "route.h"
#include "api_avatar.h"
#include "avatar.h"
#include "cJSON.h"
#include <string.h>
#include <stdlib.h>

static int base64_decode(const char *in, unsigned char *out, int out_size) {
    static int tbl_ready = 0;
    static unsigned char tbl[256];
    if (!tbl_ready) {
        memset(tbl, 0xFF, 256);
        const char *map = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; i++)
            tbl[(unsigned char)map[i]] = (unsigned char)i;
        tbl_ready = 1;
    }

    int len = strlen(in);
    int out_len = 0, val = 0, valb = -8;
    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '=') break;
        if (tbl[c] == 0xFF) continue;
        val = (val << 6) | tbl[c];
        valb += 6;
        if (valb >= 0) {
            if (out_len < out_size)
                out[out_len++] = (unsigned char)((val >> valb) & 0xFF);
            valb -= 8;
        }
    }
    return out_len;
}

void web_api_avatar_upload(struct mg_connection *c, struct mg_http_message *hm) {
    char *body_str = (char *)malloc(hm->body.len + 1);
    if (!body_str) {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"out of memory\"}");
        return;
    }
    memcpy(body_str, hm->body.buf, hm->body.len);
    body_str[hm->body.len] = '\0';

    cJSON *json = cJSON_Parse(body_str);
    free(body_str);

    if (!json) {
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"invalid json\"}");
        return;
    }

    cJSON *u = cJSON_GetObjectItem(json, "username");
    cJSON *m = cJSON_GetObjectItem(json, "mime");
    cJSON *d = cJSON_GetObjectItem(json, "data");

    if (!u || !cJSON_IsString(u) || !d || !cJSON_IsString(d)) {
        cJSON_Delete(json);
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"missing fields\"}");
        return;
    }

    const char *username = u->valuestring;
    const char *b64 = d->valuestring;
    const char *mime = m && cJSON_IsString(m) ? m->valuestring : "image/png";

    unsigned char *buf = (unsigned char *)malloc(AVATAR_MAX_SIZE);
    if (!buf) {
        cJSON_Delete(json);
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"out of memory\"}");
        return;
    }

    int dec_len = base64_decode(b64, buf, AVATAR_MAX_SIZE);
    if (dec_len <= 0) {
        free(buf);
        cJSON_Delete(json);
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"invalid image data\"}");
        return;
    }

    int ret = avatar_save(username, mime, buf, dec_len);
    free(buf);
    cJSON_Delete(json);

    if (ret == 0) {
        mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                      "{\"ok\":1}");
    } else {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"save failed\"}");
    }
}

void web_api_avatar_get(struct mg_connection *c, struct mg_http_message *hm) {
    char username[64] = {0};
    mg_http_get_var(&hm->query, "username", username, sizeof(username));
    if (username[0] == '\0') {
        mg_http_reply(c, 400, "", "missing username");
        return;
    }

    int sz = avatar_get_size(username);
    if (sz <= 0) {
        mg_http_reply(c, 404, "", "not found");
        return;
    }

    unsigned char *buf = (unsigned char *)malloc(sz);
    if (!buf) {
        mg_http_reply(c, 500, "", "out of memory");
        return;
    }

    int read_sz = avatar_load(username, buf, sz);
    if (read_sz <= 0) {
        free(buf);
        mg_http_reply(c, 500, "", "read error");
        return;
    }

    char mime[64] = {0};
    avatar_get_mime(username, mime, sizeof(mime));

    char hdr[128];
    snprintf(hdr, sizeof(hdr), "Content-Type: %s\r\n", mime);
    mg_http_reply(c, 200, hdr, "%.*s", read_sz, buf);
    free(buf);
}

ROUTE_POST("/api/avatar/upload", web_api_avatar_upload);
ROUTE_GET("/api/avatar", web_api_avatar_get);