#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>

#include "json_rpc/JsonRpc.h"

namespace mcp::json_rpc {
// HttpJsonRpcServer：HTTP 传输层
//
// 作用：
// 1. 启动 HTTP 服务
// 2. 监听 host + port
// 3. 接收 POST /jsonrpc 请求
// 4. 把 HTTP body 里的 JSON-RPC 请求交给 JsonRpcDispatcher 处理
// 5. 把 JSON-RPC 响应作为 HTTP response 返回
class HttpJsonRpcServer {
public:
  // SSE 回调类型
  //
  // send_event：用来发送一条 SSE 事件
  // 返回 true：保持连接
  // 返回 false：结束连接
  // SseCallback 是一个函数。
  // 它接收一个“发送事件的函数”作为参数。
  // 它返回 bool，表示是否继续保持 SSE 连接。
  using SseCallback =
      std::function<bool(const std::function<void(const std::string &)> &)>;

  explicit HttpJsonRpcServer(JsonRpcDispatcher &dispatcher);

  HttpJsonRpcServer(JsonRpcDispatcher &dispathcher, std::string host, int prot);

  ~HttpJsonRpcServer();
  // 启动HTTP服务 阻塞运行
  void Run();
  // 停止HTTP服务
  void Stop();
  // 注册SSE端点
  // 注册一个 SSE 接口路径，并指定当客户端访问这个路径时要执行的回调函数
  void RegisterSseEndpoint(const std::string &path, SseCallback callback);

private:
  // 处理 JSON-RPC 请求体
  //
  // 输入：HTTP request body
  // 输出：JSON-RPC response body
  std::string HandleRequest(const std::string &request_body);

private:
  // Pimpl：隐藏 cpp-httplib 的实现细节
  class Impl;
  std::unique_ptr<Impl> impl_;

  // JSON-RPC 分发器
  JsonRpcDispatcher &dispatcher_;

  // HTTP 监听地址
  std::string host_;

  // HTTP 监听端口
  int port_;

  // 服务是否正在运行
  std::atomic<bool> running_{false};
};
} // namespace mcp::json_rpc