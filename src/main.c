#include "mongoose.h"
#include "route.h"

#include "login.h"
#include "web_base.h"

#include <stdio.h>
#include <unistd.h>

#include "account.h"
#include "device.h"
#include "avatar.h"
#include "stats.h"
#include "device_timeline.h"
#include "traffic.h"
#include "signin.h"


// 链接器自动生成路由表字段起始与终止地址
extern route_t __start_service_routes;
extern route_t __stop_service_routes;


// Mongoose 事件处理函数（总分发器）
static void fn(struct mg_connection *c, int ev, void *ev_data, void *fn_data) {
    if (ev == MG_EV_HTTP_MSG) {
        struct mg_http_message *hm = (struct mg_http_message *)ev_data;
        route_t *start = &__start_service_routes;
        route_t *stop  = &__stop_service_routes;
        
        for (route_t *r = start; r < stop; r++) {
            if ((uintptr_t)r->uri < 0x10000 || (uintptr_t)r->method < 0x10000) {
                continue;
            }
            if (r->uri == NULL || r->method == NULL) {
                continue;
            }
            
            if (mg_match(hm->uri, mg_str(r->uri), NULL) &&
            mg_match(hm->method, mg_str(r->method), NULL)) {
                if (r->handler) {
                    r->handler(c, hm);
                }
                return;
            }
        }

        // 没有匹配到任何路由 → 静态文件服务
        struct mg_http_serve_opts opts = {
            .root_dir = WWW_ROOT
        };
        mg_http_serve_dir(c, hm, &opts);
    }
    (void)fn_data;
}

int main() {

   user_db_init();
    device_bind_init();
    avatar_init();
    device_timeline_init();
    device_timeline_backfill();
    traffic_audit_init();
    signin_init();
    stats_thread_start();
    struct mg_mgr mgr;
    printf("OpenWrt Web 服务器启动，端口 80\n");

    mg_mgr_init(&mgr);
    if (mg_http_listen(&mgr, "http://0.0.0.0:80", fn, NULL) == NULL) {
        printf("无法监听端口 80\n");
        return 1;
    }

    time_t last_stats = 0;
    while (1) {
        mg_mgr_poll(&mgr, 1000);
    }

    mg_mgr_free(&mgr);
    return 0;
}