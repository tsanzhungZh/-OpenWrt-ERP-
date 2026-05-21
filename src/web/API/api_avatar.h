#ifndef API_AVATAR_H
#define API_AVATAR_H

#include "mongoose.h"

void web_api_avatar_upload(struct mg_connection *c, struct mg_http_message *hm);
void web_api_avatar_get(struct mg_connection *c, struct mg_http_message *hm);

#endif