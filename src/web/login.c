#include "mongoose.h"
#include "route.h"

#include "login.h"
#include "cJSON.h"
#include "web_base.h"
#include "account.h"
#include "session.h"
#include "device.h"

ROUTE_POST("/login", web_handle_usr_login);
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

    if(ret == 0) {
        char token[TOKEN_LEN + 1];
        session_create(username, token, sizeof(token));
        char cookie_hdr[256];
        snprintf(cookie_hdr, sizeof(cookie_hdr),
                 "Set-Cookie: %s=%s; Path=/; Max-Age=%d; HttpOnly\r\n",
                 COOKIE_NAME, token, SESSION_EXPIRE);
        mg_http_reply(c, 200, cookie_hdr,
                      "<script>location.href='/main.html';</script>");
        return;

    } else if(ret == -1) {
        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>alert('此用户不存在！');history.back();</script>");
    } else if(ret == -2) {
        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>alert('密码错误！');history.back();</script>");
    }
}


ROUTE_POST("/register", web_handle_do_register);
void web_handle_do_register(struct mg_connection *c, struct mg_http_message *hm) {
    char username[ACCOUNT_MAX_NAME] = {0};
    char password[ACCOUNT_MAX_PWD] = {0};
    char confirm_pwd[ACCOUNT_MAX_PWD] = {0};

    // 读取表单数据
    get_form_var(hm, "username", username, sizeof(username));
    get_form_var(hm, "password", password, sizeof(password));
    get_form_var(hm, "confirm_pwd", confirm_pwd, sizeof(confirm_pwd));

    // 1. 两次密码不一致
    if (strcmp(password, confirm_pwd) != 0) {

        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>alert('两次输入密码不一致!！');history.back();</script>");
        return;
    }

    // 2. 用户已存在
    if (user_exist(username)) {
        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>alert('该用户已存在，请换其他用户名!');history.back();</script>");
        return;
    }

    // 3. 注册成功 → 跳转到设备选择页面
    user_register(username, password);
    mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
        "<script>alert('注册成功！请选择要绑定的设备');"
        "location.href='" CHOOSE_DEVICE_HTML "?username=%s';</script>",
        username);
}

ROUTE_POST("/bind_device", web_handle_do_register_choose_device);
void web_handle_do_register_choose_device(struct mg_connection *c, struct mg_http_message *hm) {
    char username[ACCOUNT_MAX_NAME] = {0};
    char mac[DEVICE_MAX_MAC] = {0};
    char hostname[DEVICE_MAX_NAME] = {0};

    get_form_var(hm, "username", username, sizeof(username));
    get_form_var(hm, "mac", mac, sizeof(mac));
    get_form_var(hm, "hostname", hostname, sizeof(hostname));

    if (username[0] == '\0' || mac[0] == '\0') {
        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>alert('参数错误！');history.back();</script>");
        return;
    }

    int ret = device_bind_save(username, mac, hostname);
    if (ret == 0) {
        printf("device bound: username='%s', mac='%s', hostname='%s'\n", username, mac, hostname);
        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>alert('设备绑定成功！下一步：上传头像');"
            "location.href='" UPLOAD_AVATAR_HTML "?username=%s';</script>",
            username);
    } else {
        mg_http_reply(c, 200, "Content-Type: text/html; charset=utf-8\r\n",
            "<script>alert('绑定失败，请重试！');history.back();</script>");
    }
}

