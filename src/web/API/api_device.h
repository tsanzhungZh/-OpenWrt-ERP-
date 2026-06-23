#ifndef API_DEVICE_H
#define API_DEVICE_H

#include "mongoose.h"

void web_api_get_devices_info(struct mg_connection *c, struct mg_http_message *hm);
void web_api_get_devices_stats(struct mg_connection *c, struct mg_http_message *hm);
void web_api_get_devices_traffic(struct mg_connection *c, struct mg_http_message *hm);
void web_api_device_bind(struct mg_connection *c, struct mg_http_message *hm);
void web_api_device_unbind(struct mg_connection *c, struct mg_http_message *hm);

#endif