#ifndef SIGNIN_H
#define SIGNIN_H

#include <time.h>

#define SIGNIN_DB_PATH  "/etc/app_data/signin.db"

/* 签到条件（秒） */
#define SIGNIN_REQUIRE_SINGLE  (8 * 3600)     
#define SIGNIN_REQUIRE_TOTAL   (16 * 3600)     

/* 初始化签到数据库 */
void signin_init(void);

/*
 * 计算单个设备今天的在线时长（秒）
 * 供 API 层直接调用获取各设备详情
 */
long long calc_device_online_today(const char *mac);

/*
 * 查询用户今天是否已签到
 * 返回 1 已签到，0 未签到
 */
int signin_is_done_today(const char *username);

/*
 * 计算用户绑定的所有设备今天的累计在线时长（秒）
 * devices_out: 各设备详情数组，可为 NULL
 * count_out: 设备数量
 * 返回总的在线秒数
 */
long long signin_calc_online_today(const char *username,
                                    char macs[][64], int *mac_count,
                                    long long *durations_out, int max_devs);

/*
 * 判断用户是否满足签到条件
 * can_signin: 1=可以签到，0=不可以
 * msg: 原因描述
 * bind_count: 绑定设备数
 * total_online: 总在线时长
 * max_single: 最长的单个设备时长
 */
void signin_check_condition(const char *username,
                            int *can_signin, char *msg, int msg_size,
                            int *bind_count,
                            long long *total_online,
                            long long *max_single);

/*
 * 执行签到
 * 返回 0 成功，-1 失败（已签到或条件不满足）
 */
int signin_do(const char *username);

/*
 * 获取本月签到天数
 */
int signin_month_count(const char *username);

/*
 * 获取连续签到天数
 */
int signin_consecutive_days(const char *username);

/*
 * 获取当月所有签到日期（JSON 字符串数组，需 free）
 */
char* signin_month_dates_json(const char *username);

#endif