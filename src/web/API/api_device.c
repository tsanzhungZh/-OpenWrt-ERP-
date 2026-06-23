#include "mongoose.h"
#include "route.h"
#include "api_device.h"
#include "device.h"
#include "device_timeline.h"
#include "session.h"
#include "cJSON.h"
#include <stdlib.h>
#include <string.h>

void web_api_get_devices_info(struct mg_connection *c, struct mg_http_message *hm) {
    device_info_t devices[MAX_DEVICES];
    int count = device_scan_all(devices, MAX_DEVICES);

    char *json = device_list_to_json(devices, count);
    if (!json) {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"internal error\"}");
        return;
    }

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/devices", web_api_get_devices_info);

void web_api_get_devices_stats(struct mg_connection *c, struct mg_http_message *hm) {
    device_info_t devices[MAX_DEVICES];
    int count = device_scan_all(devices, MAX_DEVICES);

    device_bind_t binds[MAX_BIND_DEVICES];
    int bind_count = device_bind_list_all(binds, MAX_BIND_DEVICES);

    int online_count = 0;
    for (int i = 0; i < count; i++) {
        if (devices[i].online) online_count++;
    }

    cJSON *arr = cJSON_CreateArray();
    if (!arr) {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"internal error\"}");
        return;
    }

    for (int i = 0; i < count; i++) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "mac", devices[i].mac);
        cJSON_AddStringToObject(item, "ip", devices[i].ip);
        cJSON_AddStringToObject(item, "hostname", devices[i].hostname);
        cJSON_AddStringToObject(item, "interface", devices[i].interface);
        cJSON_AddBoolToObject(item, "is_wifi", devices[i].is_wifi);
        cJSON_AddBoolToObject(item, "online", devices[i].online);

        char bound_user[64] = {0};
        int is_bound = 0;
        for (int j = 0; j < bind_count; j++) {
            if (strcasecmp(binds[j].mac, devices[i].mac) == 0) {
                strncpy(bound_user, binds[j].username, sizeof(bound_user) - 1);
                is_bound = 1;
                break;
            }
        }
        cJSON_AddBoolToObject(item, "is_bound", is_bound);
        if (is_bound) {
            cJSON_AddStringToObject(item, "bound_user", bound_user);
        }

        cJSON_AddItemToArray(arr, item);
    }

    cJSON *root = cJSON_CreateObject();
    cJSON_AddItemToObject(root, "devices", arr);
    cJSON_AddNumberToObject(root, "total", cJSON_GetArraySize(arr));
    cJSON_AddNumberToObject(root, "online", online_count);
    cJSON_AddNumberToObject(root, "bound", bind_count);

    char *json = cJSON_Print(root);
    cJSON_Delete(root);

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/devices/stats", web_api_get_devices_stats);

void web_api_device_bind(struct mg_connection *c, struct mg_http_message *hm) {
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

    char mac[DEVICE_MAX_MAC] = {0};
    char hostname[DEVICE_MAX_NAME] = {0};

    mg_http_get_var(&hm->body, "mac", mac, sizeof(mac));
    mg_http_get_var(&hm->body, "hostname", hostname, sizeof(hostname));

    if (mac[0] == '\0') {
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"missing mac\"}");
        return;
    }

    int ret = device_bind_save(username, mac, hostname[0] ? hostname : "unknown");
    if (ret == 0) {
        printf("[bind] %s -> %s (%s)\n", username, mac, hostname);
        mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                      "{\"ok\":1}");
    } else if (ret == -2) {
        mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                      "{\"error\":\"limit\",\"msg\":\"每个账户最多绑定2个设备\"}");
    } else {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"bind failed\"}");
    }
}

ROUTE_POST("/api/device/bind", web_api_device_bind);

void web_api_device_unbind(struct mg_connection *c, struct mg_http_message *hm) {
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

    int ret = device_bind_unbind(username);
    if (ret == 0) {
        printf("[bind] unbound %s\n", username);
        mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                      "{\"ok\":1}");
    } else {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"unbind failed or no device bound\"}");
    }
}

ROUTE_POST("/api/device/unbind", web_api_device_unbind);

void web_api_get_devices_traffic(struct mg_connection *c, struct mg_http_message *hm) {
    device_info_t devices[MAX_DEVICES];
    int count = device_scan_traffic(devices, MAX_DEVICES);

    device_bind_t binds[MAX_BIND_DEVICES];
    int bind_count = device_bind_list_all(binds, MAX_BIND_DEVICES);

    int online_count = 0;
    for (int i = 0; i < count; i++) {
        if (devices[i].online) online_count++;
    }

    cJSON *arr = cJSON_CreateArray();
    if (!arr) {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"internal error\"}");
        return;
    }

    char *json = device_list_to_json(devices, count);
    cJSON *devices_arr = cJSON_Parse(json);
    free(json);

    if (!devices_arr) {
        cJSON_Delete(arr);
        mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"internal error\"}");
        return;
    }

    int dev_count = cJSON_GetArraySize(devices_arr);
    for (int i = 0; i < dev_count; i++) {
        cJSON *item = cJSON_GetArrayItem(devices_arr, i);
        cJSON *mac = cJSON_GetObjectItem(item, "mac");
        if (!mac || !cJSON_IsString(mac)) continue;

        for (int j = 0; j < bind_count; j++) {
            if (strcasecmp(binds[j].mac, mac->valuestring) == 0) {
                cJSON_AddBoolToObject(item, "is_bound", 1);
                cJSON_AddStringToObject(item, "bound_user", binds[j].username);
                break;
            }
        }
        if (!cJSON_GetObjectItem(item, "is_bound")) {
            cJSON_AddBoolToObject(item, "is_bound", 0);
        }
    }

    cJSON *root = cJSON_CreateObject();
    cJSON_AddItemToObject(root, "devices", devices_arr);
    cJSON_AddNumberToObject(root, "total", count);
    cJSON_AddNumberToObject(root, "online", online_count);
    cJSON_AddNumberToObject(root, "bound", bind_count);

    char *resp = cJSON_Print(root);
    cJSON_Delete(root);

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", resp);
    free(resp);
}

ROUTE_GET("/api/devices/traffic", web_api_get_devices_traffic);