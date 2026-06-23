#ifndef API_TRAFFIC_H
#define API_TRAFFIC_H

#include "mongoose.h"

void web_api_device_traffic(struct mg_connection *c, struct mg_http_message *hm);
void web_api_device_traffic_audit(struct mg_connection *c, struct mg_http_message *hm);
void web_api_dns_cache(struct mg_connection *c, struct mg_http_message *hm);

#endif