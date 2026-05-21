#ifndef API_SESSION_H
#define API_SESSION_H

#include "mongoose.h"

void web_api_session_info(struct mg_connection *c, struct mg_http_message *hm);

#endif