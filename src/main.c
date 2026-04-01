#include "mongoose.h"
#include <stdio.h>
#include <string.h>

// 路由器的前端页面目录
#define WWW_ROOT "./www"

// 新版Mongoose要求的正确回调函数（3个参数，完全匹配mg_event_handler_t类型）
static void fn(struct mg_connection *c, int ev, void *ev_data) {
    if (ev == MG_EV_HTTP_MSG) {
        struct mg_http_message *hm = (struct mg_http_message *)ev_data;

        // 1. 访问根目录，返回网页目录 - 新版API正确用法
        if (mg_match(hm->uri, mg_str("/"), NULL)) {
            // 新版必须用mg_http_serve_opts结构体指定根目录
            struct mg_http_serve_opts opts = {
                .root_dir = WWW_ROOT,
            };
            mg_http_serve_dir(c, hm, &opts);
            return;
        }
        
        // 2. 处理POST提交到/submit
        if (mg_match(hm->uri, mg_str("/submit"), NULL) && mg_match(hm->method, mg_str("POST"), NULL)) {
            char msg[256] = {0};

            // 获取POST参数
            mg_http_get_var(&hm->body, "msg", msg, sizeof(msg));

            // 打印到OpenWrt控制台
            printf("【C 后端收到】：%s\n", msg);

            // 返回给前端
            mg_http_reply(c, 200,
                "Content-Type: text/html\r\n",
                "<h1>C 后端已收到</h1>"
                "<p>你发送的内容：%s</p>"
                "<a href='/'>返回</a>",
                msg);
            return;
        }
    }
}

int main() {
    struct mg_mgr mgr;

    printf("OpenWrt Web 服务器启动，端口 80\n");

    // 初始化Mongoose
    mg_mgr_init(&mgr);

    // 监听80端口，参数完全匹配新版API
    mg_http_listen(&mgr, "0.0.0.0:80", fn, NULL);

    // 事件循环
    while (1) {
        mg_mgr_poll(&mgr, 1000);
    }

    mg_mgr_free(&mgr);
    return 0;
}
