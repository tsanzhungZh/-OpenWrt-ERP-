#ifndef DEVICE_TIMELINE_H
#define DEVICE_TIMELINE_H

#include <time.h>

#define TIMELINE_DAILY_PATH   "/etc/app_data/device_daily.db"
#define TIMELINE_WEEKLY_PATH  "/etc/app_data/device_weekly.db"
#define MAX_PERIODS           1024

#define DEVICE_STATUS_OFFLINE 0
#define DEVICE_STATUS_IDLE    1
#define DEVICE_STATUS_ONLINE  2

/* 初始化时间线数据库文件 */
void device_timeline_init(void);

/*
 * 每60秒调用一次，记录设备当前时刻的状态。
 * 通过合并相邻同状态时间段，实现紧凑存储。
 * mac:      设备MAC地址
 * hostname: 设备主机名
 * ip:       设备IP地址
 * status:   设备状态 (DEVICE_STATUS_OFFLINE=0, DEVICE_STATUS_IDLE=1, DEVICE_STATUS_ONLINE=2)
 * ts:       当前时间戳
 */
void device_timeline_tick(const char *mac, const char *hostname,
                          const char *ip, int status, time_t ts); 

/*
 * 查询指定MAC的每日时间线数据
 * mac:      设备MAC地址
 * max_days: 最近多少天
 * 返回: JSON字符串（调用者需free），失败返回NULL
 */
char* device_timeline_query_daily(const char *mac, int max_days);



#endif