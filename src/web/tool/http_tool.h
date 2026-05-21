#ifndef _HTTP_TOOL_H_
#define _HTTP_TOOL_H_
/**
 * 从 HTTP 请求中提取表单参数（支持 GET/POST）
 * @param hm        mongoose 解析的消息
 * @param name      要提取的参数名
 * @param out       输出缓冲区
 * @param out_size  缓冲区大小
 * @return          实际写入的字节数（不含 '\0'），失败返回 0
 */
int get_form_var(struct mg_http_message *hm, const char *name,char *out, int out_size);


//根据路径提供文件服务
void serve_simple_file(struct mg_connection *c, const char *path);













#endif