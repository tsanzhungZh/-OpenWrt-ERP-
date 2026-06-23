#ifndef __COUNT_H__
#define __COUNT_H__

//数据库路径：永久存储
#define USER_DB_PATH "/etc/app_data/user_account.db"

// 用户名/密码最大长度
#define ACCOUNT_MAX_NAME 64
#define ACCOUNT_MAX_PWD  64

// 用户数据结构
typedef struct {
    char username[ACCOUNT_MAX_NAME];
    char password[ACCOUNT_MAX_PWD];
}user_account_t;


/* 初始化数据库（如果文件不存在则创建） */
void user_db_init(void);
/* 用户注册：成功 0，用户已存在 -1，失败 -2 */
int user_register(const char *username, const char *password);
/* 用户登录：成功 0，用户不存在 -1，密码错误 -2 */
int user_login(const char *username, const char *password);
/* 检查用户是否存在：1 存在，0 不存在，-1 错误 */
int user_exist(const char *username);
/* 修改密码：成功 0，用户不存在 -1，旧密码错误 -2，保存失败 -3 */
int user_change_pwd(const char *username, const char *old_pwd, const char *new_pwd);

/* 获取注册用户总数 */
int user_get_count(void);
/* 删除用户：成功 0，用户不存在 -1，失败 -2 */
int user_delete(const char *username);
/* 列出所有用户（调用者需 free 返回的字符串） */
char* user_list_all(void);

#endif