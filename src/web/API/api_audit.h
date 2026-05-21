#ifndef API_AUDIT_H
#define API_AUDIT_H

#include "mongoose.h"
// 审核列表
void web_api_audit_list(struct mg_connection *c, struct mg_http_message *hm);

#endif