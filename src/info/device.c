#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <strings.h>
#include "device.h"
#include "device_timeline.h"
#include "cJSON.h"

/* 从 DHCP 租约文件解析设备 */
static int parse_dhcp_leases(device_info_t *devices, int max_devices) {
    FILE *fp = fopen(DHCP_LEASES_PATH, "r");
    if (!fp) return 0;

    int count = 0;
    char line[256];

    while (fgets(line, sizeof(line), fp) && count < max_devices) {
        char mac[DEVICE_MAX_MAC] = {0};
        char ip[DEVICE_MAX_IP] = {0};
        char hostname[DEVICE_MAX_NAME] = {0};
        long long expiry;

        int parsed = sscanf(line, "%lld %17s %15s %63s",
                            &expiry, mac, ip, hostname);
        if (parsed < 3) continue;

        device_info_t *d = &devices[count];
        memset(d, 0, sizeof(device_info_t));

        strncpy(d->mac, mac, DEVICE_MAX_MAC - 1);
        strncpy(d->ip, ip, DEVICE_MAX_IP - 1);
        if (parsed >= 4 && hostname[0] != '*' && hostname[0] != ':') {
            strncpy(d->hostname, hostname, DEVICE_MAX_NAME - 1);
        } else {
            strncpy(d->hostname, "unknown", DEVICE_MAX_NAME - 1);
        }

        d->last_seen = (time_t)expiry;
        d->online = 0;

        count++;
    }

    fclose(fp);
    return count;
}

/* 判断是否是 LAN 侧接口（过滤掉 WAN 口上级设备） */
static int is_lan_interface(const char *iface) {
    if (!iface || iface[0] == '\0') return 0;
    if (strcmp(iface, "br-lan") == 0) return 1;
    if (strncmp(iface, "wlan", 4) == 0) return 1;
    if (strncmp(iface, "radio", 5) == 0) return 1;
    if (strcmp(iface, "lo") == 0) return 0;
    if (strstr(iface, ".1") || strstr(iface, ".2") || strstr(iface, ".3")) return 0;
    if (strstr(iface, "wan")) return 0;
    if (strstr(iface, "pppoe")) return 0;
    if (strncmp(iface, "eth", 3) == 0) return 0;
    return 0;
}

/* 从 ARP 表获取已连接设备的 MAC/IP/接口信息（仅 LAN 侧） */
static int merge_arp_table(device_info_t *devices, int *count, int max_devices) {
    FILE *fp = fopen(ARP_TABLE_PATH, "r");
    if (!fp) return 0;

    char line[256];
    int new_count = 0;

    while (fgets(line, sizeof(line), fp)) {
        char ip[DEVICE_MAX_IP] = {0};
        char mac[DEVICE_MAX_MAC] = {0};
        char iface[DEVICE_MAX_IFACE] = {0};
        int flags, hw_type;

        int parsed = sscanf(line, "%15s 0x%x 0x%x %17s %*s %15s",
                            ip, &hw_type, &flags, mac, iface);
        if (parsed < 5) continue;
        if (flags == 0) continue;
        if (!is_lan_interface(iface)) continue;

        int idx = device_find_by_mac(devices, *count, mac);
        if (idx >= 0) {
            devices[idx].online = 1;
            if (strlen(devices[idx].ip) == 0)
                strncpy(devices[idx].ip, ip, DEVICE_MAX_IP - 1);
            if (strlen(devices[idx].interface) == 0)
                strncpy(devices[idx].interface, iface, DEVICE_MAX_IFACE - 1);
            if (strstr(iface, "wlan") || strstr(iface, "radio"))
                devices[idx].is_wifi = 1;
        } else if (*count < max_devices) {
            device_info_t *d = &devices[*count];
            memset(d, 0, sizeof(device_info_t));
            strncpy(d->mac, mac, DEVICE_MAX_MAC - 1);
            strncpy(d->ip, ip, DEVICE_MAX_IP - 1);
            strncpy(d->interface, iface, DEVICE_MAX_IFACE - 1);
            d->online = 1;
            d->last_seen = time(NULL);
            if (strstr(iface, "wlan") || strstr(iface, "radio"))
                d->is_wifi = 1;
            strncpy(d->hostname, "unknown", DEVICE_MAX_NAME - 1);
            (*count)++;
            new_count++;
        }
    }

    fclose(fp);
    return new_count;
}

int device_scan_all(device_info_t *devices, int max_devices) {
    int count = parse_dhcp_leases(devices, max_devices);
    merge_arp_table(devices, &count, max_devices);
    return count;
}

int device_find_by_mac(device_info_t *devices, int count, const char *mac) {
    for (int i = 0; i < count; i++) {
        if (strcasecmp(devices[i].mac, mac) == 0)
            return i;
    }
    return -1;
}

char *device_list_to_json(device_info_t *devices, int count) {
    cJSON *arr = cJSON_CreateArray();
    if (!arr) return NULL;

    for (int i = 0; i < count; i++) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "mac", devices[i].mac);
        cJSON_AddStringToObject(item, "ip", devices[i].ip);
        cJSON_AddStringToObject(item, "hostname", devices[i].hostname);
        cJSON_AddStringToObject(item, "interface", devices[i].interface);
        cJSON_AddBoolToObject(item, "is_wifi", devices[i].is_wifi);
        cJSON_AddBoolToObject(item, "online", devices[i].online);
        cJSON_AddNumberToObject(item, "signal_dbm", devices[i].signal_dbm);
        cJSON_AddNumberToObject(item, "rx_bytes", (double)devices[i].rx_bytes);
        cJSON_AddNumberToObject(item, "tx_bytes", (double)devices[i].tx_bytes);
        cJSON_AddNumberToObject(item, "last_seen", devices[i].last_seen);
        cJSON_AddItemToArray(arr, item);
    }

    char *json = cJSON_Print(arr);
    cJSON_Delete(arr);
    return json;
}

/* ===== 设备状态追踪 ===== */

typedef struct {
    char mac[DEVICE_MAX_MAC];
    int  online;
} device_state_t;

static device_state_t g_prev_states[MAX_DEVICES];
static int g_prev_count = 0;

int device_scan_and_track(device_info_t *devices, int max, time_t ts) {
    int count = device_scan_all(devices, max);

    for (int i = 0; i < count; i++) {
        int found = 0;
        for (int j = 0; j < g_prev_count; j++) {
            if (strcasecmp(g_prev_states[j].mac, devices[i].mac) == 0) {
                found = 1;
                if (!g_prev_states[j].online && devices[i].online) {
                    printf("[device] ONLINE  %s  %s  %s\n",
                           devices[i].mac, devices[i].ip, devices[i].hostname);
                    device_timeline_record(devices[i].mac, devices[i].hostname,
                                           devices[i].ip, ts, 1);
                } else if (g_prev_states[j].online && !devices[i].online) {
                    printf("[device] OFFLINE %s  %s  %s\n",
                           devices[i].mac, devices[i].ip, devices[i].hostname);
                    device_timeline_record(devices[i].mac, devices[i].hostname,
                                           devices[i].ip, ts, 0);
                }
                g_prev_states[j].online = devices[i].online;
                break;
            }
        }
        if (!found) {
            if (g_prev_count < MAX_DEVICES) {
                strncpy(g_prev_states[g_prev_count].mac, devices[i].mac,
                        DEVICE_MAX_MAC - 1);
                g_prev_states[g_prev_count].online = devices[i].online;
                g_prev_count++;
            }
            if (devices[i].online) {
                printf("[device] ONLINE  %s  %s  %s\n",
                       devices[i].mac, devices[i].ip, devices[i].hostname);
                device_timeline_record(devices[i].mac, devices[i].hostname,
                                       devices[i].ip, ts, 1);
            }
        }
    }

    for (int j = 0; j < g_prev_count; j++) {
        if (!g_prev_states[j].online) continue;
        int still_present = 0;
        for (int i = 0; i < count; i++) {
            if (strcasecmp(g_prev_states[j].mac, devices[i].mac) == 0) {
                still_present = 1;
                break;
            }
        }
        if (!still_present) {
            printf("[device] OFFLINE %s\n", g_prev_states[j].mac);
            device_timeline_record(g_prev_states[j].mac, "", "", ts, 0);
            g_prev_states[j].online = 0;
        }
    }

    return count;
}