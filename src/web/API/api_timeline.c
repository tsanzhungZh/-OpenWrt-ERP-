#include "mongoose.h"
#include "route.h"
#include "api_timeline.h"
#include "device_timeline.h"
#include <string.h>
#include <stdlib.h>

void web_api_device_timeline(struct mg_connection *c, struct mg_http_message *hm) {
    char mac[64] = {0};
    char days_str[16] = {0};

    mg_http_get_var(&hm->query, "mac", mac, sizeof(mac));
    mg_http_get_var(&hm->query, "days", days_str, sizeof(days_str));

    if (mac[0] == '\0') {
        mg_http_reply(c, 400, "Content-Type: application/json\r\n",
                      "{\"error\":\"missing mac parameter\"}");
        return;
    }

    int days = 7;
    if (days_str[0]) {
        int n = atoi(days_str);
        if (n > 0 && n <= 365) days = n;
    }

    char *json = device_timeline_query_daily(mac, days);
    if (!json) {
        mg_http_reply(c, 500, "Content-Type: application/json\r\n",
                      "{\"error\":\"internal error\"}");
        return;
    }

    mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", json);
    free(json);
}

ROUTE_GET("/api/device/timeline", web_api_device_timeline);