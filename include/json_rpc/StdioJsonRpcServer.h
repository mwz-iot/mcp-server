#pragma once

#include <iosfwd> //提前声明 istream / ostream 这些流类型 不是使用阶段 比iostream更加轻量化
#include <string>

#include "json_rpc/JsonRpc.h"

namespace mcp::json_rpc {
// StdioJsonRpcServer：stdio 传输层
// 1. 从 stdin 读取 Content-Length 格式的 JSON-RPC 请求
// 2. 调用 JsonRpcDispatcher 处理请求
// 3. 把 JSON-RPC 响应按照 Content-Length 格式写回 stdout

class StdioJsonRpcServer {
public:
  explicit StdioJsonRpcServer(JsonRpcDispatcher &dispatcher);
  // 自定义输入输出流
  StdioJsonRpcServer(JsonRpcDispatcher &dispatcher, std::istream &in,
                     std::ostream &out);
  // 启动stdio服务主循环
  // 会不断读取请求 处理请求 返回响应
  void Run();

private:
  // 从输入流读取一条完整的JSON-RPC消息体

  bool ReadMessage(std::string &out_body);
  void WriteMessage(const Json &message);
  //  去掉字符串左侧空格
  static std::string TrimLeft(std::string value);

  static std::string ToLower(std::string value);

  // JSON-RPC 分发器
  // 真正根据 method 调用 handler 的逻辑在 JsonRpcDispatcher 里
  JsonRpcDispatcher &dispatcher_;
  // 输入流，默认是 std::cin
  std::istream &in_;
  // 输出流，默认是 std::cout
  std::ostream &out_;
};
} // namespace mcp::json_rpc