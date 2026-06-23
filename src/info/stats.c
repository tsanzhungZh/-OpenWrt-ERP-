/**
 * @file stats.c
 * @brief 系统统计数据收集模块
 * 
 * 该模块负责定时收集系统运行状态统计数据，包括：
 * - 用户总数
 * - 设备总数
 * - 在线设备数
 * - 已绑定设备数
 * 
 * 采用独立线程定时采集（默认60秒间隔），通过互斥锁保证线程安全。
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>
#include "stats.h"
#include "account.h"
#include "device.h"
#include "device_timeline.h"
#include "traffic.h"

/** 统计数据采集间隔（秒） */
#define STATS_INTERVAL 60

/**
 * @brief 统计数据结构体
 * 
 * 存储系统运行状态的关键指标
 */
typedef struct {
    int user_count;      ///< 注册用户总数
    int device_online;   ///< 当前在线设备数
    int device_bound;    ///< 已绑定设备数
    int device_total;    ///< 扫描到的设备总数
    time_t last_update;  ///< 最后更新时间戳
} stats_data_t;

/** 全局统计数据（需加锁访问） */
static stats_data_t g_stats;
/** 全局统计数据互斥锁，保护 g_stats 的并发访问 */
static pthread_mutex_t g_stats_lock = PTHREAD_MUTEX_INITIALIZER;

/**
 * @brief 获取当前统计数据（线程安全）
 * 
 * @param out 输出参数，用于存储统计数据的指针
 */
void stats_get(stats_data_t *out) {
    pthread_mutex_lock(&g_stats_lock);
    *out = g_stats;
    pthread_mutex_unlock(&g_stats_lock);
}

/**
 * @brief 收集统计数据（内部函数）
 * 
 * 扫描设备列表、绑定信息和用户数，更新全局统计数据。
 * 此函数需在互斥锁保护下访问 g_stats。
 */
static void collect_stats(void) {
    stats_data_t data;
    memset(&data, 0, sizeof(data));
    time_t now = time(NULL);
    data.last_update = now;

    device_info_t devices[MAX_DEVICES];
    int total = device_scan_traffic(devices, MAX_DEVICES);
    data.device_total = total;

    for (int i = 0; i < total; i++) {
        if (devices[i].online) data.device_online++;
        int status;
        if (!devices[i].online) {
            status = DEVICE_STATUS_OFFLINE;
        } else if (devices[i].active_connections == -1 || devices[i].active_connections >= ACTIVE_THRESHOLD) {
            status = DEVICE_STATUS_ONLINE;
        } else {
            status = DEVICE_STATUS_IDLE;
        }
        device_timeline_tick(devices[i].mac, devices[i].hostname,
                             devices[i].ip, status, now);
    }

    dns_cache_refresh();
    traffic_audit_tick(devices, total);

    device_bind_t binds[MAX_BIND_DEVICES];
    int bind_count = device_bind_list_all(binds, MAX_BIND_DEVICES);
    data.device_bound = bind_count;

    data.user_count = user_get_count();

    pthread_mutex_lock(&g_stats_lock);
    g_stats = data;
    pthread_mutex_unlock(&g_stats_lock);

    printf("[stats] users=%d devices=%d online=%d bound=%d\n",
           data.user_count, data.device_total,
           data.device_online, data.device_bound);
}

/**
 * @brief 统计线程主循环（内部函数）
 * 
 * 线程启动后立即执行一次采集，之后每隔 STATS_INTERVAL 秒采集一次。
 * 
 * @param arg 线程参数（未使用）
 * @return NULL
 */
static void *stats_loop(void *arg) {
    (void)arg;  // 未使用参数
    printf("[stats] thread started\n");
    
    // 立即执行首次采集
    collect_stats();
    
    // 持续循环采集
    for (;;) {
        sleep(STATS_INTERVAL);
        collect_stats();
    }
    return NULL;
}

/**
 * @brief 启动统计线程
 * 
 * 创建一个分离线程，后台定时收集统计数据。
 * 线程创建后自动开始运行，无需手动管理生命周期。
 */
void stats_thread_start(void) {
    pthread_t tid;
    pthread_create(&tid, NULL, stats_loop, NULL);
    pthread_detach(tid);
}