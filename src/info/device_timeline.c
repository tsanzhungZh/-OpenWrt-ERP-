#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <strings.h>
#include "device_timeline.h"
#include "cJSON.h"

#define OLD_AUDIT_DB_PATH "/etc/app_data/device_audit.db"
#define WEEKLY_RETENTION_DAYS 7

static void get_date_str(time_t ts, char *buf, size_t size) {
    struct tm *tm = localtime(&ts);
    strftime(buf, size, "%Y-%m-%d", tm);
}

static void get_date_str_n_days_ago(int n, char *buf, size_t size) {
    time_t now = time(NULL);
    time_t past = now - (time_t)n * 86400;
    get_date_str(past, buf, size);
}

static cJSON* load_db(const char *path) {
    FILE *fp = fopen(path, "r");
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

static int save_db(cJSON *arr, const char *path) {
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;
    char *str = cJSON_Print(arr);
    if (!str) { fclose(fp); return -1; }
    fputs(str, fp);
    fclose(fp);
    free(str);
    return 0;
}

static int find_record(cJSON *arr, const char *mac, const char *date) {
    int idx = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        cJSON *m = cJSON_GetObjectItem(item, "mac");
        cJSON *d = cJSON_GetObjectItem(item, "date");
        if (m && cJSON_IsString(m) && d && cJSON_IsString(d) &&
            strcmp(m->valuestring, mac) == 0 &&
            strcmp(d->valuestring, date) == 0)
            return idx;
        idx++;
    }
    return -1;
}

static int purge_before(cJSON *arr, int days_ago) {
    char cutoff[16];
    get_date_str_n_days_ago(days_ago, cutoff, sizeof(cutoff));

    int removed = 0, i = 0;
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

static int get_period_status(cJSON *period) {
    cJSON *st = cJSON_GetObjectItem(period, "status");
    if (st && cJSON_IsNumber(st)) {
        int s = (int)st->valuedouble;
        if (s >= 0 && s <= 2) return s;
    }
    cJSON *ol = cJSON_GetObjectItem(period, "online");
    if (ol) {
        if (cJSON_IsBool(ol)) return ol->valueint ? DEVICE_STATUS_ONLINE : DEVICE_STATUS_OFFLINE;
        if (cJSON_IsNumber(ol)) {
            int v = (int)ol->valuedouble;
            if (v >= 0 && v <= 2) return v;
        }
    }
    return DEVICE_STATUS_OFFLINE;
}

static void set_period_status(cJSON *period, int status) {
    cJSON_ReplaceItemInObject(period, "status", cJSON_CreateNumber((double)status));
    cJSON_DeleteItemFromObject(period, "online");
}

static void tick_device(const char *path, const char *mac,
                        const char *hostname, const char *ip,
                        int status, time_t ts, int retention) {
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
        cJSON_AddStringToObject(record, "hostname", hostname ? hostname : "");
        cJSON_AddStringToObject(record, "ip", ip ? ip : "");
        cJSON_AddStringToObject(record, "date", date_str);
        cJSON_AddItemToArray(arr, record);
    }

    if (hostname && hostname[0]) {
        cJSON_ReplaceItemInObject(record, "hostname", cJSON_CreateString(hostname));
    }
    if (ip && ip[0]) {
        cJSON_ReplaceItemInObject(record, "ip", cJSON_CreateString(ip));
    }

    cJSON *periods = cJSON_GetObjectItem(record, "periods");
    if (!periods) {
        periods = cJSON_CreateArray();
        cJSON_AddItemToObject(record, "periods", periods);
    }

    int pcount = cJSON_GetArraySize(periods);
    if (pcount > 0) {
        cJSON *last = cJSON_GetArrayItem(periods, pcount - 1);
        int last_status = get_period_status(last);

        if (last_status == status) {
            cJSON_ReplaceItemInObject(last, "end", cJSON_CreateNumber((double)ts));
        } else {
            cJSON_ReplaceItemInObject(last, "end", cJSON_CreateNumber((double)ts));
            cJSON *newp = cJSON_CreateObject();
            cJSON_AddNumberToObject(newp, "start", (double)ts);
            cJSON_AddNumberToObject(newp, "end", 0);
            cJSON_AddNumberToObject(newp, "status", (double)status);
            cJSON_AddItemToArray(periods, newp);
        }
    } else {
        cJSON *newp = cJSON_CreateObject();
        cJSON_AddNumberToObject(newp, "start", (double)ts);
        cJSON_AddNumberToObject(newp, "end", 0);
        cJSON_AddNumberToObject(newp, "status", (double)status);
        cJSON_AddItemToArray(periods, newp);
    }

    while (cJSON_GetArraySize(periods) > MAX_PERIODS) {
        cJSON_DeleteItemFromArray(periods, 0);
    }

    if (retention > 0) {
        purge_before(arr, retention);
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
    } else { fclose(fp); }

    fp = fopen(TIMELINE_WEEKLY_PATH, "r");
    if (!fp) {
        cJSON *arr = cJSON_CreateArray();
        save_db(arr, TIMELINE_WEEKLY_PATH);
        cJSON_Delete(arr);
    } else { fclose(fp); }

    printf("[timeline] initialized: daily=%s weekly=%s\n",
           TIMELINE_DAILY_PATH, TIMELINE_WEEKLY_PATH);
}

void device_timeline_tick(const char *mac, const char *hostname,
                          const char *ip, int status, time_t ts) {
    if (!mac || mac[0] == '\0') return;
    if (status < DEVICE_STATUS_OFFLINE || status > DEVICE_STATUS_ONLINE) return;

    tick_device(TIMELINE_DAILY_PATH,  mac, hostname, ip, status, ts, 0);
    tick_device(TIMELINE_WEEKLY_PATH, mac, hostname, ip, status, ts,
                WEEKLY_RETENTION_DAYS);
}

char* device_timeline_query_daily(const char *mac, int max_days) {
    if (!mac || mac[0] == '\0') return NULL;

    cJSON *arr = load_db(TIMELINE_DAILY_PATH);
    if (!arr) {
        char *empty = (char*)malloc(3);
        if (empty) { empty[0] = '['; empty[1] = ']'; empty[2] = '\0'; }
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
        cJSON *periods = cJSON_GetObjectItem(copy, "periods");
        if (periods) {
            cJSON *p;
            cJSON_ArrayForEach(p, periods) {
                cJSON *ol = cJSON_GetObjectItem(p, "online");
                cJSON *st = cJSON_GetObjectItem(p, "status");
                if (!st && ol) {
                    if (cJSON_IsBool(ol)) {
                        cJSON_AddNumberToObject(p, "status", ol->valueint ? DEVICE_STATUS_ONLINE : DEVICE_STATUS_OFFLINE);
                    } else if (cJSON_IsNumber(ol)) {
                        cJSON_AddNumberToObject(p, "status", (double)ol->valueint);
                    }
                }
            }
        }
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
    int needs = 0;
    if (!existing || !cJSON_IsArray(existing)) needs = 1;
    else if (cJSON_GetArraySize(existing) == 0) needs = 1;
    if (existing) cJSON_Delete(existing);
    if (!needs) return;

    fp = fopen(OLD_AUDIT_DB_PATH, "r");
    if (!fp) return;
    fseek(fp, 0, SEEK_END);
    len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len <= 0) { fclose(fp); return; }
    buf = (char*)malloc(len + 1);
    if (!buf) { fclose(fp); return; }
    rl = fread(buf, 1, len, fp);
    buf[rl] = '\0';
    fclose(fp);

    cJSON *audit = cJSON_Parse(buf);
    free(buf);
    if (!audit || !cJSON_IsArray(audit)) {
        if (audit) cJSON_Delete(audit);
        return;
    }

    int cnt = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, audit) {
        cJSON *m   = cJSON_GetObjectItem(item, "mac");
        cJSON *ip  = cJSON_GetObjectItem(item, "ip");
        cJSON *h   = cJSON_GetObjectItem(item, "hostname");
        cJSON *ot  = cJSON_GetObjectItem(item, "online_time");
        cJSON *oft = cJSON_GetObjectItem(item, "offline_time");
        if (!m || !cJSON_IsString(m) || !ot || !cJSON_IsNumber(ot)) continue;
        if (ot->valuedouble <= 0) continue;

        device_timeline_tick(m->valuestring,
            h && cJSON_IsString(h) ? h->valuestring : "",
            ip && cJSON_IsString(ip) ? ip->valuestring : "",
            DEVICE_STATUS_ONLINE, (time_t)ot->valuedouble);
        cnt++;

        if (oft && cJSON_IsNumber(oft) && oft->valuedouble > 0) {
            device_timeline_tick(m->valuestring,
                h && cJSON_IsString(h) ? h->valuestring : "",
                ip && cJSON_IsString(ip) ? ip->valuestring : "",
                DEVICE_STATUS_OFFLINE, (time_t)oft->valuedouble);
            cnt++;
        }
    }
    cJSON_Delete(audit);
    printf("[timeline] backfill: %d events\n", cnt);
}