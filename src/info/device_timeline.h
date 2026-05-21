#ifndef DEVICE_TIMELINE_H
#define DEVICE_TIMELINE_H

#include <time.h>

#define TIMELINE_DAILY_PATH   "/etc/app_data/device_daily.db"
#define TIMELINE_WEEKLY_PATH  "/etc/app_data/device_weekly.db"
#define MAX_TIMELINE_EVENTS   512

/* 初始化时间线数据库文件 */
void device_timeline_init(void);

/*
 * 记录设备上下线事件到每日和每周时间线
 * mac:      设备MAC地址
 * hostname: 设备主机名
 * ip:       设备IP地址
 * ts:       事件发生的时间戳
 * is_online: 1=上线, 0=下线
 */
void device_timeline_record(const char *mac, const char *hostname,
                            const char *ip, time_t ts, int is_online);

/*
 * 查询指定 MAC 的每日时间线数据
 * mac:      设备MAC地址
 * max_days: 返回最近多少天的数据（<=0 返回全部）
 * 返回: JSON 字符串（调用者需 free），失败返回 NULL
 */
char* device_timeline_query_daily(const char *mac, int max_days);

#endif