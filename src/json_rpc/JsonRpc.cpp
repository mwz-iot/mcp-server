#include <json_rpc/JsonRpc.h>

#include <stdexcept>
#include <utility>

#include "logger/Logger.h"

namespace mcp::json_rpc {

namespace { // 匿名命名空间 别的文件不能直接调用
bool IsValidId(const Json &id) {
  return id.is_string() || id.is_number_integer() || id.is_number_unsigned() ||
         id.is_null();
}

// 判断 params 是否合法
// JSON-RPC 的 params 可以是 object 或 array
bool IsValidParams(const Json &params) {
  return params.is_object() || params.is_array();
}
} // namespace
// 是否是通知
bool JsonRpcRequest::IsNotification() const { return !id.has_value(); }

JsonRpcResponse JsonRpcResponse::Success(Json id, Json result) {
  JsonRpcResponse response;

  response.id = std::move(id);
  response.result = std::move(result);

  return response;
}

JsonRpcResponse JsonRpcResponse::Error(Json id, int code,
                                       const std::string &message, Json data) {
  JsonRpcResponse response;

  response.id = std::move(id);

  JsonRpcError error;
  error.code = code;
  error.message = message;

  // 如果 data 不是 null，才加入 error.data 字段
  if (!data.is_null()) {
    error.data = std::move(data);
  }

  response.error = std::move(error);

  return response;
}
// JsonRpcError -> JSON
void to_json(Json &j, const JsonRpcError &error) {
  j = Json{{"code", error.code}, {"message", error.message}};

  if (error.data.has_value()) {
    j["data"] = error.data.value();
  }
}

// JSON -> JsonRpcError
void from_json(const Json &j, JsonRpcError &error) {
  error.code = j.at("code").get<int>();
  error.message = j.at("message").get<std::string>();

  if (j.contains("data")) {
    error.data = j.at("data");
  }
}
// JsonRpcRequest -> JSON
void to_json(Json &j, const JsonRpcRequest &request) {
  j = Json{{"jsonrpc", request.jsonrpc}, {"method", request.method}};

  // id 是可选字段
  // 有 id：普通 request
  // 没有 id：notification
  if (request.id.has_value()) {
    j["id"] = request.id.value();
  }

  // params 也是可选字段
  if (request.params.has_value()) {
    j["params"] = request.params.value();
  }
}

// JSON -> JsonRpcRequest
void from_json(const Json &j, JsonRpcRequest &request) {
  std::string error_message;

  if (!ValidateRequestJson(j, error_message)) {
    throw std::invalid_argument(error_message);
  }

  request.jsonrpc = j.at("jsonrpc").get<std::string>();
  request.method = j.at("method").get<std::string>();

  if (j.contains("id")) {
    request.id = j.at("id");
  }

  if (j.contains("params")) {
    request.params = j.at("params");
  }
}
// JsonRpcResponse -> JSON
void to_json(Json &j, const JsonRpcResponse &response) {
  j = Json{{"jsonrpc", response.jsonrpc}, {"id", response.id}};

  if (response.result.has_value()) {
    j["result"] = response.result.value();
  }

  if (response.error.has_value()) {
    j["error"] = response.error.value();
  }
}
// JSON -> JsonRpcResponse
void from_json(const Json &j, JsonRpcResponse &response) {
  if (!j.is_object()) {
    throw std::invalid_argument("JSON-RPC response must be an object");
  }

  if (!j.contains("jsonrpc") || j.at("jsonrpc") != "2.0") {
    throw std::invalid_argument("jsonrpc field must be \"2.0\"");
  }

  bool has_result = j.contains("result");
  bool has_error = j.contains("error");

  // result 和 error 必须二选一，不能同时有，也不能都没有
  if (has_result == has_error) {
    throw std::invalid_argument("response must contain either result or error");
  }

  response.jsonrpc = j.at("jsonrpc").get<std::string>();
  response.id = j.contains("id") ? j.at("id") : Json(nullptr);

  if (has_result) {
    response.result = j.at("result");
  }

  if (has_error) {
    response.error = j.at("error").get<JsonRpcError>();
  }
}
bool ValidateRequestJson(const Json &j, std::string &error_message) {
  if (!j.is_object()) {
    error_message = "JSON-RPC request must be an object";
    return false;
  }

  if (!j.contains("jsonrpc")) {
    error_message = "missing jsonrpc field";
    return false;
  }

  if (!j.at("jsonrpc").is_string() || j.at("jsonrpc") != "2.0") {
    error_message = "jsonrpc field must be \"2.0\"";
    return false;
  }

  if (!j.contains("method")) {
    error_message = "missing method field";
    return false;
  }

  if (!j.at("method").is_string()) {
    error_message = "method field must be string";
    return false;
  }

  if (j.at("method").get<std::string>().empty()) {
    error_message = "method field cannot be empty";
    return false;
  }

  if (j.contains("params") && !IsValidParams(j.at("params"))) {
    error_message = "params field must be object or array";
    return false;
  }

  if (j.contains("id") && !IsValidId(j.at("id"))) {
    error_message = "id field must be string, integer or null";
    return false;
  }

  return true;
}
//
std::optional<JsonRpcRequest> ParseRequest(const std::string &text,
                                           std::string &error_message) {
  try {
    Json j = Json::parse(text); // 字符串转化成JSON

    std::string validate_error;
    if (!ValidateRequestJson(j, validate_error)) {
      error_message = validate_error;
      MCP_LOG_ERROR("Invalid JSON-RPC request: {}", error_message);
      return std::nullopt;
    }

    JsonRpcRequest request = j.get<JsonRpcRequest>();

    MCP_LOG_DEBUG("Parse JSON-RPC request success, method: {}", request.method);

    return request;
  } catch (const std::exception &e) {
    error_message = e.what();
    MCP_LOG_ERROR("Parse JSON-RPC request failed: {}", error_message);
    return std::nullopt;
  }
}
void JsonRpcDispatcher::RegisterHandler(const std::string &method,
                                        Handler handler) {
  if (method.empty()) {
    throw std::invalid_argument("method cannot be empty");
  }

  handlers_[method] = std::move(handler);

  MCP_LOG_INFO("Register JSON-RPC handler: {}", method);
}
bool JsonRpcDispatcher::HasHandler(const std::string &method) const {
  return handlers_.find(method) != handlers_.end();
}
Json JsonRpcDispatcher::Call(const std::string &method,
                             const Json &params) const {
  auto it = handlers_.find(method);

  if (it == handlers_.end()) {
    throw std::runtime_error("method not found: " + method);
  }

  // 调用真正的处理函数
  return it->second(params);
}
// 收到 JsonRpcRequest
//         ↓
// 取 id，没有就 null
// 取 params，没有就 {}
//         ↓
// method 有没有注册？
//         ↓
// 没有注册
//     ↓
//     是 notification？ -> 不返回
//     不是 notification -> 返回 MethodNotFound 错误
//         ↓
// 有注册
//         ↓
// 调用 handler
//         ↓
// 执行成功
//     ↓
//     是 notification？ -> 不返回
//     不是 notification -> 返回 Success(result)
//         ↓
// 执行失败
//     ↓
//     参数错误 invalid_argument -> 返回 InvalidParams
//     其他错误 exception -> 返回 InternalError
std::optional<JsonRpcResponse>
JsonRpcDispatcher::Handle(const JsonRpcRequest &request) const {
  Json request_id = request.id.has_value() ? request.id.value() : Json(nullptr);
  Json params =
      request.params.has_value() ? request.params.value() : Json::object();

  // 方法不存在
  if (!HasHandler(request.method)) {
    MCP_LOG_WARN("JSON-RPC method not found: {}", request.method);

    // notification 不需要返回 response
    if (request.IsNotification()) {
      return std::nullopt;
    }

    return JsonRpcResponse::Error(request_id, error_code::MethodNotFound,
                                  "Method not found: " + request.method);
  }

  try {
    Json result = Call(request.method, params);

    // notification 执行完也不需要 response
    if (request.IsNotification()) {
      return std::nullopt;
    }

    return JsonRpcResponse::Success(request_id, result);
  } catch (const std::invalid_argument &e) {
    MCP_LOG_ERROR("JSON-RPC invalid params: {}", e.what());

    if (request.IsNotification()) {
      return std::nullopt;
    }

    return JsonRpcResponse::Error(request_id, error_code::InvalidParams,
                                  e.what());
  } catch (const std::exception &e) {
    MCP_LOG_ERROR("JSON-RPC internal error: {}", e.what());

    if (request.IsNotification()) {
      return std::nullopt;
    }

    return JsonRpcResponse::Error(request_id, error_code::InternalError,
                                  e.what());
  }
}

} // namespace mcp::json_rpc