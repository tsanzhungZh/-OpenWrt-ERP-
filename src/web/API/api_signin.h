#ifndef API_SIGNIN_H
#define API_SIGNIN_H

#include "mongoose.h"

/*
 * GET /api/signin/status
 * 返回用户签到状态：是否已签到、能否签到、设备在线时长等
 */
void web_api_signin_status(struct mg_connection *c, struct mg_http_message *hm);

/*
 * POST /api/signin
 * 执行签到操作
 */
void web_api_signin_do(struct mg_connection *c, struct mg_http_message *hm);

#endif