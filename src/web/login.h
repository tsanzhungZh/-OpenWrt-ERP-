#ifndef LOGIN_H
#define LOGIN_H

#include <stdio.h>

#include "mongoose.h"
#include "route.h"

#include "web_base.h"
#include "account.h"



void web_handle_usr_login(struct mg_connection *c, struct mg_http_message *hm);

void web_handle_do_register(struct mg_connection *c, struct mg_http_message *hm);

void web_handle_do_register_choose_device(struct mg_connection *c, struct mg_http_message *hm);


#endif // LOGIN_H