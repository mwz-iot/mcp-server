#pragma once

#include <functional>
#include <optional> //处理可选字段的
#include <string>
#include <unordered_map>

#include <nlohmann/json.hpp>

namespace mcp::json_rpc {

using Json = nlohmann::json;

namespace error_code {
constexpr int ParseError = -32700;     // JSON 解析失败
constexpr int InvalidRequest = -32600; // 请求格式不合法
constexpr int MethodNotFound = -32601; // 方法不存在
constexpr int InvalidParams = -32602;  // 参数不合法
constexpr int InternalError = -32603;  // 服务端内部错误
} // namespace error_code
// json-rpc错误对象
struct JsonRpcError {
  int code = error_code::InternalError; // 错误码
  std::string message;                  // 错误信息
  std::optional<Json> data;             // 可选的错误附加信息
};

// json-rpc请求对象
struct JsonRpcRequest {
  std::string jsonrpc = "2.0"; // 固定版本号
  std::optional<Json> id;      // 有 id 是请求，没有 id 是通知
  std::string method;          // 方法名
  std::optional<Json> params;  // 可选参数

  // 判断这个请求是不是通知
  // 没有 id 就是 notification
  bool IsNotification() const;
};
// json相应对象
struct JsonRpcResponse {
  std::string jsonrpc = "2.0";       // 固定版本号
  Json id = nullptr;                 // 对应请求的 id
  std::optional<Json> result;        // 成功结果
  std::optional<JsonRpcError> error; // 失败错误

  // 创建成功响应
  static JsonRpcResponse Success(Json id, Json result);

  // 创建错误响应
  static JsonRpcResponse Error(Json id, int code, const std::string &message,
                               Json data = nullptr);
};

// nlohmann-json 会自动查找这些函数
// 作用：C++ 对象 -> JSON
void to_json(Json &j, const JsonRpcError &error);
void to_json(Json &j, const JsonRpcRequest &request);
void to_json(Json &j, const JsonRpcResponse &response);

// 作用：JSON -> C++ 对象
void from_json(const Json &j, JsonRpcError &error);
void from_json(const Json &j, JsonRpcRequest &request);
void from_json(const Json &j, JsonRpcResponse &response);

// 校验一个 JSON 是否是合法的 JSON-RPC request
bool ValidateRequestJson(const Json &j, std::string &error_message);

std::optional<JsonRpcRequest>
ParseRequest(const std::string &text,
             std::string &error_message); // 可能返回一个JsonRpcRequest
                                          // 也可能什么都不返回 选择性返回

// JSON-RPC 分发器
// 作用：根据 method 找到对应的处理函数
// handler 就是某个 method 对应的处理函数。
// Dispatcher 根据 method 找到 handler，handler 接收
// params，执行具体逻辑，然后返回 result。
class JsonRpcDispatcher {
public:
  // Handler 表示一个方法处理函数
  // 输入：params
  // 输出：result
  using Handler = std::function<Json(const Json &params)>;

  // 注册方法
  // 例如：RegisterHandler("echo", 函数)
  void RegisterHandler(const std::string &method, Handler handler);

  // 判断某个 method 是否已经注册
  bool HasHandler(const std::string &method) const;

  // 直接调用某个 method
  Json Call(const std::string &method, const Json &params) const;

  // 处理一个完整的 JSON-RPC request
  // 如果是普通 request，返回 response
  // 如果是 notification，不返回 response
  std::optional<JsonRpcResponse> Handle(const JsonRpcRequest &request) const;

private:
  // 保存 method -> handler 的映射关系
  std::unordered_map<std::string, Handler> handlers_;
};

} // namespace mcp::json_rpc