#include "mongoose.h"
#include "route.h"
#include "api_device.h"
#include "device.h"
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