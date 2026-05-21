#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "device_timeline.h"
#include "cJSON.h"

/* 旧审计数据库路径（仅回填使用） */
#define OLD_AUDIT_DB_PATH "/etc/app_data/device_audit.db"

/* 周记录窗口：只保留最近7天 */
#define WEEKLY_RETENTION_DAYS 7

/* 获取日期字符串 YYYY-MM-DD */
static void get_date_str(time_t ts, char *buf, size_t size) {
    struct tm *tm = localtime(&ts);
    strftime(buf, size, "%Y-%m-%d", tm);
}

/* 计算 N 天前的日期字符串 */
static void get_date_str_n_days_ago(int n, char *buf, size_t size) {
    time_t now = time(NULL);
    time_t past = now - (time_t)n * 86400;
    get_date_str(past, buf, size);
}

/* 加载JSON数组文件，失败时返回空数组 */
static cJSON* load_db(const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) return cJSON_CreateArray();

    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (len <= 0) {
        fclose(fp);
        return cJSON_CreateArray();
    }

    char *buf = (char*)malloc(len + 1);
    if (!buf) {
        fclose(fp);
        return cJSON_CreateArray();
    }

    size_t rl = fread(buf, 1, len, fp);
    buf[rl] = '\0';
    fclose(fp);

    cJSON *root = cJSON_Parse(buf);
    free(buf);

    if (!root || !cJSON_IsArray(root)) {
        if (root) cJSON_Delete(root);
        return cJSON_CreateArray();
    }

    return root;
}

/* 保存JSON数组到文件 */
static int save_db(cJSON *arr, const char *path) {
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;

    char *str = cJSON_Print(arr);
    if (!str) {
        fclose(fp);
        return -1;
    }

    fputs(str, fp);
    fclose(fp);
    free(str);
    return 0;
}

/* 在数组中查找匹配 MAC + date 的记录下标 */
static int find_record(cJSON *arr, const char *mac, const char *date) {
    int idx = 0;
    cJSON *item = NULL;

    cJSON_ArrayForEach(item, arr) {
        cJSON *m = cJSON_GetObjectItem(item, "mac");
        cJSON *d = cJSON_GetObjectItem(item, "date");

        if (m && cJSON_IsString(m) && d && cJSON_IsString(d) &&
            strcmp(m->valuestring, mac) == 0 &&
            strcmp(d->valuestring, date) == 0) {
            return idx;
        }
        idx++;
    }

    return -1;
}

/*
 * 从数组中删除日期早于 N 天前的所有记录
 * 返回删除的记录数
 */
static int purge_before(cJSON *arr, int days_ago) {
    char cutoff[16];
    get_date_str_n_days_ago(days_ago, cutoff, sizeof(cutoff));

    int removed = 0;
    int i = 0;
    while (i < cJSON_GetArraySize(arr)) {
        cJSON *item = cJSON_GetArrayItem(arr, i);
        cJSON *d = cJSON_GetObjectItem(item, "date");
        if (d && cJSON_IsString(d) && strcmp(d->valuestring, cutoff) < 0) {
            cJSON_DeleteItemFromArray(arr, i);
            removed++;
        } else {
            i++;
        }
    }

    return removed;
}

/*
 * 向指定数据库文件追加一个上下线事件
 * path:     数据库文件路径
 * mac/hostname/ip: 设备信息
 * ts:       事件时间戳
 * type:     事件类型（0=上线, 1=下线）
 * retention: 0=永久保留, >0=只保留最近N天
 */
static void append_event(const char *path,
                         const char *mac, const char *hostname,
                         const char *ip, time_t ts, int type,
                         int retention) {
    cJSON *arr = load_db(path);
    if (!arr) return;

    char date_str[16];
    get_date_str(ts, date_str, sizeof(date_str));

    int idx = find_record(arr, mac, date_str);
    cJSON *record;

    if (idx >= 0) {
        record = cJSON_GetArrayItem(arr, idx);
    } else {
        record = cJSON_CreateObject();
        cJSON_AddStringToObject(record, "mac", mac);
        cJSON_AddStringToObject(record, "hostname",
                                hostname ? hostname : "");
        cJSON_AddStringToObject(record, "ip", ip ? ip : "");
        cJSON_AddStringToObject(record, "date", date_str);
        cJSON_AddItemToArray(arr, record);
    }

    if (hostname && hostname[0]) {
        cJSON_ReplaceItemInObject(record, "hostname",
                                  cJSON_CreateString(hostname));
    }
    if (ip && ip[0]) {
        cJSON_ReplaceItemInObject(record, "ip",
                                  cJSON_CreateString(ip));
    }

    cJSON *events = cJSON_GetObjectItem(record, "events");
    if (!events) {
        events = cJSON_CreateArray();
        cJSON_AddItemToObject(record, "events", events);
    }

    cJSON *event = cJSON_CreateObject();
    cJSON_AddNumberToObject(event, "ts", (double)ts);
    cJSON_AddNumberToObject(event, "type", type);
    cJSON_AddItemToArray(events, event);

    int event_count = cJSON_GetArraySize(events);
    while (event_count > MAX_TIMELINE_EVENTS) {
        cJSON_DeleteItemFromArray(events, 0);
        event_count--;
    }

    if (retention > 0) {
        int purged = purge_before(arr, retention);
        if (purged > 0) {
            printf("[timeline] purged %d record(s) older than %d days from %s\n",
                   purged, retention, path);
        }
    }

    save_db(arr, path);
    cJSON_Delete(arr);
}

void device_timeline_init(void) {
    FILE *fp;

    fp = fopen(TIMELINE_DAILY_PATH, "r");
    if (!fp) {
        cJSON *arr = cJSON_CreateArray();
        save_db(arr, TIMELINE_DAILY_PATH);
        cJSON_Delete(arr);
    } else {
        fclose(fp);
    }

    fp = fopen(TIMELINE_WEEKLY_PATH, "r");
    if (!fp) {
        cJSON *arr = cJSON_CreateArray();
        save_db(arr, TIMELINE_WEEKLY_PATH);
        cJSON_Delete(arr);
    } else {
        fclose(fp);
    }

    printf("[timeline] initialized: daily=%s weekly=%s\n",
           TIMELINE_DAILY_PATH, TIMELINE_WEEKLY_PATH);
}

void device_timeline_record(const char *mac, const char *hostname,
                            const char *ip, time_t ts, int is_online) {
    if (!mac || mac[0] == '\0') return;

    int type = is_online ? 0 : 1;

    append_event(TIMELINE_DAILY_PATH,  mac, hostname, ip, ts, type, 0);
    append_event(TIMELINE_WEEKLY_PATH, mac, hostname, ip, ts, type,
                 WEEKLY_RETENTION_DAYS);
}

char* device_timeline_query_daily(const char *mac, int max_days) {
    if (!mac || mac[0] == '\0') return NULL;

    cJSON *arr = load_db(TIMELINE_DAILY_PATH);
    if (!arr) {
        char *empty = (char*)malloc(3);
        if (empty) {
            empty[0] = '[';
            empty[1] = ']';
            empty[2] = '\0';
        }
        return empty;
    }

    cJSON *result = cJSON_CreateArray();
    char cutoff[16];

    if (max_days > 0) {
        time_t now = time(NULL);
        time_t past = now - (time_t)(max_days - 1) * 86400;
        get_date_str(past, cutoff, sizeof(cutoff));
    }

    cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        cJSON *m = cJSON_GetObjectItem(item, "mac");
        cJSON *d = cJSON_GetObjectItem(item, "date");

        if (!m || !cJSON_IsString(m) || !d || !cJSON_IsString(d)) continue;
        if (strcmp(m->valuestring, mac) != 0) continue;
        if (max_days > 0 && strcmp(d->valuestring, cutoff) < 0) continue;

        cJSON *copy = cJSON_Duplicate(item, 1);
        cJSON_AddItemToArray(result, copy);
    }

    char *json = cJSON_Print(result);
    cJSON_Delete(result);
    cJSON_Delete(arr);
    return json;
}

void device_timeline_backfill(void) {
    FILE *fp = fopen(TIMELINE_DAILY_PATH, "r");
    if (!fp) return;

    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    char *buf = (char*)malloc(len + 1);
    if (!buf) { fclose(fp); return; }
    size_t rl = fread(buf, 1, len, fp);
    buf[rl] = '\0';
    fclose(fp);

    cJSON *existing = cJSON_Parse(buf);
    free(buf);

    int needs_backfill = 0;
    if (!existing || !cJSON_IsArray(existing)) {
        needs_backfill = 1;
    } else if (cJSON_GetArraySize(existing) == 0) {
        needs_backfill = 1;
    }
    if (existing) cJSON_Delete(existing);

    if (!needs_backfill) return;

    printf("[timeline] backfill: reading audit history...\n");

    fp = fopen(OLD_AUDIT_DB_PATH, "r");
    if (!fp) {
        printf("[timeline] backfill: no audit db found\n");
        return;
    }

    fseek(fp, 0, SEEK_END);
    len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len <= 0) { fclose(fp); return; }

    buf = (char*)malloc(len + 1);
    if (!buf) { fclose(fp); return; }
    rl = fread(buf, 1, len, fp);
    buf[rl] = '\0';
    fclose(fp);

    cJSON *audit_arr = cJSON_Parse(buf);
    free(buf);

    if (!audit_arr || !cJSON_IsArray(audit_arr)) {
        if (audit_arr) cJSON_Delete(audit_arr);
        return;
    }

    int backfill_count = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, audit_arr) {
        cJSON *m   = cJSON_GetObjectItem(item, "mac");
        cJSON *ip  = cJSON_GetObjectItem(item, "ip");
        cJSON *h   = cJSON_GetObjectItem(item, "hostname");
        cJSON *ot  = cJSON_GetObjectItem(item, "online_time");
        cJSON *oft = cJSON_GetObjectItem(item, "offline_time");

        if (!m || !cJSON_IsString(m) || !ot || !cJSON_IsNumber(ot)) continue;
        if (ot->valuedouble <= 0) continue;

        const char *mac   = m->valuestring;
        const char *host  = h && cJSON_IsString(h) ? h->valuestring : "";
        const char *ipstr = ip && cJSON_IsString(ip) ? ip->valuestring : "";
        time_t online_ts  = (time_t)ot->valuedouble;

        device_timeline_record(mac, host, ipstr, online_ts, 1);
        backfill_count++;

        if (oft && cJSON_IsNumber(oft) && oft->valuedouble > 0) {
            time_t offline_ts = (time_t)oft->valuedouble;
            device_timeline_record(mac, host, ipstr, offline_ts, 0);
            backfill_count++;
        }
    }

    cJSON_Delete(audit_arr);
    printf("[timeline] backfill: wrote %d events\n", backfill_count);
}