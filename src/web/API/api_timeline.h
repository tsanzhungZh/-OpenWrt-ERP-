#ifndef API_TIMELINE_H
#define API_TIMELINE_H

#include "mongoose.h"

void web_api_device_timeline(struct mg_connection *c, struct mg_http_message *hm);
void web_api_device_timeline_all(struct mg_connection *c, struct mg_http_message *hm);

#endif