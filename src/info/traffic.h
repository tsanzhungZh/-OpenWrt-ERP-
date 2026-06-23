#ifndef TRAFFIC_H
#define TRAFFIC_H

#include <time.h>
#include "device.h"

#define TRAFFIC_MAX_DESTS     128
#define TRAFFIC_AUDIT_DIR     "/etc/app_data/traffic_audit"
#define TRAFFIC_AUDIT_MAX     720
#define DNS_CACHE_SIZE        1024
#define DNSMASQ_LOG_PATH      "/tmp/dnsmasq.log"

typedef struct {
    char dest_ip[64];
    int dest_port;
    char protocol[8];
    unsigned long long bytes_up;
    unsigned long long bytes_down;
    unsigned long long packets_up;
    unsigned long long packets_down;
    int connection_count;
} traffic_dest_t;

/* 实时：扫描单个设备当前流量去向 */
int traffic_scan_device(const char *ip, traffic_dest_t *dests, int max_dests);

/* 审计：初始化审计目录 */
void traffic_audit_init(void);

/*
 * 审计：给所有设备拍一张流量快照并持久化。
 * 每 60s 在 stats 线程中调用一次。
 */
void traffic_audit_tick(device_info_t *devices, int count);

/*
 * 审计：查询设备历史流量快照
 * mac:   设备 MAC
 * since: Unix 时间戳，只返回 >= since 的记录。传 0 返回全部。
 * 返回 JSON 字符串（调用者需 free），失败返回 NULL
 */
char* traffic_audit_query(const char *mac, time_t since);

/* DNS 缓存：从 dnsmasq 日志中刷新 IP→域名映射 */
void dns_cache_refresh(void);

/* DNS 缓存：根据 IP 查找域名，未找到返回 NULL */
const char* dns_cache_lookup(const char *ip);

/* 导出完整 DNS 缓存为 JSON（需 free） */
char* dns_cache_export_json(void);

#endif