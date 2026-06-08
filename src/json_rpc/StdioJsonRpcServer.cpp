#include "json_rpc/StdioJsonRpcServer.h"

#include <algorithm>
#include <cctype> //判断一个字符是不是空格、是不是数字、是不是字母，或者把字符转小写
#include <iostream>
#include <stdexcept> //异常

#include "logger/Logger.h"

namespace mcp::json_rpc {

// 默认构造：使用 std::cin / std::cout
StdioJsonRpcServer::StdioJsonRpcServer(JsonRpcDispatcher &dispatcher)
    : StdioJsonRpcServer(dispatcher, std::cin, std::cout) {}

// 自定义输入输出流构造
StdioJsonRpcServer::StdioJsonRpcServer(JsonRpcDispatcher &dispatcher,
                                       std::istream &in, std::ostream &out)
    : dispatcher_(dispatcher), in_(in), out_(out) {}
//
std::string StdioJsonRpcServer::TrimLeft(std::string value) {
  const auto pos =
      value.find_first_not_of(" \t"); // 找到第一个不是空格不是tab的地方

  if (pos == std::string::npos) {
    return "";
  }

  return value.substr(pos);
}
// 把字符转成小写
std::string StdioJsonRpcServer::ToLower(std::string value) {
  std::transform(
      value.begin(), value.end(), value.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

  return value;
}
bool StdioJsonRpcServer::ReadMessage(std::string &out_body) {
  out_body.clear();

  std::string line;
  size_t content_length = 0;
  bool found_content_length = false;

  // 1. 先读取 header
  //
  // header 格式类似：
  // Content-Length: 56\r\n
  // \r\n
  while (std::getline(in_, line)) {
    // std::getline 会去掉 '\n'
    // 但是如果原始换行是 "\r\n"，line 末尾还会剩下 '\r'
    // 所以这里手动去掉 '\r'
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }

    // 空行表示 header 结束
    if (line.empty()) {
      break;
    }

    // header 一般是 key: value
    // 例如 Content-Length: 56
    const auto colon = line.find(':');
    // 如果没有冒号就跳过
    if (colon == std::string::npos) {
      continue;
    }
    // 拆分key和value;
    std::string key = line.substr(0, colon);
    std::string value = line.substr(colon + 1);

    key = ToLower(key);
    value = TrimLeft(value);

    if (key == "content-length") {
      try {
        // 把表示长度的字符串，转成真正的数字
        content_length = static_cast<size_t>(std::stoul(value));
        found_content_length = true;
      } catch (const std::exception &e) {
        MCP_LOG_ERROR("Invalid Content-Length: {}, error: {}", value, e.what());
        return false;
      }
    }
  }

  // 如果没有找到 Content-Length，说明这不是一条合法 stdio 消息
  if (!found_content_length) {
    if (in_.eof()) {
      return false;
    }

    MCP_LOG_ERROR("Missing Content-Length header");
    return false;
  }

  // 空 body 直接返回
  if (content_length == 0) {
    return true;
  }

  // 2. 根据 Content-Length 精确读取 JSON body
  //
  // 这里不能用 getline，因为 JSON body 可能是多行的。
  // 所以必须按字节读取。
  out_body.resize(content_length);

  size_t total_read = 0;

  while (total_read < content_length) {
    const std::streamsize to_read =
        static_cast<std::streamsize>(content_length - total_read);
    // 从 in_ 里面读取 to_read 个字节，
    // 写入 out_body 里面。
    in_.read(out_body.data() + total_read, to_read);
    // 获取实际读取的字数
    const std::streamsize just_read = in_.gcount();

    if (just_read <= 0) {
      break;
    }

    total_read += static_cast<size_t>(just_read);
  }

  if (total_read != content_length) {
    MCP_LOG_ERROR("Incomplete message: expected {} bytes, got {}",
                  content_length, total_read);
    return false;
  }

  MCP_LOG_DEBUG("Received stdio message: {} bytes", content_length);

  return true;
}
void StdioJsonRpcServer::WriteMessage(const Json &message) {
  // 1. JSON 对象转成字符串
  const std::string body = message.dump();

  // 2. Content-Length 是 body 的字节长度
  const size_t content_length = body.size();

  // 3. 按 stdio 协议写出
  //
  // 注意：
  // stdio 模式下 stdout 只能输出 JSON-RPC 协议消息，
  // 不能输出普通日志，否则 MCP Client 会解析失败。
  out_ << "Content-Length: " << content_length << "\r\n\r\n";
  out_ << body;
  out_.flush();

  MCP_LOG_DEBUG("Sent stdio message: {} bytes", content_length);
}
// Run() 就是 stdio JSON-RPC server 的主循环：
// 不断读取请求，解析请求，校验请求，交给 dispatcher 处理，再把响应写回去。
void StdioJsonRpcServer::Run() {
  MCP_LOG_INFO("StdioJsonRpcServer started");

  while (in_.good()) {
    std::string message_body;

    // 1. 从 stdin 读取一条完整消息
    if (!ReadMessage(message_body)) {
      // 没有消息 并且 输入结束了
      if (in_.eof()) {
        MCP_LOG_INFO("EOF reached, stdio server shutting down");
        break;
      }

      // 读取失败但不是 EOF，继续等下一条消息
      continue;
    }

    if (message_body.empty()) {
      continue;
    }

    try {
      // 2. JSON 字符串转 Json 对象
      Json request_json = Json::parse(message_body);

      // 3. 校验 JSON-RPC 请求格式
      std::string validate_error;
      // 请求格式不合法的 情况
      if (!ValidateRequestJson(request_json, validate_error)) {
        MCP_LOG_ERROR("Invalid JSON-RPC request: {}", validate_error);

        JsonRpcResponse error_response = JsonRpcResponse::Error(
            Json(nullptr), error_code::InvalidRequest, validate_error);

        Json response_json = error_response;
        WriteMessage(response_json);
        continue;
      }

      // 4. Json 对象转成 JsonRpcRequest
      JsonRpcRequest request = request_json.get<JsonRpcRequest>();

      MCP_LOG_DEBUG(
          "Received JSON-RPC request: method={}, id={}", request.method,
          request.id.has_value() ? request.id.value().dump() : "null");

      // 5. 交给 JSON-RPC 分发器处理
      auto response = dispatcher_.Handle(request);

      // 6. 普通 request 有 response
      // notification 没有 response
      if (response.has_value()) {
        Json response_json = response.value();
        WriteMessage(response_json);
      }
    } catch (const nlohmann::json::parse_error &e) {
      // 捕获 JSON 解析错误
      MCP_LOG_ERROR("JSON parse error: {}", e.what());

      JsonRpcResponse error_response = JsonRpcResponse::Error(
          Json(nullptr), error_code::ParseError, e.what());

      Json response_json = error_response;
      WriteMessage(response_json);
    } catch (const std::exception &e) {
      // 其他异常
      MCP_LOG_ERROR("Error processing stdio request: {}", e.what());

      JsonRpcResponse error_response = JsonRpcResponse::Error(
          Json(nullptr), error_code::InternalError, e.what());
      // 也写回去
      Json response_json = error_response;
      WriteMessage(response_json);
    }
  }

  MCP_LOG_INFO("StdioJsonRpcServer exiting");
}

} // namespace mcp::json_rpc