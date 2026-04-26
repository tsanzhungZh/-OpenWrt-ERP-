#ifndef WEB_BASE_H
#define WEB_BASE_H

#define WEB_PORT 80

//拼接时使用宏特性自动拼接，中间保留空格
#define WWW_ROOT  "./www"
// 自定义各个页面的路径,
#define LOGIN_HTML     "/login.html"
#define REGISTER_HTML  "/register.html"
#define CHANGE_PWD_HTML "/change_pwd.html"
//例:WWW_ROOT LOGIN_HTML ,实际上是"./www/login.html"







#define WEB_LOG 0

#endif
