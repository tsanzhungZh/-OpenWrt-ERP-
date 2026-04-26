#include "mongoose.h"
#include "route.h"

#include "login.h"
#include "web_base.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>

#include "account.h"
//@usr qwen3.6max glm5.1 glm5-turbor deepseek



// 链接器自动生成路由表字段起始与终止地址
extern route_t __start_service_routes;
extern route_t __stop_service_routes;


// Mongoose 事件处理函数（总分发器）
static void fn(struct mg_connection *c, int ev, void *ev_data, void *fn_data) {
    // 只处理HTTP请求
    if (ev == MG_EV_HTTP_MSG) {
        struct mg_http_message *hm = (struct mg_http_message *)ev_data;
        route_t *start = &__start_service_routes;
        route_t *stop  = &__stop_service_routes;
        printf("__start = %p\n", start);
        printf("__stop  = %p\n", stop);
        
        for (route_t *r = start; r < stop; r++) {
            // 防御：检测明显非法的指针（小于 0x10000 肯定是野指针）
            printf("new matching%p\n",&r);
            if ((uintptr_t)r->uri < 0x10000 || (uintptr_t)r->method < 0x10000) {
                printf("CORRUPTED entry at %p, skip\n", r);
                continue;
            }
            printf("%p no CORRUPTED\n",&r);
            if (r->uri == NULL || r->method == NULL) {
                printf("NULL field at %p\n", r);
                continue;
            }
            
            printf("trying match: %s %s\n", r->uri, r->method);
            if (mg_match(hm->uri, mg_str(r->uri), NULL) &&
            mg_match(hm->method, mg_str(r->method), NULL)) {
                printf("before handler\n");
                if (r->handler) {
                    printf("calling handler at %p, expected around %p\n", r->handler, web_handle_usr_login);
                    if ((uintptr_t)r->handler < 0x10000 || (uintptr_t)r->handler > 0xFFFFFFFF) {
                        printf("FATAL: handler pointer corrupted!\n");
                        return;
                    }
                    
                    r->handler(c, hm);
                }

                
                return;
            }
        }

        printf("nothing match request -> serve static files\n");
        // 没有匹配到任何路由 → 返回指定的静态网页路径
        struct mg_http_serve_opts opts = {
            .root_dir = WWW_ROOT  // 指定文件在 /www 目录下
        };
        // 自动根据URL返回对应文件
        //mg_http_serve_dir(c, hm, &opts);
        mg_http_reply(c, 404, "", "Not Found");
    }
    (void)fn_data; // 忽略未使用参数
}


static void fn2(struct mg_connection *c, int ev, void *ev_data) {
    if (ev == MG_EV_HTTP_MSG) {
        struct mg_http_message *hm = (struct mg_http_message *)ev_data;

        // 1. 访问根目录
        if (mg_match(hm->uri, mg_str("/"), NULL)) {
            struct mg_http_serve_opts opts = { .root_dir = WWW_ROOT };
            mg_http_serve_dir(c, hm, &opts);
            return;
        }else if (mg_match(hm->uri, mg_str("/base.css"), NULL)){
            struct mg_http_serve_opts opts = { .root_dir = WWW_ROOT };
            mg_http_serve_dir(c, hm, &opts);
            return;
        }

        // 统一在开头声明变量，避免重复定义和作用域问题
        char username[128] = {0};
        char password[128] = {0};
        char msg[256] = {0};
        char op[32] = {0};

        // 2. 处理 /submit 路径
        if (mg_match(hm->uri, mg_str("/submit"), NULL) && mg_match(hm->method, mg_str("POST"), NULL)) {
            mg_http_get_var(&hm->body, "username", username, sizeof(username));
            mg_http_get_var(&hm->body, "password", password, sizeof(password));

            mg_http_reply(c, 200, "Content-Type: text/html\r\n",
                "<h1>C 后端已收到</h1><p>账户：%s</p><p>密码：%s</p><a href='/'>返回</a>",
                username, password);
            return;
        }

        // 3. 处理 /login 路径
        if (mg_match(hm->uri, mg_str("/login"), NULL) && mg_match(hm->method, mg_str("POST"), NULL)) {
            
            // 获取操作类型 op (login 或 register)
            mg_http_get_var(&hm->body, "op", op, sizeof(op));

            // 【修复】mg_match 的第一个参数必须是 struct mg_str，所以要用 mg_str(op) 包装
            if (mg_match(mg_str(op), mg_str("register"), NULL)) {
                // 这里处理注册逻辑
                printf("正在处理注册请求...\n");
            } 
            else if (mg_match(mg_str(op), mg_str("login"), NULL)) {
                // 【修复】先获取数据，再打印和调用函数
                mg_http_get_var(&hm->body, "username", username, sizeof(username));
                mg_http_get_var(&hm->body, "password", password, sizeof(password));
                
                printf("client login request：%s，密码：%s\n", username, password);

                // 【注意】确保 login.h 里声明了 void login(char *u, char *p);
                //login(username, password);
            }
            
            mg_http_reply(c, 200, "Content-Type: application/json\r\n", "{\"result\": \"ok\"}");
        }
        //
        struct mg_http_serve_opts opts = { .root_dir = WWW_ROOT };
        mg_http_serve_dir(c, hm, &opts);
    }
}

int main() {

    
    user_db_init();

    struct mg_mgr mgr;
    printf("OpenWrt Web 服务器启动，端口 80\n");

    mg_mgr_init(&mgr);
    // 监听 0.0.0.0:80
    if (mg_http_listen(&mgr, "http://0.0.0.0:80", fn, NULL) == NULL) {
        printf("无法监听端口 80\n");
        return 1;
    }

    while (1) {
        mg_mgr_poll(&mgr, 1000);
    }

    mg_mgr_free(&mgr);
    return 0;
}