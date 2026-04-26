#pragma once
#include "mongoose.h"

// 核心：无分号、无语法歧义，OpenWrt专用
#define ROUTE_SECTION __attribute__((section(".rodata.service_routes"), used, aligned(4)))


// 函数指针定义
typedef void (*route_handler_t)(struct mg_connection *c, struct mg_http_message *hm);

// 路由结构体：顺序 uri, method, handler
typedef struct {
    const char *uri;
    const char *method;
    route_handler_t handler;
} route_t;

// 🔥 关键修复：改用【顺序初始化】，抛弃 .uri= 语法（老GCC必兼容）
#define ROUTE_METHOD(m, u, f) \
    static route_t ROUTE_SECTION __route_##f = {u, m, f}

// 
#define ROUTE_GET(uri, func)   ROUTE_METHOD("GET", uri, func)
#define ROUTE_POST(uri, func)  ROUTE_METHOD("POST", uri, func)

//新增！支持所有其他 HTTP 方法
#define ROUTE_PUT(uri, func)    ROUTE_METHOD("PUT",    uri, func)  // 修改数据
#define ROUTE_DELETE(uri, func) ROUTE_METHOD("DELETE", uri, func)  // 删除数据
#define ROUTE_HEAD(uri, func)   ROUTE_METHOD("HEAD",   uri, func)  // 仅获取响应头
#define ROUTE_OPTIONS(uri, func) ROUTE_METHOD("OPTIONS", uri, func)// 跨域预检
#define ROUTE_PATCH(uri, func)  ROUTE_METHOD("PATCH",  uri, func)  // 局部修改