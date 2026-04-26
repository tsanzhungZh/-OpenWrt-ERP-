#include "mongoose.h"
#include "route.h"

#include "static_web.h"
#include "web_base.h"


void web_handle_index_page(struct mg_connection *c, struct mg_http_message *hm) {
    //Mongoose官方静态文件服务（一行代码搞定所有！）
    struct mg_http_serve_opts opts = {
        .root_dir = WWW_ROOT  // 指定文件在 /www 目录下
    };
    
    // 自动根据URL返回对应文件
    mg_http_serve_dir(c, hm, &opts);
}
ROUTE_GET("/", web_handle_index_page);

//ROUTE_GET("/register.html", web_handle_register_page);
void web_handle_register_page(struct mg_connection *c, struct mg_http_message *hm) {
    mg_http_serve_file(c, hm, WWW_ROOT REGISTER_HTML, "text/html; charset=utf-8");
}





