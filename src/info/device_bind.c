#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "device.h"
#include "cJSON.h"

static cJSON* load_bind_db(void) {
    FILE *fp = fopen(DEVICE_BIND_PATH, "r");
    if (!fp) return cJSON_CreateArray();
    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len <= 0) { fclose(fp); return cJSON_CreateArray(); }
    char *buf = (char*)malloc(len + 1);
    if (!buf) { fclose(fp); return cJSON_CreateArray(); }
    size_t read_len = fread(buf, 1, len, fp);
    buf[read_len] = '\0';
    fclose(fp);
    cJSON *root = cJSON_Parse(buf);
    free(buf);
    if (!root || !cJSON_IsArray(root)) {
        if (root) cJSON_Delete(root);
        return cJSON_CreateArray();
    }
    return root;
}

static int save_bind_db(cJSON *arr) {
    FILE *fp = fopen(DEVICE_BIND_PATH, "w");
    if (!fp) return -1;
    char *str = cJSON_Print(arr);
    if (!str) { fclose(fp); return -1; }
    fputs(str, fp);
    fclose(fp);
    free(str);
    return 0;
}

static cJSON* find_bind(cJSON *arr, const char *username) {
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, arr) {
        cJSON *u = cJSON_GetObjectItem(item, "username");
        if (u && cJSON_IsString(u) && strcmp(u->valuestring, username) == 0)
            return item;
    }
    return NULL;
}

void device_bind_init(void) {
    FILE *fp = fopen(DEVICE_BIND_PATH, "r");
    if (!fp) {
        cJSON *arr = cJSON_CreateArray();
        save_bind_db(arr);
        cJSON_Delete(arr);
    } else {
        fclose(fp);
    }
}

int device_bind_save(const char *username, const char *mac, const char *hostname) {
    if (!username || !mac) return -1;
    cJSON *arr = load_bind_db();
    if (!arr) return -1;

    int count = device_bind_count_by_username(username);
    if (count >= 2) {
        cJSON_Delete(arr);
        return -2;
    }

    cJSON *existing = find_bind(arr, username);
    if (existing) {
        cJSON *m = cJSON_GetObjectItem(existing, "mac");
        if (m && cJSON_IsString(m) && strcmp(m->valuestring, mac) == 0) {
            cJSON_ReplaceItemInObject(existing, "hostname", cJSON_CreateString(hostname ? hostname : ""));
            cJSON_ReplaceItemInObject(existing, "bind_time", cJSON_CreateNumber((double)time(NULL)));
            int ret = save_bind_db(arr);
            cJSON_Delete(arr);
            return ret;
        }
    }

    if (count > 0) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "username", username);
        cJSON_AddStringToObject(item, "mac", mac);
        cJSON_AddStringToObject(item, "hostname", hostname ? hostname : "");
        cJSON_AddNumberToObject(item, "bind_time", (double)time(NULL));
        cJSON_AddItemToArray(arr, item);
    } else {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "username", username);
        cJSON_AddStringToObject(item, "mac", mac);
        cJSON_AddStringToObject(item, "hostname", hostname ? hostname : "");
        cJSON_AddNumberToObject(item, "bind_time", (double)time(NULL));
        cJSON_AddItemToArray(arr, item);
    }

    int ret = save_bind_db(arr);
    cJSON_Delete(arr);
    return ret;
}

int device_bind_find_by_username(const char *username, device_bind_t *out) {
    if (!username || !out) return -1;
    cJSON *arr = load_bind_db();
    if (!arr) return -1;
    cJSON *item = find_bind(arr, username);
    if (!item) { cJSON_Delete(arr); return -1; }

    cJSON *mac = cJSON_GetObjectItem(item, "mac");
    cJSON *hostname = cJSON_GetObjectItem(item, "hostname");
    cJSON *bind_time = cJSON_GetObjectItem(item, "bind_time");

    memset(out, 0, sizeof(device_bind_t));
    strncpy(out->username, username, sizeof(out->username) - 1);
    if (mac && cJSON_IsString(mac))
        strncpy(out->mac, mac->valuestring, sizeof(out->mac) - 1);
    if (hostname && cJSON_IsString(hostname))
        strncpy(out->hostname, hostname->valuestring, sizeof(out->hostname) - 1);
    if (bind_time && cJSON_IsNumber(bind_time))
        out->bind_time = (time_t)bind_time->valuedouble;

    cJSON_Delete(arr);
    return 0;
}

static cJSON* find_bind_by_mac(cJSON *arr, const char *mac) {
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, arr) {
        cJSON *m = cJSON_GetObjectItem(item, "mac");
        if (m && cJSON_IsString(m) && strcmp(m->valuestring, mac) == 0)
            return item;
    }
    return NULL;
}

static void json_to_bind(cJSON *item, device_bind_t *out) {
    cJSON *username = cJSON_GetObjectItem(item, "username");
    cJSON *mac = cJSON_GetObjectItem(item, "mac");
    cJSON *hostname = cJSON_GetObjectItem(item, "hostname");
    cJSON *bind_time = cJSON_GetObjectItem(item, "bind_time");

    memset(out, 0, sizeof(device_bind_t));
    if (username && cJSON_IsString(username))
        strncpy(out->username, username->valuestring, sizeof(out->username) - 1);
    if (mac && cJSON_IsString(mac))
        strncpy(out->mac, mac->valuestring, sizeof(out->mac) - 1);
    if (hostname && cJSON_IsString(hostname))
        strncpy(out->hostname, hostname->valuestring, sizeof(out->hostname) - 1);
    if (bind_time && cJSON_IsNumber(bind_time))
        out->bind_time = (time_t)bind_time->valuedouble;
}

int device_bind_list_all(device_bind_t *list, int max_count) {
    if (!list || max_count <= 0) return 0;
    cJSON *arr = load_bind_db();
    if (!arr) return 0;

    int count = 0;
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, arr) {
        if (count >= max_count) break;
        json_to_bind(item, &list[count]);
        count++;
    }
    cJSON_Delete(arr);
    return count;
}

int device_bind_is_mac_bound(const char *mac) {
    if (!mac) return 0;
    cJSON *arr = load_bind_db();
    if (!arr) return 0;
    int found = find_bind_by_mac(arr, mac) != NULL ? 1 : 0;
    cJSON_Delete(arr);
    return found;
}

int device_bind_find_user_by_mac(const char *mac, char *username_out, int out_size) {
    if (!mac || !username_out || out_size <= 0) return -1;
    cJSON *arr = load_bind_db();
    if (!arr) return -1;

    cJSON *item = find_bind_by_mac(arr, mac);
    if (!item) { cJSON_Delete(arr); return -1; }

    cJSON *u = cJSON_GetObjectItem(item, "username");
    int ret = -1;
    if (u && cJSON_IsString(u)) {
        strncpy(username_out, u->valuestring, out_size - 1);
        username_out[out_size - 1] = '\0';
        ret = 0;
    }
    cJSON_Delete(arr);
    return ret;
}

int device_bind_unbind(const char *username) {
    if (!username) return -1;
    cJSON *arr = load_bind_db();
    if (!arr) return -1;

    int removed = 0;
    int i = 0;
    while (i < cJSON_GetArraySize(arr)) {
        cJSON *item = cJSON_GetArrayItem(arr, i);
        cJSON *u = cJSON_GetObjectItem(item, "username");
        if (u && cJSON_IsString(u) && strcmp(u->valuestring, username) == 0) {
            cJSON_DeleteItemFromArray(arr, i);
            removed = 1;
        } else {
            i++;
        }
    }

    int ret = removed ? save_bind_db(arr) : -1;
    cJSON_Delete(arr);
    return ret;
}

int device_bind_count_by_username(const char *username) {
    if (!username) return 0;
    cJSON *arr = load_bind_db();
    if (!arr) return 0;

    int count = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        cJSON *u = cJSON_GetObjectItem(item, "username");
        if (u && cJSON_IsString(u) && strcmp(u->valuestring, username) == 0)
            count++;
    }
    cJSON_Delete(arr);
    return count;
}