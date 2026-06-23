#include "mongoose.h"
#include "route.h"
#include "api_session.h"
#include "session.h"
#include "device.h"
#include "cJSON.h"
#include <string.h>
#include <stdlib.h>

void web_api_session_info(struct mg_connection *c, struct mg_http_message *hm) {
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

    device_bind_t bind_info;
    int has_bind = (device_bind_find_by_username(username, &bind_info) == 0);

    device_bind_t all_binds[MAX_BIND_DEVICES];
    int bind_count = device_bind_list_all(all_binds, MAX_BIND_DEVICES);

    char avatar_url[128] = {0};
    snprintf(avatar_url, sizeof(avatar_url), "/api/avatar?username=%s", username);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "username", username);
    cJSON_AddStringToObject(root, "avatar_url", avatar_url);

    cJSON *devices_arr = cJSON_CreateArray();
    int user_bind_count = 0;
    for (int i = 0; i < bind_count; i++) {
        if (strcmp(all_binds[i].username, username) != 0) continue;
        user_bind_count++;
        cJSON *dev = cJSON_CreateObject();
        cJSON_AddStringToObject(dev, "mac", all_binds[i].mac);
        cJSON_AddStringToObject(dev, "hostname", all_binds[i].hostname);
        cJSON_AddNumberToObject(dev, "bind_time", (double)all_binds[i].bind_time);
        cJSON_AddItemToArray(devices_arr, dev);
    }

    cJSON_AddItemToObject(root, "devices", devices_arr);
    cJSON_AddNumberToObject(root, "bind_count", user_bind_count);

    if (has_bind) {
        cJSON *dev = cJSON_CreateObject();
        cJSON_AddStringToObject(dev, "mac", bind_info.mac);
        cJSON_AddStringToObject(dev, "hostname", bind_info.hostname);
        cJSON_AddNumberToObject(dev, "bind_time", (double)bind_info.bind_time);
        cJSON_AddItemToObject(root, "device", dev);
    } else {
        cJSON_AddNullToObject(root, "device");
    }

    char *json = cJSON_Print(root);
    cJSON_Delete(root);

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/session/info", web_api_session_info);