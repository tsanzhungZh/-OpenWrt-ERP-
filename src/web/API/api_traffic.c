#include "mongoose.h"
#include "route.h"
#include "api_traffic.h"
#include "traffic.h"
#include "device.h"
#include "cJSON.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>

void web_api_device_traffic(struct mg_connection *c, struct mg_http_message *hm) {
    char mac[64] = {0};
    mg_http_get_var(&hm->query, "mac", mac, sizeof(mac));

    if (mac[0] == '\0') {
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"missing mac parameter\"}");
        return;
    }

    device_info_t devices[MAX_DEVICES];
    int count = device_scan_traffic(devices, MAX_DEVICES);
    int idx = device_find_by_mac(devices, count, mac);

    if (idx < 0) {
        mg_http_reply(c, 404, "Content-Type: application/json\r\n",
                      "{\"error\":\"device not found\"}");
        return;
    }

    traffic_dest_t dests[TRAFFIC_MAX_DESTS];
    int dest_count = traffic_scan_device(devices[idx].ip, dests, TRAFFIC_MAX_DESTS);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "mac", mac);
    cJSON_AddStringToObject(root, "ip", devices[idx].ip);
    cJSON_AddStringToObject(root, "hostname", devices[idx].hostname);

    cJSON *dests_arr = cJSON_CreateArray();

    int valid_count = (dest_count > 0) ? dest_count : 0;
    for (int i = 0; i < valid_count; i++) {
        cJSON *d = cJSON_CreateObject();
        cJSON_AddStringToObject(d, "dest_ip", dests[i].dest_ip);
        cJSON_AddNumberToObject(d, "dest_port", dests[i].dest_port);
        cJSON_AddStringToObject(d, "protocol", dests[i].protocol);
        cJSON_AddNumberToObject(d, "bytes_up", (double)dests[i].bytes_up);
        cJSON_AddNumberToObject(d, "bytes_down", (double)dests[i].bytes_down);
        cJSON_AddNumberToObject(d, "packets_up", (double)dests[i].packets_up);
        cJSON_AddNumberToObject(d, "packets_down", (double)dests[i].packets_down);
        cJSON_AddNumberToObject(d, "connections", dests[i].connection_count);
        const char *dns_name = dns_cache_lookup(dests[i].dest_ip);
        if (dns_name) {
            cJSON_AddStringToObject(d, "hostname", dns_name);
        }
        cJSON_AddItemToArray(dests_arr, d);
    }

    cJSON_AddItemToObject(root, "destinations", dests_arr);
    cJSON_AddNumberToObject(root, "total", valid_count);

    char *json = cJSON_Print(root);
    cJSON_Delete(root);

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/traffic/live", web_api_device_traffic);

void web_api_device_traffic_audit(struct mg_connection *c, struct mg_http_message *hm) {
    char mac[64] = {0};
    char since_str[32] = {0};

    mg_http_get_var(&hm->query, "mac", mac, sizeof(mac));
    mg_http_get_var(&hm->query, "since", since_str, sizeof(since_str));

    if (mac[0] == '\0') {
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"missing mac parameter\"}");
        return;
    }

    time_t since = 0;
    if (since_str[0]) {
        long long n = atoll(since_str);
        if (n > 0) since = (time_t)n;
    }

    char *json = traffic_audit_query(mac, since);
    if (!json) {
        mg_http_reply(c, 200, "Content-Type: application/json\r\n", "[]");
        return;
    }

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/traffic/audit", web_api_device_traffic_audit);

void web_api_dns_cache(struct mg_connection *c, struct mg_http_message *hm) {
    char *json = dns_cache_export_json();
    if (!json) {
        mg_http_reply(c, 200, "Content-Type: application/json\r\n", "[]");
        return;
    }
    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/traffic/dns", web_api_dns_cache);

void web_api_dns_resolve(struct mg_connection *c, struct mg_http_message *hm) {
    char ip_list[1024] = {0};
    mg_http_get_var(&hm->query, "ip", ip_list, sizeof(ip_list));

    if (ip_list[0] == '\0') {
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"missing ip parameter\"}");
        return;
    }

    // 支持单个IP或逗号分隔的多个IP
    cJSON *root = cJSON_CreateObject();
    cJSON *results = cJSON_CreateObject();

    char *token = strtok(ip_list, ",");
    while (token) {
        // 去除前后空格
        while (*token == ' ') token++;
        char *end = token + strlen(token) - 1;
        while (end > token && *end == ' ') end--;
        *(end + 1) = '\0';

        if (token[0] >= '0' && token[0] <= '9') {
            const char *hostname = dns_cache_lookup(token);
            cJSON_AddStringToObject(results, token, hostname ? hostname : "");
        }
        token = strtok(NULL, ",");
    }

    cJSON_AddItemToObject(root, "results", results);
    char *json = cJSON_Print(root);
    cJSON_Delete(root);

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/traffic/resolve", web_api_dns_resolve);

void web_api_dnsmasq_raw(struct mg_connection *c, struct mg_http_message *hm) {
    // 从 syslog（logd）读取 dnsmasq 日志，logd 自带环形缓冲自动轮转
    // logread格式: "Wed Jun  3 10:07:39 2026 daemon.info dnsmasq[1]: msg"
    // 用sed转成:   "Jun  3 10:07:39 dnsmasq[1]: msg"
    char cmd[256] = "logread | grep 'dnsmasq\\[' | sed 's/^[^ ]* //; s/ [0-9]\\{4\\} [^ ]* / /' 2>/dev/null";
    FILE *pipe = popen(cmd, "r");
    if (!pipe) {
        mg_http_reply(c, 200, "Content-Type: text/plain; charset=utf-8\r\n", "");
        return;
    }
    
    char buf[65536];
    size_t total = 0;
    while (fgets(buf + total, sizeof(buf) - total, pipe)) {
        total += strlen(buf + total);
        if (total >= sizeof(buf) - 512) break;
    }
    buf[total] = '\0';
    pclose(pipe);
    
    mg_http_reply(c, 200, "Content-Type: text/plain; charset=utf-8\r\n", "%s", buf);
}

ROUTE_GET("/api/traffic/dnslog", web_api_dnsmasq_raw);