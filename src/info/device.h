#ifndef DEVICE_H
#define DEVICE_H

#include <time.h>

#define DEVICE_MAX_MAC   18
#define DEVICE_MAX_IP    16
#define DEVICE_MAX_NAME  64
#define DEVICE_MAX_IFACE 16
#define MAX_DEVICES      64

/* DHCP 租约文件路径 */
#define DHCP_LEASES_PATH  "/tmp/dhcp.leases"
#define ARP_TABLE_PATH    "/proc/net/arp"
#define NET_DEV_PATH      "/proc/net/dev"
#define NET_WIRELESS_PATH "/proc/net/wireless"

typedef struct {
    char mac[DEVICE_MAX_MAC];
    char ip[DEVICE_MAX_IP];
    char hostname[DEVICE_MAX_NAME];
    char interface[DEVICE_MAX_IFACE];
    unsigned long long rx_bytes;
    unsigned long long tx_bytes;
    int signal_dbm;
    int is_wifi;
    int online;
    time_t last_seen;
} device_info_t;

/* 扫描所有已连接设备，返回找到的设备数量 */
int device_scan_all(device_info_t *devices, int max_devices);

/*
 * 扫描设备并追踪状态变化
 * 内部维护上一次扫描的快照，自动对比设备上下线状态变化，
 * 当设备从离线→在线或在线→离线时，自动调用 device_timeline_record() 记录时间线。
 * devices:   输出参数，当前扫描到的设备列表
 * max:       最多设备数
 * ts:        当前时间戳（用于标记事件发生时间）
 * 返回:      扫描到的设备数
 */
int device_scan_and_track(device_info_t *devices, int max, time_t ts);

/* 将设备列表转为 JSON 字符串（需 free） */
char *device_list_to_json(device_info_t *devices, int count);

/* 根据 MAC 查找设备，返回下标或 -1 */
int device_find_by_mac(device_info_t *devices, int count, const char *mac);


/* ===== device_bind 部分：设备绑定管理 ===== */

#define DEVICE_BIND_PATH  "/etc/app_data/device_bind.db"
#define MAX_BIND_DEVICES  64

typedef struct {
    char username[64];
    char mac[18];
    char hostname[64];
    time_t bind_time;
} device_bind_t;

/* 初始化设备绑定管理 */
void device_bind_init(void);
/* 保存设备绑定信息 */
int  device_bind_save(const char *username, const char *mac, const char *hostname);
/* 根据用户名查找绑定信息 */
int  device_bind_find_by_username(const char *username, device_bind_t *out);
/* 列出所有绑定信息 */
int  device_bind_list_all(device_bind_t *list, int max_count);
/* 检查 MAC 是否已绑定 */
int  device_bind_is_mac_bound(const char *mac);
/* 根据 MAC 查找绑定的用户名 */
int  device_bind_find_user_by_mac(const char *mac, char *username_out, int out_size);
/* 解绑设备 */
int  device_bind_unbind(const char *username);

#endif