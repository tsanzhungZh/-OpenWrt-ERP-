# 506 考勤系统 — API 使用说明

## 1. 获取设备列表

| 项目 | 内容 |
|------|------|
| 请求方式 | `GET` |
| 访问 URL | `/api/devices` |
| API 原型 | `web_api_get_devices_info` |
| 功能描述 | 扫描局域网内所有已连接设备，返回 DHCP 租约及 ARP 表合并后的设备列表，仅包含 LAN 侧接口（排除 WAN 口上游设备） |

**示例响应**

```json
[
  {
    "mac": "aa:bb:cc:dd:ee:ff",
    "ip": "192.168.1.100",
    "hostname": "xiaomi-phone",
    "interface": "wlan0",
    "is_wifi": true,
    "online": true,
    "signal_dbm": -45,
    "rx_bytes": 1024000,
    "tx_bytes": 204800,
    "last_seen": 1700000000
  }
]
```

---

## 2. 上传头像

| 项目 | 内容 |
|------|------|
| 请求方式 | `POST` |
| 访问 URL | `/api/avatar/upload` |
| API 原型 | `web_api_avatar_upload` |
| Content-Type | `application/json` |
| 功能描述 | 用户上传头像图片（base64 编码），存入 `/etc/app_data/avatars/<用户名>`，同时保存 MIME 类型 |

**请求体**

```json
{
  "username": "zhangsan",
  "mime": "image/png",
  "data": "iVBORw0KGgoAAAANSUhEUgAA..."
}
```

| 字段 | 类型 | 必填 | 说明 |
|------|------|------|------|
| username | string | 是 | 用户名 |
| mime | string | 否 | 图片 MIME 类型，默认 `image/png` |
| data | string | 是 | 图片二进制数据的 base64 编码 |

**成功响应**

```json
{"ok": 1}
```

---

## 3. 获取头像

| 项目 | 内容 |
|------|------|
| 请求方式 | `GET` |
| 访问 URL | `/api/avatar?username=<用户名>` |
| API 原型 | `web_api_avatar_get` |
| 功能描述 | 根据用户名获取已上传的头像图片（原始二进制流），响应头自动设置正确的 `Content-Type` |

**查询参数**

| 参数 | 类型 | 必填 | 说明 |
|------|------|------|------|
| username | string | 是 | 用户名 |

**成功响应**

直接返回图片二进制数据（`Content-Type: image/png` 或相应 MIME）。

**失败响应**

- `404` — 头像不存在
- `400` — 缺少 username 参数

---

## 4. 获取当前会话信息

| 项目 | 内容 |
|------|------|
| 请求方式 | `GET` |
| 访问 URL | `/api/session/info` |
| API 原型 | `web_api_session_info` |
| 功能描述 | 根据 HttpOnly Cookie 中的 session token 获取当前登录用户的信息，包括用户名、头像 URL、绑定的设备信息 |

**请求头要求**

```
Cookie: session_token=<token>
```

**成功响应**

```json
{
  "username": "zhangsan",
  "avatar_url": "/api/avatar?username=zhangsan",
  "device": {
    "mac": "aa:bb:cc:dd:ee:ff",
    "hostname": "xiaomi-phone",
    "bind_time": 1700000000
  }
}
```

| 字段 | 类型 | 说明 |
|------|------|------|
| username | string | 当前登录用户名 |
| avatar_url | string | 头像图片 URL，前端可直接用作 `<img>` 的 `src` |
| device | object / null | 用户绑定的设备信息，未绑定则为 `null` |

**失败响应**

```json
{"error": "not logged in"}
```

---

## 5. 获取设备上线记录（审计）

| 项目 | 内容 |
|------|------|
| 请求方式 | `GET` |
| 访问 URL | `/api/audit` |
| API 原型 | `web_api_audit_list` |
| 功能描述 | 查询所有设备的上下线审计记录，包括上线时间、下线时间、当前在线状态。支持按 MAC 和按时间范围过滤 |

**查询参数（可选）**

| 参数 | 类型 | 说明 |
|------|------|------|
| mac | string | 按 MAC 地址过滤，只返回该设备的记录 |
| since | int | Unix 时间戳，只返回 `online_time >= since` 的记录 |

不传任何参数时返回全部记录。

**示例请求**

```
GET /api/audit
GET /api/audit?mac=aa:bb:cc:dd:ee:ff
GET /api/audit?since=1700000000
```

**示例响应**

```json
[
  {
    "mac": "aa:bb:cc:dd:ee:ff",
    "ip": "192.168.1.100",
    "hostname": "xiaomi-phone",
    "online_time": 1700000100,
    "offline_time": 1700003700,
    "last_seen": 1700003700,
    "online": false
  },
  {
    "mac": "11:22:33:44:55:66",
    "ip": "192.168.1.101",
    "hostname": "laptop",
    "online_time": 1700000200,
    "offline_time": 0,
    "last_seen": 1700006000,
    "online": true
  }
]
```

| 字段 | 类型 | 说明 |
|------|------|------|
| mac | string | 设备 MAC 地址 |
| ip | string | 设备 IP 地址 |
| hostname | string | 设备主机名 |
| online_time | int | 上线时间（Unix 时间戳） |
| offline_time | int | 下线时间（0 表示当前仍然在线） |
| last_seen | int | 最近一次观测到的时间 |
| online | bool | 当前是否在线 |

**数据来源**

每 30 秒后台自动扫描 `/tmp/dhcp.leases` 和 `/proc/net/arp`，对比变化后入库 `/etc/app_data/device_audit.db`。新设备出现自动记录上线，设备消失自动记录下线时间。

---

*文档更新日期：2026-05-15*