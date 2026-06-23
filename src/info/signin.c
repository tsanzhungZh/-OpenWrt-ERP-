#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "signin.h"
#include "device.h"
#include "device_timeline.h"
#include "cJSON.h"

#define SIGNIN_MAX_DEVICES 16

/* ===== 签到数据库操作 ===== */

static cJSON* load_signin_db(void) {
    FILE *fp = fopen(SIGNIN_DB_PATH, "r");
    if (!fp) return cJSON_CreateArray();
    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len <= 0) { fclose(fp); return cJSON_CreateArray(); }
    char *buf = (char*)malloc(len + 1);
    if (!buf) { fclose(fp); return cJSON_CreateArray(); }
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

static int save_signin_db(cJSON *arr) {
    FILE *fp = fopen(SIGNIN_DB_PATH, "w");
    if (!fp) return -1;
    char *str = cJSON_Print(arr);
    if (!str) { fclose(fp); return -1; }
    fputs(str, fp);
    fclose(fp);
    free(str);
    return 0;
}

static cJSON* find_user_record(cJSON *arr, const char *username) {
    cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        cJSON *u = cJSON_GetObjectItem(item, "username");
        if (u && cJSON_IsString(u) && strcmp(u->valuestring, username) == 0)
            return item;
    }
    return NULL;
}

static void get_date_str(time_t ts, char *buf, size_t size) {
    struct tm *tm = localtime(&ts);
    strftime(buf, size, "%Y-%m-%d", tm);
}

/* ===== 在线时长计算 ===== */

long long calc_device_online_today(const char *mac) {
    if (!mac || !mac[0]) return 0;

    char today[16];
    get_date_str(time(NULL), today, sizeof(today));

    FILE *fp = fopen(TIMELINE_DAILY_PATH, "r");
    if (!fp) return 0;
    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len <= 0) { fclose(fp); return 0; }
    char *buf = (char*)malloc(len + 1);
    if (!buf) { fclose(fp); return 0; }
    size_t rl = fread(buf, 1, len, fp);
    buf[rl] = '\0';
    fclose(fp);

    cJSON *arr = cJSON_Parse(buf);
    free(buf);
    if (!arr || !cJSON_IsArray(arr)) {
        if (arr) cJSON_Delete(arr);
        return 0;
    }

    long long total_seconds = 0;
    time_t now = time(NULL);

    cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        cJSON *m = cJSON_GetObjectItem(item, "mac");
        cJSON *d = cJSON_GetObjectItem(item, "date");
        if (!m || !cJSON_IsString(m) || !d || !cJSON_IsString(d))
            continue;
        if (strcmp(m->valuestring, mac) != 0) continue;
        if (strcmp(d->valuestring, today) != 0) continue;

        cJSON *periods = cJSON_GetObjectItem(item, "periods");
        if (!periods || !cJSON_IsArray(periods)) break;

        int pcount = cJSON_GetArraySize(periods);
        for (int i = 0; i < pcount; i++) {
            cJSON *p = cJSON_GetArrayItem(periods, i);
            cJSON *st = cJSON_GetObjectItem(p, "status");
            cJSON *start = cJSON_GetObjectItem(p, "start");
            cJSON *end = cJSON_GetObjectItem(p, "end");

            if (!st || !cJSON_IsNumber(st)) continue;
            if (st->valuedouble != DEVICE_STATUS_ONLINE) continue;
            if (!start || !cJSON_IsNumber(start)) continue;

            time_t s = (time_t)start->valuedouble;
            time_t e = (end && cJSON_IsNumber(end) && end->valuedouble > 0)
                        ? (time_t)end->valuedouble : now;

            if (e > s) total_seconds += (e - s);
        }
        break;
    }

    cJSON_Delete(arr);
    return total_seconds;
}

void signin_init(void) {
    FILE *fp = fopen(SIGNIN_DB_PATH, "r");
    if (!fp) {
        cJSON *arr = cJSON_CreateArray();
        save_signin_db(arr);
        cJSON_Delete(arr);
    } else {
        fclose(fp);
    }
}

int signin_is_done_today(const char *username) {
    if (!username) return 0;
    cJSON *arr = load_signin_db();
    cJSON *user = find_user_record(arr, username);
    if (!user) { cJSON_Delete(arr); return 0; }

    char today[16];
    get_date_str(time(NULL), today, sizeof(today));

    cJSON *records = cJSON_GetObjectItem(user, "records");
    if (records && cJSON_IsArray(records)) {
        cJSON *r;
        cJSON_ArrayForEach(r, records) {
            cJSON *d = cJSON_GetObjectItem(r, "date");
            if (d && cJSON_IsString(d) && strcmp(d->valuestring, today) == 0) {
                cJSON_Delete(arr);
                return 1;
            }
        }
    }

    cJSON_Delete(arr);
    return 0;
}

long long signin_calc_online_today(const char *username,
                                    char macs[][64], int *mac_count,
                                    long long *durations_out, int max_devs) {
    if (!username) return 0;

    device_bind_t binds[MAX_BIND_DEVICES];
    int bind_count = device_bind_list_all(binds, MAX_BIND_DEVICES);

    long long total = 0;
    int count = 0;
    for (int i = 0; i < bind_count; i++) {
        if (strcmp(binds[i].username, username) != 0) continue;
        if (count >= max_devs) break;
        if (macs) {
            strncpy(macs[count], binds[i].mac, 63);
            macs[count][63] = '\0';
        }
        long long online = calc_device_online_today(binds[i].mac);
        if (durations_out) durations_out[count] = online;
        total += online;
        count++;
    }

    if (mac_count) *mac_count = count;
    return total;
}

void signin_check_condition(const char *username,
                            int *can_signin, char *msg, int msg_size,
                            int *bind_count,
                            long long *total_online,
                            long long *max_single) {
    *can_signin = 0;
    if (bind_count) *bind_count = 0;
    if (total_online) *total_online = 0;
    if (max_single) *max_single = 0;

    if (!username) {
        if (msg) snprintf(msg, msg_size, "未登录");
        return;
    }

    device_bind_t binds[MAX_BIND_DEVICES];
    int cnt = device_bind_list_all(binds, MAX_BIND_DEVICES);

    int user_bind_count = 0;
    char user_macs[SIGNIN_MAX_DEVICES][64];
    for (int i = 0; i < cnt; i++) {
        if (strcmp(binds[i].username, username) == 0)
            strncpy(user_macs[user_bind_count++], binds[i].mac, 63);
    }

    if (bind_count) *bind_count = user_bind_count;

    if (user_bind_count == 0) {
        if (msg) snprintf(msg, msg_size, "未绑定设备，无法签到");
        return;
    }

    long long total = 0;
    long long single_max = 0;

    for (int i = 0; i < user_bind_count; i++) {
        long long online = calc_device_online_today(user_macs[i]);
        total += online;
        if (online > single_max) single_max = online;
    }

    if (total_online) *total_online = total;
    if (max_single) *max_single = single_max;

    /* 判断条件 */
    if (user_bind_count >= 2) {
        if (total >= SIGNIN_REQUIRE_TOTAL || single_max >= SIGNIN_REQUIRE_SINGLE) {
            *can_signin = 1;
            if (msg) snprintf(msg, msg_size, "满足条件");
        } else {
            if (msg) snprintf(msg, msg_size,
                "需绑定设备总在线≥16h 或 任一设备≥8h (当前总%.1fh/最大%.1fh)",
                total / 3600.0, single_max / 3600.0);
        }
    } else {
        if (single_max >= SIGNIN_REQUIRE_SINGLE) {
            *can_signin = 1;
            if (msg) snprintf(msg, msg_size, "满足条件");
        } else {
            if (msg) snprintf(msg, msg_size,
                "需设备在线≥8h (当前%.1fh)", single_max / 3600.0);
        }
    }
}

int signin_do(const char *username) {
    if (!username) return -1;

    if (signin_is_done_today(username)) return -1;

    int can_signin = 0;
    signin_check_condition(username, &can_signin, NULL, 0, NULL, NULL, NULL);
    if (!can_signin) return -1;

    cJSON *arr = load_signin_db();
    cJSON *user = find_user_record(arr, username);

    if (!user) {
        user = cJSON_CreateObject();
        cJSON_AddStringToObject(user, "username", username);
        cJSON_AddItemToArray(arr, user);
    }

    cJSON *records = cJSON_GetObjectItem(user, "records");
    if (!records) {
        records = cJSON_CreateArray();
        cJSON_AddItemToObject(user, "records", records);
    }

    char today[16];
    get_date_str(time(NULL), today, sizeof(today));

    cJSON *record = cJSON_CreateObject();
    cJSON_AddStringToObject(record, "date", today);
    cJSON_AddNumberToObject(record, "time", (double)time(NULL));
    cJSON_AddItemToArray(records, record);

    int ret = save_signin_db(arr);
    cJSON_Delete(arr);
    return ret;
}

int signin_month_count(const char *username) {
    if (!username) return 0;
    cJSON *arr = load_signin_db();
    cJSON *user = find_user_record(arr, username);
    if (!user) { cJSON_Delete(arr); return 0; }

    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    int this_year = tm->tm_year + 1900;
    int this_mon = tm->tm_mon + 1;

    char prefix[8];
    snprintf(prefix, sizeof(prefix), "%04d-%02d", this_year, this_mon);

    int count = 0;
    cJSON *records = cJSON_GetObjectItem(user, "records");
    if (records && cJSON_IsArray(records)) {
        cJSON *r;
        cJSON_ArrayForEach(r, records) {
            cJSON *d = cJSON_GetObjectItem(r, "date");
            if (d && cJSON_IsString(d) && strncmp(d->valuestring, prefix, 7) == 0)
                count++;
        }
    }

    cJSON_Delete(arr);
    return count;
}

int signin_consecutive_days(const char *username) {
    if (!username) return 0;
    cJSON *arr = load_signin_db();
    cJSON *user = find_user_record(arr, username);
    if (!user) { cJSON_Delete(arr); return 0; }

    cJSON *records = cJSON_GetObjectItem(user, "records");
    if (!records || !cJSON_IsArray(records)) { cJSON_Delete(arr); return 0; }

    int total_days = cJSON_GetArraySize(records);
    if (total_days == 0) { cJSON_Delete(arr); return 0; }

    char *dates[366];
    int date_count = 0;
    cJSON *r;
    cJSON_ArrayForEach(r, records) {
        cJSON *d = cJSON_GetObjectItem(r, "date");
        if (d && cJSON_IsString(d) && date_count < 366) {
            dates[date_count] = d->valuestring;
            date_count++;
        }
    }

    if (date_count == 0) { cJSON_Delete(arr); return 0; }

    for (int i = 0; i < date_count - 1; i++) {
        for (int j = 0; j < date_count - 1 - i; j++) {
            if (strcmp(dates[j], dates[j + 1]) < 0) {
                char *tmp = dates[j];
                dates[j] = dates[j + 1];
                dates[j + 1] = tmp;
            }
        }
    }

    char today[16];
    get_date_str(time(NULL), today, sizeof(today));

    int consecutive = 0;
    if (strcmp(dates[0], today) != 0) {
        time_t now_ts = time(NULL);
        struct tm yesterday_tm = *localtime(&now_ts);
        yesterday_tm.tm_mday -= 1;
        mktime(&yesterday_tm);
        char yesterday[16];
        strftime(yesterday, sizeof(yesterday), "%Y-%m-%d", &yesterday_tm);
        if (strcmp(dates[0], yesterday) != 0) {
            cJSON_Delete(arr);
            return 0;
        }
    }

    for (int i = 0; i < date_count; i++) {
        if (i == 0) {
            consecutive = 1;
            continue;
        }

        struct tm prev_tm = {0};
        sscanf(dates[i - 1], "%d-%d-%d", &prev_tm.tm_year, &prev_tm.tm_mon, &prev_tm.tm_mday);
        prev_tm.tm_year -= 1900;
        prev_tm.tm_mon -= 1;
        prev_tm.tm_mday -= 1;
        mktime(&prev_tm);
        char prev_date[16];
        strftime(prev_date, sizeof(prev_date), "%Y-%m-%d", &prev_tm);

        if (strcmp(dates[i], prev_date) == 0) {
            consecutive++;
        } else {
            break;
        }
    }

    cJSON_Delete(arr);
    return consecutive;
}

char* signin_month_dates_json(const char *username) {
    if (!username) return NULL;
    cJSON *arr = load_signin_db();
    cJSON *user = find_user_record(arr, username);
    if (!user) { cJSON_Delete(arr); return NULL; }

    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    char prefix[8];
    snprintf(prefix, sizeof(prefix), "%04d-%02d", tm->tm_year + 1900, tm->tm_mon + 1);

    cJSON *result = cJSON_CreateArray();
    cJSON *records = cJSON_GetObjectItem(user, "records");
    if (records && cJSON_IsArray(records)) {
        cJSON *r;
        cJSON_ArrayForEach(r, records) {
            cJSON *d = cJSON_GetObjectItem(r, "date");
            if (d && cJSON_IsString(d) && strncmp(d->valuestring, prefix, 7) == 0) {
                cJSON_AddItemToArray(result, cJSON_Duplicate(r, 1));
            }
        }
    }

    char *json = cJSON_Print(result);
    cJSON_Delete(result);
    cJSON_Delete(arr);
    return json;
}