#include "mongoose.h"
#include "route.h"
#include "api_timeline.h"
#include "device_timeline.h"
#include "device.h"
#include "session.h"
#include "account.h"
#include "cJSON.h"
#include <string.h>
#include <stdlib.h>

void web_api_device_timeline(struct mg_connection *c, struct mg_http_message *hm) {
    char mac[64] = {0};
    char days_str[16] = {0};

    mg_http_get_var(&hm->query, "mac", mac, sizeof(mac));
    mg_http_get_var(&hm->query, "days", days_str, sizeof(days_str));

    if (mac[0] == '\0') {
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"missing mac parameter\"}");
        return;
    }

    int days = 7;
    if (days_str[0]) {
        int n = atoi(days_str);
        if (n > 0 && n <= 365) days = n;
    }

    char *json = device_timeline_query_daily(mac, days);
    if (!json) {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"internal error\"}");
        return;
    }

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/device/timeline", web_api_device_timeline);

void web_api_device_timeline_all(struct mg_connection *c, struct mg_http_message *hm) {
    char token[TOKEN_LEN + 1] = {0};
    if (session_get_token(hm, token, sizeof(token)) <= 0) {
        mg_http_reply(c, 401, "Content-Type: application/json\r\n",
                      "{\"error\":\"not logged in\"}");
        return;
    }

    char username[64] = {0};
    if (!session_validate(token, username, sizeof(username))) {
        mg_http_reply(c, 401, "Content-Type: application/json\r\n",
                      "{\"error\":\"session expired\"}");
        return;
    }

    char days_str[16] = {0};
    mg_http_get_var(&hm->query, "days", days_str, sizeof(days_str));
    int days = 7;
    if (days_str[0]) {
        int n = atoi(days_str);
        if (n > 0 && n <= 365) days = n;
    }

    char *all_users_json = user_list_all();
    if (!all_users_json) {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"internal error\"}");
        return;
    }

    cJSON *all_users = cJSON_Parse(all_users_json);
    free(all_users_json);
    if (!all_users || !cJSON_IsArray(all_users)) {
        if (all_users) cJSON_Delete(all_users);
        mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"parse error\"}");
        return;
    }

    device_bind_t binds[MAX_BIND_DEVICES];
    int bind_count = device_bind_list_all(binds, MAX_BIND_DEVICES);

    cJSON *users_arr = cJSON_CreateArray();
    if (!users_arr) {
        cJSON_Delete(all_users);
        mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"internal error\"}");
        return;
    }

    cJSON *u_item;
    cJSON_ArrayForEach(u_item, all_users) {
        cJSON *un = cJSON_GetObjectItem(u_item, "username");
        if (!un || !cJSON_IsString(un)) continue;

        cJSON *user_obj = cJSON_CreateObject();
        cJSON_AddStringToObject(user_obj, "username", un->valuestring);
        cJSON *devices_arr = cJSON_CreateArray();
        cJSON_AddItemToObject(user_obj, "devices", devices_arr);

        for (int i = 0; i < bind_count; i++) {
            if (strcmp(binds[i].username, un->valuestring) != 0) continue;

            char *tl_json = device_timeline_query_daily(binds[i].mac, days);
            cJSON *tl = NULL;
            if (tl_json) {
                tl = cJSON_Parse(tl_json);
                free(tl_json);
            }
            if (!tl) tl = cJSON_CreateArray();

            cJSON *dev = cJSON_CreateObject();
            cJSON_AddStringToObject(dev, "mac", binds[i].mac);
            cJSON_AddStringToObject(dev, "hostname", binds[i].hostname);
            cJSON_AddItemToObject(dev, "timeline", tl);
            cJSON_AddItemToArray(devices_arr, dev);
        }

        cJSON_AddItemToArray(users_arr, user_obj);
    }

    cJSON_Delete(all_users);

    char *json = cJSON_Print(users_arr);
    cJSON_Delete(users_arr);

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/timeline/all", web_api_device_timeline_all);