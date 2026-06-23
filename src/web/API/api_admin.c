#include "mongoose.h"
#include "route.h"
#include "api_admin.h"
#include "session.h"
#include "account.h"
#include "device.h"
#include "cJSON.h"
#include <string.h>
#include <stdlib.h>

#define ROOT_USER "root"

static int check_root(struct mg_connection *c, struct mg_http_message *hm, char *username_out, int out_size) {
    char token[TOKEN_LEN + 1] = {0};
    if (session_get_token(hm, token, sizeof(token)) <= 0) {
        mg_http_reply(c, 401, "Content-Type: application/json\r\n",
                      "{\"error\":\"not logged in\"}");
        return -1;
    }

    char username[64] = {0};
    if (!session_validate(token, username, sizeof(username))) {
        mg_http_reply(c, 401, "Content-Type: application/json\r\n",
                      "{\"error\":\"session expired\"}");
        return -1;
    }

    if (strcmp(username, ROOT_USER) != 0) {
        mg_http_reply(c, 403, "Content-Type: application/json\r\n",
                      "{\"error\":\"forbidden\"}");
        return -1;
    }

    if (username_out && out_size > 0) {
        strncpy(username_out, username, out_size - 1);
        username_out[out_size - 1] = '\0';
    }
    return 0;
}

void web_api_admin_users(struct mg_connection *c, struct mg_http_message *hm) {
    if (check_root(c, hm, NULL, 0) != 0) return;

    char *users_json = user_list_all();
    if (!users_json) {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"internal error\"}");
        return;
    }

    device_bind_t binds[MAX_BIND_DEVICES];
    int bind_count = device_bind_list_all(binds, MAX_BIND_DEVICES);

    cJSON *users = cJSON_Parse(users_json);
    free(users_json);
    if (!users) {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"parse error\"}");
        return;
    }

    cJSON *item;
    cJSON_ArrayForEach(item, users) {
        cJSON *u = cJSON_GetObjectItem(item, "username");
        if (!u || !cJSON_IsString(u)) continue;

        cJSON *devices_arr = cJSON_CreateArray();
        for (int i = 0; i < bind_count; i++) {
            if (strcmp(binds[i].username, u->valuestring) == 0) {
                cJSON *dev = cJSON_CreateObject();
                cJSON_AddStringToObject(dev, "mac", binds[i].mac);
                cJSON_AddStringToObject(dev, "hostname", binds[i].hostname);
                cJSON_AddItemToArray(devices_arr, dev);
            }
        }
        cJSON_AddItemToObject(item, "devices", devices_arr);
    }

    char *json = cJSON_Print(users);
    cJSON_Delete(users);

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/admin/users", web_api_admin_users);

void web_api_admin_delete_user(struct mg_connection *c, struct mg_http_message *hm) {
    if (check_root(c, hm, NULL, 0) != 0) return;

    char target[64] = {0};
    mg_http_get_var(&hm->body, "username", target, sizeof(target));

    if (target[0] == '\0') {
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"missing username\"}");
        return;
    }

    if (strcmp(target, ROOT_USER) == 0) {
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"cannot delete root\"}");
        return;
    }

    device_bind_unbind(target);

    int ret = user_delete(target);
    if (ret == 0) {
        printf("[admin] deleted user '%s'\n", target);
        mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                      "{\"ok\":1}");
    } else if (ret == -1) {
        mg_http_reply(c, 404, "Content-Type: application/json\r\n",
                      "{\"error\":\"user not found\"}");
    } else {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"delete failed\"}");
    }
}

ROUTE_POST("/api/admin/delete_user", web_api_admin_delete_user);

void web_api_admin_unbind_user(struct mg_connection *c, struct mg_http_message *hm) {
    if (check_root(c, hm, NULL, 0) != 0) return;

    char mac[DEVICE_MAX_MAC] = {0};
    mg_http_get_var(&hm->body, "mac", mac, sizeof(mac));

    if (mac[0] == '\0') {
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"missing mac\"}");
        return;
    }

    char bound_user[64] = {0};
    if (device_bind_find_user_by_mac(mac, bound_user, sizeof(bound_user)) != 0) {
        mg_http_reply(c, 404, "Content-Type: application/json\r\n",
                      "{\"error\":\"device not bound\"}");
        return;
    }

    int ret = device_bind_unbind(bound_user);
    if (ret == 0) {
        printf("[admin] unbound device %s from user '%s'\n", mac, bound_user);
        mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                      "{\"ok\":1}");
    } else {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"unbind failed\"}");
    }
}

ROUTE_POST("/api/admin/unbind_user", web_api_admin_unbind_user);