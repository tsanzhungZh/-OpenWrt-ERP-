#include "mongoose.h"
#include "route.h"
#include "api_signin.h"
#include "signin.h"
#include "device.h"
#include "session.h"
#include "cJSON.h"
#include <string.h>
#include <stdlib.h>

#define SIGNIN_MAX_DEVS 16

/* 从请求中获取当前登录用户名 */
static int get_username(struct mg_connection *c, struct mg_http_message *hm,
                        char *username, int size) {
    char token[TOKEN_LEN + 1] = {0};
    if (session_get_token(hm, token, sizeof(token)) <= 0) return -1;
    return session_validate(token, username, size) ? 0 : -1;
}

void web_api_signin_status(struct mg_connection *c, struct mg_http_message *hm) {
    char username[64] = {0};
    if (get_username(c, hm, username, sizeof(username)) != 0) {
        mg_http_reply(c, 401, "Content-Type: application/json\r\n",
                      "{\"error\":\"not logged in\"}");
        return;
    }

    int signed_in = signin_is_done_today(username);
    int can_signin = 0;
    char condition_msg[256] = {0};
    int bind_count = 0;
    long long total_online = 0, max_single = 0;

    signin_check_condition(username, &can_signin, condition_msg, sizeof(condition_msg),
                           &bind_count, &total_online, &max_single);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "username", username);
    cJSON_AddBoolToObject(root, "signed_in", signed_in);
    cJSON_AddBoolToObject(root, "can_signin", !signed_in && can_signin);
    cJSON_AddNumberToObject(root, "bind_count", bind_count);
    cJSON_AddNumberToObject(root, "total_online", (double)total_online);
    cJSON_AddNumberToObject(root, "max_single", (double)max_single);
    cJSON_AddStringToObject(root, "condition_msg", condition_msg);

    /* 本月签到数 */
    int month_count = signin_month_count(username);
    cJSON_AddNumberToObject(root, "month_count", month_count);

    /* 连续签到 */
    int consecutive = signin_consecutive_days(username);
    cJSON_AddNumberToObject(root, "consecutive_days", consecutive);

    /* 各设备详情 */
    cJSON *devices_arr = cJSON_CreateArray();
    device_bind_t binds[MAX_BIND_DEVICES];
    int cnt = device_bind_list_all(binds, MAX_BIND_DEVICES);
    for (int i = 0; i < cnt; i++) {
        if (strcmp(binds[i].username, username) != 0) continue;
        cJSON *dev = cJSON_CreateObject();
        cJSON_AddStringToObject(dev, "mac", binds[i].mac);
        cJSON_AddStringToObject(dev, "hostname", binds[i].hostname);
        long long dur = calc_device_online_today(binds[i].mac);
        cJSON_AddNumberToObject(dev, "online_seconds", (double)dur);
        cJSON_AddItemToArray(devices_arr, dev);
    }
    cJSON_AddItemToObject(root, "devices", devices_arr);

    char *json = cJSON_Print(root);
    cJSON_Delete(root);
    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/signin/status", web_api_signin_status);

void web_api_signin_do(struct mg_connection *c, struct mg_http_message *hm) {
    char username[64] = {0};
    if (get_username(c, hm, username, sizeof(username)) != 0) {
        mg_http_reply(c, 401, "Content-Type: application/json\r\n",
                      "{\"error\":\"not logged in\"}");
        return;
    }

    if (signin_is_done_today(username)) {
        mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                      "{\"ok\":0,\"error\":\"already signed in today\"}");
        return;
    }

    int can_signin = 0;
    signin_check_condition(username, &can_signin, NULL, 0, NULL, NULL, NULL);
    if (!can_signin) {
        mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                      "{\"ok\":0,\"error\":\"condition not met\"}");
        return;
    }

    int ret = signin_do(username);
    if (ret == 0) {
        mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                      "{\"ok\":1}");
    } else {
        mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                      "{\"ok\":0,\"error\":\"signin failed\"}");
    }
}

ROUTE_POST("/api/signin", web_api_signin_do);