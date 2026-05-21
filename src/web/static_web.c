#include "mongoose.h"
#include "route.h"

#include "static_web.h"
#include "http_tool.h"
#include "web_base.h"
#include "session.h"


ROUTE_GET("/", web_handle_index_page);
void web_handle_index_page(struct mg_connection *c, struct mg_http_message *hm) {
    serve_simple_file(c, WWW_ROOT LOGIN_HTML );
    // //Mongoose官方静态文件服务（一行代码搞定所有！）
    // struct mg_http_serve_opts opts = {
    //     .root_dir = WWW_ROOT  // 指定文件在 /www 目录下
    // };
    
    // // 自动根据URL返回对应文件
    // mg_http_serve_dir(c, hm, &opts);
}

ROUTE_GET("/register.html", web_handle_register_page);
void web_handle_register_page(struct mg_connection *c, struct mg_http_message *hm) {
    serve_simple_file(c, WWW_ROOT REGISTER_HTML );
}


//处理主页面请求
ROUTE_GET("/main.html", web_handle_main_page);
void web_handle_main_page(struct mg_connection *c, struct mg_http_message *hm) {
    printf("==================new main page request==================\n");
    char token[TOKEN_LEN + 1] = {0};
    if (session_get_token(hm, token, sizeof(token)) <= 0 ||
        !session_validate(token, NULL, 0)) {
        // 未登录，重定向到登录页
        printf("invalid token, return login!\n");
        mg_http_reply(c, 302, "Location: " LOGIN_HTML "\r\n", "");
        return;
    }
    // 已登录，提供主页面
    printf("already get token ,confirm to serve page\n");
    serve_simple_file(c, WWW_ROOT MAIN_HTML );
    
}





