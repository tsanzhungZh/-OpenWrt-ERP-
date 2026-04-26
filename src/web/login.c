#include "mongoose.h"
#include "route.h"

#include "login.h"
#include "cJSON.h"
#include "web_base.h"
#include "account.h"


void web_handle_usr_login(struct mg_connection *c, struct mg_http_message *hm){
    char username[ACCOUNT_MAX_NAME] = {0};
    char password[ACCOUNT_MAX_PWD] = {0};
    
    int u_len = get_form_var(hm, "username", username, sizeof(username));
    int p_len = get_form_var(hm, "password", password, sizeof(password));
    
    printf("extracted: username='%s' (len=%d), password='%s' (len=%d)\n",username, u_len, password, p_len);
    
    
    
    if (u_len == 0 || p_len == 0) {
        mg_http_reply(c, 400, "", "{\"error\":\"missing fields\"}");
        return;
    }

    int ret = user_login(username, password);
    printf("login ret=%d\n", ret);

    
    if(ret == 0) {
        // mg_http_serve_file(c, hm, WWW_ROOT LOGIN_HTML,
        //     "Content-Type: text/html; charset=utf-8\r\n");
        mg_http_reply(c, 400, "", "{\"error\":\"missing fields\"}");
    } else if(ret == -1) {
        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>alert('此用户不存在！');history.back();</script>");
    } else if(ret == -2) {
        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>alert('密码错误！');history.back();</script>");
    }
}
ROUTE_POST("/login", web_handle_usr_login);


void web_handle_do_register(struct mg_connection *c, struct mg_http_message *hm) {
    char username[ACCOUNT_MAX_NAME] = {0};
    char password[ACCOUNT_MAX_PWD] = {0};
    char confirm_pwd[ACCOUNT_MAX_PWD] = {0};

    // 读取表单数据
    mg_http_get_var(hm, "username", username, sizeof(username));
    mg_http_get_var(hm, "password", password, sizeof(password));
    mg_http_get_var(hm, "confirm_pwd", confirm_pwd, sizeof(confirm_pwd));

    // 1. 两次密码不一致
    if (strcmp(password, confirm_pwd) != 0) {
        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>history.back();setTimeout(()=>{showRegisterError('两次密码输入不一致！');},50);</script>");
        return;
    }

    // 2. 用户已存在
    if (user_exist(username)) {
        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>history.back();setTimeout(()=>{showRegisterError('该账户已注册！');},50);</script>");
        return;
    }

    // 3. 注册成功
    user_register(username, password);
    mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
        "<script>alert('注册成功！');location.href='/index.html';</script>");
}
ROUTE_POST("/register", web_handle_do_register);
