#ifndef API_TIMELINE_H
#define API_TIMELINE_H

#include "mongoose.h"

void web_api_device_timeline(struct mg_connection *c, struct mg_http_message *hm);

#endif