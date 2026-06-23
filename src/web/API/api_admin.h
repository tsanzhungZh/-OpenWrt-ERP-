#ifndef API_ADMIN_H
#define API_ADMIN_H

#include "mongoose.h"

void web_api_admin_users(struct mg_connection *c, struct mg_http_message *hm);
void web_api_admin_delete_user(struct mg_connection *c, struct mg_http_message *hm);
void web_api_admin_unbind_user(struct mg_connection *c, struct mg_http_message *hm);

#endif