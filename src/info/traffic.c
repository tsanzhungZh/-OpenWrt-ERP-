#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <netdb.h>
#include <arpa/inet.h>
#include "traffic.h"
#include "cJSON.h"

static int cmp_dest(const void *a, const void *b) {
    const traffic_dest_t *da = (const traffic_dest_t *)a;
    const traffic_dest_t *db = (const traffic_dest_t *)b;
    unsigned long long ta = da->bytes_up + da->bytes_down;
    unsigned long long tb = db->bytes_up + db->bytes_down;
    if (tb > ta) return 1;
    if (tb < ta) return -1;
    return 0;
}

int traffic_scan_device(const char *ip, traffic_dest_t *dests, int max_dests) {
    if (!ip || ip[0] == '\0' || !dests || max_dests <= 0) return -1;

    FILE *fp = fopen(NF_CONNTRACK_PATH, "r");
    if (!fp) return -1;

    int count = 0;
    memset(dests, 0, sizeof(traffic_dest_t) * max_dests);

    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        char *src1 = strstr(line, "src=");
        if (!src1) continue;

        char src_ip[64] = {0};
        if (sscanf(src1 + 4, "%63s", src_ip) != 1) continue;
        if (strcmp(src_ip, ip) != 0) continue;

        char proto[8] = {0};
        sscanf(line, "%*s %*d %7s", proto);

        char *dst = strstr(src1, "dst=");
        if (!dst) continue;
        char dest_ip[64] = {0};
        sscanf(dst + 4, "%63s", dest_ip);

        int dport = 0;
        char *dport_str = strstr(src1, "dport=");
        char *src2 = strstr(src1 + 4, "src=");
        if (dport_str && (!src2 || dport_str < src2)) {
            sscanf(dport_str + 6, "%d", &dport);
        }

        unsigned long long bytes1 = 0, pkts1 = 0;
        char *bm = strstr(src1, "bytes=");
        if (bm) sscanf(bm, "bytes=%llu", &bytes1);
        char *pm = strstr(src1, "packets=");
        if (pm) sscanf(pm, "packets=%llu", &pkts1);

        unsigned long long bytes2 = 0, pkts2 = 0;
        if (src2) {
            bm = strstr(src2, "bytes=");
            if (bm) sscanf(bm, "bytes=%llu", &bytes2);
            pm = strstr(src2, "packets=");
            if (pm) sscanf(pm, "packets=%llu", &pkts2);
        }

        int found = 0;
        for (int i = 0; i < count; i++) {
            if (strcmp(dests[i].dest_ip, dest_ip) == 0 &&
                dests[i].dest_port == dport &&
                strcmp(dests[i].protocol, proto) == 0) {
                dests[i].bytes_up += bytes1;
                dests[i].bytes_down += bytes2;
                dests[i].packets_up += pkts1;
                dests[i].packets_down += pkts2;
                dests[i].connection_count++;
                found = 1;
                break;
            }
        }

        if (!found && count < max_dests) {
            strncpy(dests[count].dest_ip, dest_ip, sizeof(dests[count].dest_ip) - 1);
            dests[count].dest_ip[sizeof(dests[count].dest_ip) - 1] = '\0';
            dests[count].dest_port = dport;
            strncpy(dests[count].protocol, proto, sizeof(dests[count].protocol) - 1);
            dests[count].protocol[sizeof(dests[count].protocol) - 1] = '\0';
            dests[count].bytes_up = bytes1;
            dests[count].bytes_down = bytes2;
            dests[count].packets_up = pkts1;
            dests[count].packets_down = pkts2;
            dests[count].connection_count = 1;
            count++;
        }
    }

    fclose(fp);

    if (count > 1) {
        qsort(dests, count, sizeof(traffic_dest_t), cmp_dest);
    }

    return count;
}

/* ===== DNS 缓存：从 dnsmasq.log 解析 IP→域名 ===== */

#define DNS_CACHE_PATH "/tmp/dns_cache.json"

typedef struct {
    char ip[64];
    char hostname[256];
} dns_entry_t;

static struct {
    dns_entry_t entries[DNS_CACHE_SIZE];
    int count;
} g_dns_cache;

void dns_cache_refresh(void) {
    g_dns_cache.count = 0;

    // 通过 logread 从 syslog（logd）读取 dnsmasq 日志
    FILE *fp = popen("logread | grep 'dnsmasq\\[' 2>/dev/null | tail -2000", "r");
    if (!fp) return;

    char line[1024];
    while (fgets(line, sizeof(line), fp) && g_dns_cache.count < DNS_CACHE_SIZE) {
        // 跳过没有明确动作标记的行
        if (!strstr(line, " reply ") && !strstr(line, " config ") && !strstr(line, " query[") && !strstr(line, " forwarded ")) continue;

        char domain[256] = {0};
        char ip[64] = {0};
        int parsed = 0;

        // 查找动作标记位置
        char *p = NULL;
        char *action = NULL;
        int action_len = 0;
        
        // 优先查找 " reply " 或 " config "（包含IP映射信息）
        p = strstr(line, " reply ");
        if (p) { action = p; action_len = 7; }
        
        if (!p) {
            p = strstr(line, " config ");
            if (p) { action = p; action_len = 8; }
        }
        
        if (!p) {
            p = strstr(line, " forwarded ");
            if (p) { action = p; action_len = 10; }
        }
        
        if (!p) {
            // 尝试解析 query[TYPE] 格式，从中提取域名
            p = strstr(line, " query[");
            if (p) {
                // 格式: " query[A] domain from client"
                char *type_end = strchr(p + 7, ']');
                if (type_end && type_end[1] == ' ') {
                    // 提取域名
                    char *dom_start = type_end + 2;
                    int j = 0;
                    while (dom_start[j] && dom_start[j] != ' ' && dom_start[j] != '\t' && dom_start[j] != '\n' && j < 255) {
                        domain[j] = dom_start[j];
                        j++;
                    }
                    domain[j] = '\0';
                    
                    if (domain[0] != '\0') {
                        // 查找 "from" 后面的客户端IP
                        char *from_ptr = strstr(type_end, " from ");
                        if (from_ptr) {
                            char *client_ip_start = from_ptr + 6;
                            int k = 0;
                            while (client_ip_start[k] && client_ip_start[k] != ' ' && client_ip_start[k] != '\n' && k < 63) {
                                ip[k] = client_ip_start[k];
                                k++;
                            }
                            ip[k] = '\0';
                            // 确保是IPv4格式
                            if (strchr(ip, '.') && ip[0] >= '0' && ip[0] <= '9') {
                                // 不把query行直接加入条目（因为没有目标IP映射）
                            }
                        }
                    }
                }
            }
            continue;
        }
        
        // 处理 reply / config / forwarded 行
        // 跳过动作标记
        char *after_action = action + action_len;
        
        // 跳过空格
        while (*after_action == ' ') after_action++;
        
        // 解析域名
        int j = 0;
        while (after_action[j] && after_action[j] != ' ' && after_action[j] != '\t' && after_action[j] != '\n' && j < 255) {
            domain[j] = after_action[j];
            j++;
        }
        domain[j] = '\0';
        if (domain[0] == '\0') continue;
        
        // 查找 " is " 或 " to " 后面的值
        char *value_ptr = strstr(after_action, " is ");
        if (!value_ptr) value_ptr = strstr(after_action, " to ");
        if (!value_ptr) continue;
        
        // 跳过 " is " 或 " to "
        if (strncmp(value_ptr, " is ", 4) == 0) {
            value_ptr += 4;
        } else {
            value_ptr += 4; // " to "
        }
        
        // 跳过 < 号（如果有）
        while (*value_ptr == ' ') value_ptr++;
        int has_angle = (*value_ptr == '<');
        if (has_angle) value_ptr++;
        
        // 提取值
        int k = 0;
        while (value_ptr[k] && value_ptr[k] != ' ' && value_ptr[k] != '\n' && value_ptr[k] != '>' && k < 63) {
            ip[k] = value_ptr[k];
            k++;
        }
        ip[k] = '\0';
        
        // 检查是否为IP地址（以数字开头，包含点号）
        if (ip[0] >= '0' && ip[0] <= '9' && strchr(ip, '.') != NULL) {
            parsed = 1;
        } else {
            // 可能是 NXDOMAIN / REFUSED 等非IP结果，跳过
        }

        if (!parsed) continue;

        // 添加到缓存
        int found = 0;
        for (int i = 0; i < g_dns_cache.count; i++) {
            if (strcmp(g_dns_cache.entries[i].ip, ip) == 0) {
                strncpy(g_dns_cache.entries[i].hostname, domain,
                        sizeof(g_dns_cache.entries[i].hostname) - 1);
                found = 1;
                break;
            }
        }
        if (!found && g_dns_cache.count < DNS_CACHE_SIZE) {
            strncpy(g_dns_cache.entries[g_dns_cache.count].ip, ip,
                    sizeof(g_dns_cache.entries[g_dns_cache.count].ip) - 1);
            strncpy(g_dns_cache.entries[g_dns_cache.count].hostname, domain,
                    sizeof(g_dns_cache.entries[g_dns_cache.count].hostname) - 1);
            g_dns_cache.count++;
        }
    }
    pclose(fp);
}

const char* dns_cache_lookup(const char *ip) {
    if (!ip) return NULL;
    for (int i = 0; i < g_dns_cache.count; i++) {
        if (strcmp(g_dns_cache.entries[i].ip, ip) == 0) {
            return g_dns_cache.entries[i].hostname;
        }
    }
    return NULL;
}

char* dns_cache_export_json(void) {
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < g_dns_cache.count; i++) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "ip", g_dns_cache.entries[i].ip);
        cJSON_AddStringToObject(item, "hostname", g_dns_cache.entries[i].hostname);
        cJSON_AddItemToArray(arr, item);
    }
    char *json = cJSON_Print(arr);
    cJSON_Delete(arr);
    return json;
}

/* ===== 审计功能 ===== */

static void mac_to_filename(const char *mac, char *out, int out_size) {
    snprintf(out, out_size, "%s/", TRAFFIC_AUDIT_DIR);
    int len = strlen(out);
    for (int i = 0; mac[i] && len < out_size - 1; i++) {
        if (mac[i] == ':') {
            out[len++] = '_';
        } else {
            out[len++] = mac[i];
        }
    }
    out[len] = '\0';
    strncat(out, ".json", out_size - strlen(out) - 1);
}

static cJSON* load_audit_file(const char *mac) {
    char path[256];
    mac_to_filename(mac, path, sizeof(path));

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

    cJSON *arr = cJSON_Parse(buf);
    free(buf);
    if (!arr || !cJSON_IsArray(arr)) {
        if (arr) cJSON_Delete(arr);
        return cJSON_CreateArray();
    }
    return arr;
}

static int save_audit_file(const char *mac, cJSON *arr) {
    char path[256];
    mac_to_filename(mac, path, sizeof(path));

    FILE *fp = fopen(path, "w");
    if (!fp) return -1;
    char *str = cJSON_Print(arr);
    if (!str) { fclose(fp); return -1; }
    fputs(str, fp);
    fclose(fp);
    free(str);
    return 0;
}

/* 压缩指定mac的审计文件：合并同IP、转紧凑数组格式 */
static int compress_audit_file(const char *mac) {
    char path[256];
    mac_to_filename(mac, path, sizeof(path));
    
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    
    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len <= 0) { fclose(fp); return 0; }
    
    char *buf = (char*)malloc(len + 1);
    if (!buf) { fclose(fp); return -1; }
    size_t rl = fread(buf, 1, len, fp);
    buf[rl] = '\0';
    fclose(fp);
    
    cJSON *arr = cJSON_Parse(buf);
    free(buf);
    if (!arr || !cJSON_IsArray(arr)) {
        if (arr) cJSON_Delete(arr);
        return -1;
    }
    
    int total_before = cJSON_GetArraySize(arr);
    int changed = 0;
    
    cJSON *item;
    int idx;
    cJSON_ArrayForEach(item, arr) {
        cJSON *dests = cJSON_GetObjectItem(item, "dests");
        if (!dests || !cJSON_IsArray(dests)) continue;
        
        // 检查是否已经是紧凑格式（第一个元素是数组而非对象）
        cJSON *first = cJSON_GetArrayItem(dests, 0);
        if (first && cJSON_IsArray(first)) continue;  // 已经是新格式
        
        // 合并同IP条目
        typedef struct {
            char ip[64];
            long long up;
            long long down;
            int conn;
        } merged_t;
        merged_t merged[256];
        int mcount = 0;
        
        cJSON *d;
        cJSON_ArrayForEach(d, dests) {
            cJSON *ip_obj = cJSON_GetObjectItem(d, "ip");
            cJSON *up_obj = cJSON_GetObjectItem(d, "up");
            cJSON *down_obj = cJSON_GetObjectItem(d, "down");
            cJSON *conn_obj = cJSON_GetObjectItem(d, "connections");
            if (!ip_obj || !cJSON_IsString(ip_obj)) continue;
            
            int found = 0;
            for (int i = 0; i < mcount; i++) {
                if (strcmp(merged[i].ip, ip_obj->valuestring) == 0) {
                    merged[i].up += (long long)(up_obj ? up_obj->valuedouble : 0);
                    merged[i].down += (long long)(down_obj ? down_obj->valuedouble : 0);
                    merged[i].conn += (conn_obj ? conn_obj->valueint : 1);
                    found = 1;
                    break;
                }
            }
            if (!found && mcount < 256) {
                strncpy(merged[mcount].ip, ip_obj->valuestring, 63);
                merged[mcount].ip[63] = '\0';
                merged[mcount].up = (long long)(up_obj ? up_obj->valuedouble : 0);
                merged[mcount].down = (long long)(down_obj ? down_obj->valuedouble : 0);
                merged[mcount].conn = (conn_obj ? conn_obj->valueint : 1);
                mcount++;
            }
        }
        
        // 重建为紧凑数组
        cJSON_Delete(dests);
        cJSON *new_dests = cJSON_CreateArray();
        for (int i = 0; i < mcount; i++) {
            cJSON *entry = cJSON_CreateArray();
            cJSON_AddItemToArray(entry, cJSON_CreateString(merged[i].ip));
            cJSON_AddItemToArray(entry, cJSON_CreateNumber((double)merged[i].up));
            cJSON_AddItemToArray(entry, cJSON_CreateNumber((double)merged[i].down));
            cJSON_AddItemToArray(entry, cJSON_CreateNumber(merged[i].conn));
            cJSON_AddItemToArray(new_dests, entry);
        }
        cJSON_AddItemToObject(item, "dests", new_dests);
        changed = 1;
    }
    
    if (changed) {
        FILE *fw = fopen(path, "w");
        if (fw) {
            char *str = cJSON_Print(arr);
            if (str) {
                fputs(str, fw);
                free(str);
            }
            fclose(fw);
            printf("[traffic] compressed %s: %d snapshots, merged by IP\n", mac, total_before);
        }
    }
    
    cJSON_Delete(arr);
    return changed;
}

void traffic_audit_init(void) {
    mkdir(TRAFFIC_AUDIT_DIR, 0755);
    printf("[traffic] audit dir: %s\n", TRAFFIC_AUDIT_DIR);
}

void traffic_audit_tick(device_info_t *devices, int count) {
    if (!devices || count <= 0) return;

    FILE *fp = fopen(NF_CONNTRACK_PATH, "r");
    if (!fp) return;

    time_t now = time(NULL);

    typedef struct {
        traffic_dest_t dests[TRAFFIC_MAX_DESTS];
        int count;
    } per_device_traffic;

    per_device_traffic *per_dev = (per_device_traffic*)calloc(count, sizeof(per_device_traffic));
    if (!per_dev) { fclose(fp); return; }

    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        char *src1 = strstr(line, "src=");
        if (!src1) continue;

        char src_ip[64] = {0};
        if (sscanf(src1 + 4, "%63s", src_ip) != 1) continue;

        int dev_idx = -1;
        for (int i = 0; i < count; i++) {
            if (devices[i].online && strcmp(devices[i].ip, src_ip) == 0) {
                dev_idx = i;
                break;
            }
        }
        if (dev_idx < 0) continue;

        char proto[8] = {0};
        sscanf(line, "%*s %*d %7s", proto);

        char *dst = strstr(src1, "dst=");
        if (!dst) continue;
        char dest_ip[64] = {0};
        sscanf(dst + 4, "%63s", dest_ip);

        int dport = 0;
        char *dport_str = strstr(src1, "dport=");
        char *src2 = strstr(src1 + 4, "src=");
        if (dport_str && (!src2 || dport_str < src2)) {
            sscanf(dport_str + 6, "%d", &dport);
        }

        unsigned long long bytes1 = 0, pkts1 = 0;
        char *bm = strstr(src1, "bytes=");
        if (bm) sscanf(bm, "bytes=%llu", &bytes1);
        char *pm = strstr(src1, "packets=");
        if (pm) sscanf(pm, "packets=%llu", &pkts1);

        unsigned long long bytes2 = 0, pkts2 = 0;
        if (src2) {
            bm = strstr(src2, "bytes=");
            if (bm) sscanf(bm, "bytes=%llu", &bytes2);
            pm = strstr(src2, "packets=");
            if (pm) sscanf(pm, "packets=%llu", &pkts2);
        }

        per_device_traffic *pd = &per_dev[dev_idx];
        int found = 0;
        // 优化：只按IP聚合，忽略端口和协议差异
        for (int i = 0; i < pd->count; i++) {
            if (strcmp(pd->dests[i].dest_ip, dest_ip) == 0) {
                pd->dests[i].bytes_up += bytes1;
                pd->dests[i].bytes_down += bytes2;
                pd->dests[i].packets_up += pkts1;
                pd->dests[i].packets_down += pkts2;
                pd->dests[i].connection_count++;
                found = 1;
                break;
            }
        }

        if (!found && pd->count < TRAFFIC_MAX_DESTS) {
            traffic_dest_t *d = &pd->dests[pd->count++];
            strncpy(d->dest_ip, dest_ip, sizeof(d->dest_ip) - 1);
            d->dest_port = dport;  // 保留第一个端口作为参考
            strncpy(d->protocol, proto, sizeof(d->protocol) - 1);  // 保留第一个协议作为参考
            d->bytes_up = bytes1;
            d->bytes_down = bytes2;
            d->packets_up = pkts1;
            d->packets_down = pkts2;
            d->connection_count = 1;
        }
    }

    fclose(fp);

    for (int i = 0; i < count; i++) {
        if (!devices[i].online) continue;

        cJSON *arr = load_audit_file(devices[i].mac);

        cJSON *snap = cJSON_CreateObject();
        cJSON_AddNumberToObject(snap, "ts", (double)now);

        // 使用紧凑数组格式: [ip, up, down, connections]
        cJSON *dests_arr = cJSON_CreateArray();
        for (int j = 0; j < per_dev[i].count; j++) {
            cJSON *d = cJSON_CreateArray();
            cJSON_AddItemToArray(d, cJSON_CreateString(per_dev[i].dests[j].dest_ip));
            cJSON_AddItemToArray(d, cJSON_CreateNumber((double)per_dev[i].dests[j].bytes_up));
            cJSON_AddItemToArray(d, cJSON_CreateNumber((double)per_dev[i].dests[j].bytes_down));
            cJSON_AddItemToArray(d, cJSON_CreateNumber(per_dev[i].dests[j].connection_count));
            cJSON_AddItemToArray(dests_arr, d);
        }
        cJSON_AddItemToObject(snap, "dests", dests_arr);
        cJSON_AddItemToArray(arr, snap);

        int total = cJSON_GetArraySize(arr);
        while (total > TRAFFIC_AUDIT_MAX) {
            cJSON_DeleteItemFromArray(arr, 0);
            total--;
        }

        save_audit_file(devices[i].mac, arr);
        cJSON_Delete(arr);
    }

    free(per_dev);
}

char* traffic_audit_query(const char *mac, time_t since) {
    if (!mac || mac[0] == '\0') return NULL;

    cJSON *arr = load_audit_file(mac);
    if (!arr) return NULL;

    cJSON *result = cJSON_CreateArray();
    
    // 收集符合时间的快照
    int total_matched = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        cJSON *ts = cJSON_GetObjectItem(item, "ts");
        if (!ts || !cJSON_IsNumber(ts)) continue;
        if (since > 0 && (time_t)ts->valuedouble < since) continue;
        total_matched++;
    }
    
    int step = total_matched > 144 ? (total_matched / 144) : 1;
    int sample_idx = 0;
    
    cJSON_ArrayForEach(item, arr) {
        cJSON *ts = cJSON_GetObjectItem(item, "ts");
        if (!ts || !cJSON_IsNumber(ts)) continue;
        if (since > 0 && (time_t)ts->valuedouble < since) continue;
        
        sample_idx++;
        if ((sample_idx - 1) % step != 0) continue;

        cJSON *copy = cJSON_Duplicate(item, 1);
        
        cJSON *dests = cJSON_GetObjectItem(copy, "dests");
        if (dests && cJSON_IsArray(dests)) {
            cJSON *new_dests = cJSON_CreateArray();
            cJSON *d;
            cJSON_ArrayForEach(d, dests) {
                if (cJSON_IsArray(d) && cJSON_GetArraySize(d) >= 4) {
                    cJSON *ip_arr = cJSON_GetArrayItem(d, 0);
                    cJSON *up_arr = cJSON_GetArrayItem(d, 1);
                    cJSON *down_arr = cJSON_GetArrayItem(d, 2);
                    cJSON *conn_arr = cJSON_GetArrayItem(d, 3);
                    
                    if (ip_arr && cJSON_IsString(ip_arr)) {
                        cJSON *obj = cJSON_CreateObject();
                        cJSON_AddStringToObject(obj, "ip", ip_arr->valuestring);
                        cJSON_AddNumberToObject(obj, "up", up_arr ? up_arr->valuedouble : 0);
                        cJSON_AddNumberToObject(obj, "down", down_arr ? down_arr->valuedouble : 0);
                        cJSON_AddNumberToObject(obj, "connections", conn_arr ? conn_arr->valueint : 1);
                        const char *dns_name = dns_cache_lookup(ip_arr->valuestring);
                        if (dns_name) {
                            cJSON_AddStringToObject(obj, "hostname", dns_name);
                        }
                        cJSON_AddItemToArray(new_dests, obj);
                    }
                } else if (cJSON_IsObject(d)) {
                    cJSON *obj = cJSON_Duplicate(d, 1);
                    cJSON *ip_obj = cJSON_GetObjectItem(obj, "ip");
                    if (ip_obj && cJSON_IsString(ip_obj)) {
                        const char *dns_name = dns_cache_lookup(ip_obj->valuestring);
                        if (dns_name) {
                            cJSON_AddStringToObject(obj, "hostname", dns_name);
                        }
                    }
                    cJSON_DeleteItemFromObject(obj, "port");
                    cJSON_DeleteItemFromObject(obj, "proto");
                    cJSON_DeleteItemFromObject(obj, "up_pkts");
                    cJSON_DeleteItemFromObject(obj, "down_pkts");
                    cJSON_AddItemToArray(new_dests, obj);
                }
            }
            cJSON_DeleteItemFromObject(copy, "dests");
            cJSON_AddItemToObject(copy, "dests", new_dests);
        }
        
        cJSON_AddItemToArray(result, copy);
    }

    char *json = cJSON_Print(result);
    cJSON_Delete(result);
    cJSON_Delete(arr);
    return json;
}