#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "cJSON.h"
#include "account.h"   // 你的头文件

/* 递归创建目录，类似 mkdir -p */
static int mkdir_p(const char *path, mode_t mode) {
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    if (tmp[len - 1] == '/') tmp[len - 1] = 0;

    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
    return 0;
}

/* 内部辅助：从文件加载 JSON 数组，失败返回 NULL */
static cJSON* load_db(void) {
    FILE *fp = fopen(USER_DB_PATH, "r");
    if (!fp) {
        return cJSON_CreateArray();
    }

    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len <= 0) {
        fclose(fp);
        return cJSON_CreateArray();
    }

    char *buf = (char*)malloc(len + 1);
    if (!buf) {
        fclose(fp);
        return cJSON_CreateArray();
    }

    size_t read_len = fread(buf, 1, len, fp);
    buf[read_len] = '\0';
    fclose(fp);

    cJSON *root = cJSON_Parse(buf);
    free(buf);

    if (!root || !cJSON_IsArray(root)) {
        if (root) cJSON_Delete(root);
        return cJSON_CreateArray();
    }
    return root;
}

/* 内部辅助：保存 JSON 数组到文件，成功返回 0，失败返回 -1 */
static int save_db(cJSON *arr) {
    // 确保父目录存在
    const char *last_slash = strrchr(USER_DB_PATH, '/');
    if (last_slash) {
        char dir[256];
        size_t len = last_slash - USER_DB_PATH;
        strncpy(dir, USER_DB_PATH, len);
        dir[len] = '\0';
        if (mkdir_p(dir, 0755) != 0) {
            printf("Cannot create directory: %s\n", dir);
            return -1;
        }
    }

    FILE *fp = fopen(USER_DB_PATH, "w");
    if (!fp) return -1;

    char *str = cJSON_Print(arr);
    if (!str) {
        fclose(fp);
        return -1;
    }

    fputs(str, fp);
    fclose(fp);
    free(str);
    return 0;
}

/* 内部辅助：根据用户名查找，返回对应的 cJSON 对象，未找到返回 NULL */
static cJSON* find_user(cJSON *arr, const char *username) {
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, arr) {
        cJSON *uname = cJSON_GetObjectItem(item, "username");
        if (uname && cJSON_IsString(uname) && strcmp(uname->valuestring, username) == 0) {
            return item;
        }
    }
    return NULL;
}

/* 初始化数据库（如果文件不存在则创建） */
void user_db_init(void) {
    // 先确保父目录存在
    const char *last_slash = strrchr(USER_DB_PATH, '/');
    if (last_slash) {
        char dir[256];
        size_t len = last_slash - USER_DB_PATH;
        strncpy(dir, USER_DB_PATH, len);
        dir[len] = '\0';
        mkdir_p(dir, 0755);
    }

    FILE *fp = fopen(USER_DB_PATH, "r");
    if (!fp) {
        cJSON *arr = cJSON_CreateArray();
        if (save_db(arr) == -1) {
            printf("database init error!\n");
            cJSON_Delete(arr);
            return;
        }
        cJSON_Delete(arr);
    } else {
        fclose(fp);
    }
    printf("database init success!\n");
}

/* 检查用户是否存在：1 存在，0 不存在，-1 错误 */
int user_exist(const char *username) {
    cJSON *arr = load_db();
    if (!arr) return -1;
    cJSON *user = find_user(arr, username);
    int ret = (user != NULL) ? 1 : 0;
    cJSON_Delete(arr);
    return ret;
}

/* 用户注册：成功 0，用户已存在 -1，失败 -2 */
int user_register(const char *username, const char *password) {
    // 防止空用户名或密码
    if (username == NULL || username[0] == '\0' ||
        password == NULL || password[0] == '\0') {
        printf("register fail: empty username or password\n");
        return -2;
    }

    cJSON *arr = load_db();
    if (!arr) return -2;

    if (find_user(arr, username) != NULL) {
        printf("register fail: user '%s' already exists\n", username);
        cJSON_Delete(arr);
        return -1;
    }

    cJSON *new_user = cJSON_CreateObject();
    cJSON_AddStringToObject(new_user, "username", username);
    cJSON_AddStringToObject(new_user, "password", password);
    cJSON_AddItemToArray(arr, new_user);

    int ret = save_db(arr);
    cJSON_Delete(arr);
    printf("register result: %d for user '%s'\n", ret == 0 ? 0 : -2, username);
    return (ret == 0) ? 0 : -2;
}

/* 用户登录：成功 0，用户不存在 -1，密码错误 -2 */
int user_login(const char *username, const char *password) {
    printf("--- user_login: username='%s', password='%s' ---\n", username, password);

    cJSON *arr = load_db();
    if (!arr) {
        printf("load_db failed\n");
        return -1;
    }

    int arr_size = cJSON_GetArraySize(arr);
    printf("db user count: %d\n", arr_size);

    cJSON *user = find_user(arr, username);
    if (!user) {
        printf("user '%s' not found\n", username);
        cJSON_Delete(arr);
        return -1;
    }

    cJSON *pwd = cJSON_GetObjectItem(user, "password");
    printf("found user, stored password='%s'\n", pwd ? pwd->valuestring : "NULL");

    if (pwd && cJSON_IsString(pwd) && strcmp(pwd->valuestring, password) == 0) {
        printf("password match, login success\n");
        cJSON_Delete(arr);
        return 0;
    }

    printf("password mismatch, login fail\n");
    cJSON_Delete(arr);
    return -2;
}

/* 修改密码：成功 0，用户不存在 -1，旧密码错误 -2，保存失败 -3 */
int user_change_pwd(const char *username, const char *old_pwd, const char *new_pwd) {
    cJSON *arr = load_db();
    if (!arr) return -1;

    cJSON *user = find_user(arr, username);
    if (!user) {
        cJSON_Delete(arr);
        return -1;
    }

    cJSON *pwd = cJSON_GetObjectItem(user, "password");
    if (!pwd || !cJSON_IsString(pwd) || strcmp(pwd->valuestring, old_pwd) != 0) {
        cJSON_Delete(arr);
        return -2;
    }

    cJSON_ReplaceItemInObject(user, "password", cJSON_CreateString(new_pwd));
    int ret = save_db(arr);
    cJSON_Delete(arr);
    return (ret == 0) ? 0 : -3;
}

int user_get_count(void) {
    cJSON *arr = load_db();
    if (!arr) return 0;
    int count = cJSON_GetArraySize(arr);
    cJSON_Delete(arr);
    return count;
}

int user_delete(const char *username) {
    if (!username || username[0] == '\0') return -2;

    cJSON *arr = load_db();
    if (!arr) return -2;

    int idx = 0;
    cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        cJSON *u = cJSON_GetObjectItem(item, "username");
        if (u && cJSON_IsString(u) && strcmp(u->valuestring, username) == 0) {
            cJSON_DeleteItemFromArray(arr, idx);
            int ret = save_db(arr);
            cJSON_Delete(arr);
            return (ret == 0) ? 0 : -2;
        }
        idx++;
    }

    cJSON_Delete(arr);
    return -1;
}

char* user_list_all(void) {
    cJSON *arr = load_db();
    if (!arr) return NULL;

    cJSON *result = cJSON_CreateArray();
    cJSON *item;
    cJSON_ArrayForEach(item, arr) {
        cJSON *u = cJSON_GetObjectItem(item, "username");
        if (!u || !cJSON_IsString(u)) continue;

        cJSON *obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "username", u->valuestring);
        cJSON_AddItemToArray(result, obj);
    }

    char *json = cJSON_Print(result);
    cJSON_Delete(result);
    cJSON_Delete(arr);
    return json;
}