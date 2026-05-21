#ifndef LOGIN_H
#define LOGIN_H
#include <stdio.h>

#include "mongoose.h"
#include "route.h"

#include "web_base.h"

//登录索引页
void web_handle_index_page(struct mg_connection *c, struct mg_http_message *hm);
//注册页
void web_handle_register_page(struct mg_connection *c, struct mg_http_message *hm);
//主页大厅页
void web_handle_main_page(struct mg_connection *c, struct mg_http_message *hm);



#endif