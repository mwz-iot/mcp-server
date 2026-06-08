#include "json_rpc/HttpJsonRpcServer.h"

#include <ctime>
#include <exception>
#include <utility>

#include <httplib.h>

#include "logger/Logger.h"

namespace mcp::json_rpc {

namespace {
// 设置 HTTP 跨域响应头
//
// 主要作用：
// 如果后面浏览器前端访问这个 HTTP 接口，浏览器可能会有跨域限制。
// 加上这些 header 之后，浏览器访问会更方便。
void SetCorsHeaders(httplib::Response &res) {
  res.set_header("Access-Control-Allow-Origin", "*");
  res.set_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  res.set_header("Access-Control-Allow-Headers", "Content-Type");
}
// 把JsonRpcResponse 响应对象转化成JSON-RPC响应字符串
//  JsonRpcResponse 是 C++ 里的响应对象。
//  但是 HTTP 返回给客户端时，不能直接返回 C++ 对象，
//  必须返回字符串，所以这里把它转成 JSON-RPC响应字符串。
std::string ResposeToString(const JsonRpcResponse &response) {
  Json response_json = response;
  return response_json.dump();
}
// 创建JSON-RPC 错误响应字符串
std::string MakeErrorResponse(int code, const std::string &message) {
  JsonRpcResponse response =
      JsonRpcResponse::Error(Json(nullptr), code, message);
  return ResposeToString(response);
}
} // namespace

// Pimpl 内部实现类
//
// 头文件里只有：
// class Impl;
// std::unique_ptr<Impl> impl_;
//
// 真正的 httplib::Server 放在 cpp 文件里。
// 这样可以隐藏 cpp-httplib 的实现细节，
// 不让头文件直接依赖 httplib。
class HttpJsonRpcServer::Impl {
public:
  // cpp-httplib 提供的http server对象
  httplib::Server server;
};
// 默认构造函数
//
// 默认监听 0.0.0.0:8080。
// 0.0.0.0 表示监听本机所有网卡。
// 8080 是端口号。
HttpJsonRpcServer::HttpJsonRpcServer(JsonRpcDispatcher &dispatcher)
    : HttpJsonRpcServer(dispatcher, "0.0.0.0", 8080) {}
// 自定义 host 和 port 的构造函数
//
// 这里是 HTTP Server 初始化和路由注册的地方。
// 主要注册了：
// 1. POST /jsonrpc   JSON-RPC 核心接口
// 2. OPTIONS /jsonrpc 跨域预检接口
// 3. GET /health      健康检查接口
// 4. GET /            服务信息接口
HttpJsonRpcServer::HttpJsonRpcServer(JsonRpcDispatcher &dispatcher,
                                     std::string host, int port)
    : impl_(std::make_unique<Impl>()), dispatcher_(dispatcher),
      host_(std::move(host)), port_(port) {
  // HTTP 内部错误处理
  //
  // 当 httplib 内部出现错误时，会进入这里。
  // 这里返回一个 JSON-RPC 风格的错误响应。
  impl_->server.set_error_handler(
      [](const httplib::Request &, httplib::Response &res) {
        Json error_response = {
            {"jsonrpc", "2.0"},
            {"id", nullptr},
            {"error",
             {{"code", error_code::InternalError},
              {"message", "Internal server error"}}},
        };

        res.status = 500;
        res.set_content(error_response.dump(), "application/json");
      });
  // JSON-RPC 核心接口：POST /jsonrpc
  //
  // 客户端会通过 HTTP POST 把 JSON-RPC 请求发到这里。

  impl_->server.Post("/jsonrpc", [this](const httplib::Request &req,
                                        httplib::Response &res) {
    // 给响应加跨域 header
    SetCorsHeaders(res);

    try {
      // req.body 是 HTTP 请求体。
      // 里面放的就是 JSON-RPC 请求字符串。
      //
      // HandleRequest() 会负责：
      // 1. 解析 JSON-RPC 请求字符串
      // 2. 转成 JsonRpcRequest
      // 3. 调用 dispatcher_.Handle()
      // 4. 返回 JSON-RPC 响应字符串
      const std::string response_body = HandleRequest(req.body);

      // 如果 response_body 为空，
      // 说明这是 JSON-RPC notification 请求。
      //
      // notification 请求没有 id，
      // 按照 JSON-RPC 规则，服务端不需要返回响应内容。
      if (response_body.empty()) {
        res.status = 204;
        return;
      }

      // 正常响应
      //
      // response_body 是 JSON-RPC 响应字符串，
      // 通过 HTTP response 返回给客户端。
      res.status = 200;
      res.set_content(response_body, "application/json");
    } catch (const std::exception &e) {
      // 兜底异常处理，防止 HTTP 服务直接崩溃
      MCP_LOG_ERROR("Error handling HTTP JSON-RPC request: {}", e.what());

      res.status = 500;
      res.set_content(MakeErrorResponse(error_code::InternalError, e.what()),
                      "application/json");
    }
  });
  // OPTIONS /jsonrpc
  //
  // 浏览器跨域时，可能会先发送 OPTIONS 预检请求。
  // 这里返回 204，表示允许浏览器继续访问 POST /jsonrpc。
  impl_->server.Options("/jsonrpc",
                        [](const httplib::Request &, httplib::Response &res) {
                          SetCorsHeaders(res);
                          res.status = 204;
                        });

  // GET /health
  //
  // 健康检查接口。
  // 作用是快速判断 HTTP 服务是否正常启动。
  //
  // 测试命令：
  // curl http://localhost:8080/health
  impl_->server.Get("/health",
                    [](const httplib::Request &, httplib::Response &res) {
                      Json health = {
                          {"status", "ok"},
                          {"service", "mcp-http-jsonrpc"},
                          {"timestamp", std::time(nullptr)},
                      };

                      res.status = 200;
                      res.set_content(health.dump(), "application/json");
                    });
  // GET /
  //
  // 根路径接口。
  // 作用是返回当前 HTTP Server 的基本信息。
  //
  // 测试命令：
  // curl http://localhost:8080/
  impl_->server.Get("/", [](const httplib::Request &, httplib::Response &res) {
    Json endpoints =
        Json::array({Json{{"path", "/jsonrpc"}, {"method", "POST"}},
                     Json{{"path", "/health"}, {"method", "GET"}},
                     Json{{"path", "/"}, {"method", "GET"}}});

    Json info = {
        {"service", "MCP HTTP JSON-RPC Server"},
        {"version", "1.0.0"},
        {"endpoints", endpoints},
    };

    res.status = 200;
    res.set_content(info.dump(2), "application/json");
  });
}
HttpJsonRpcServer::~HttpJsonRpcServer() { Stop(); }

// 启动Http Server服务
//  listen() 是阻塞函数。
//  程序执行到这里后，会一直等待 HTTP 请求。
//  直到服务被 stop() 停止。
void HttpJsonRpcServer::Run() {
  running_ = true;
  MCP_LOG_INFO("HTTP JSON-RPC server listening on {}:{}", host_, port_);
  // 真正启动 HTTP 服务，监听 host 和 port。
  const bool ok = impl_->server.listen(host_.c_str(), port_);

  if (!ok) {
    MCP_LOG_ERROR("Failed to start HTTP server on {}:{}", host_, port_);
  }
  running_ = false;
}
// 停止Http Server
//  running_ 是 atomic<bool>，表示服务是否正在运行。
//  使用 atomic 是为了在多线程情况下安全读写这个状态。
void HttpJsonRpcServer::Stop() {
  if (running_) {
    MCP_LOG_INFO("Stopping HTTP JSON-RPC server");

    impl_->server.stop();

    running_ = false;
  }
}

// 注册 SSE端点
//  SSE：Server-Sent Events，服务端事件流。
// 持续让服务端给客户端推送信息
//  path：接口路径，比如 /sse/events
//  callback：客户端连接后执行的回调函数 这两个是重点
void HttpJsonRpcServer::RegisterSseEndpoint(const std::string &path,
                                            SseCallback callback) {
  impl_->server.Get(
      path, [callback](const httplib::Request &, httplib::Response &res) {
        // SSE 响应类型固定是 text/event-stream
        res.set_header("Content-Type", "text/event-stream");
        res.set_header("Cache-Control", "no-cache");
        res.set_header("Connection", "keep-alive");
        res.set_header("Access-Control-Allow-Origin", "*");

        // 有些代理服务器会缓冲响应。
        // 这个 header 是提示不要缓冲 SSE 数据。
        res.set_header("X-Accel-Buffering", "no");

        // 设置分块响应。
        //
        // 普通 HTTP 响应一般是一次性返回完整内容。
        // SSE 是一段一段持续发送数据，
        // 所以这里使用 chunked content provider。
        res.set_chunked_content_provider(
            "text/event-stream",
            // sink 数据进入口
            [callback](size_t, httplib::DataSink &sink) {
              // send_event 是真正发送 SSE 消息的函数。
              //
              // SSE 的格式要求是：
              // data: 内容
              // 空行
              //
              // 所以这里拼成：
              // data: xxx\n\n
              auto send_event = [&sink](const std::string &data) {
                const std::string event = "data: " + data + "\n\n";
                sink.write(event.c_str(), event.size());
              };

              // 执行外部传进来的回调函数。
              // 外部 callback 可以通过 send_event 发送消息
              // callback 里面可以调用：
              // send_event("hello");
              //
              // 这样客户端就能收到 SSE 消息。
              const bool keep_alive = callback(send_event);

              // 如果 callback 返回 false，
              // 表示这次 SSE 推送结束，关闭响应流。
              if (!keep_alive) {
                sink.done();
              }

              return keep_alive;
            });
      });
}
// 处理 HTTP request body 里的 JSON-RPC 请求
//
// 这是 HTTP + JSON-RPC 的核心函数。
//
// 它的完整作用是：
// 1. 接收 req.body 中的 JSON-RPC 请求字符串
// 2. 解析成 Json 对象
// 3. 校验 JSON-RPC 请求格式
// 4. 转成 JsonRpcRequest C++ 请求对象
// 5. 调用 dispatcher_.Handle(request)
// 6. 得到 JsonRpcResponse C++ 响应对象
// 7. 转成 JSON-RPC 响应字符串返回
std::string HttpJsonRpcServer::HandleRequest(const std::string &request_body) {
  MCP_LOG_DEBUG("HTTP JSON-RPC request body: {}", request_body);

  try {
    // 第一步：把 JSON-RPC 请求字符串解析成 Json 对象。
    //
    // request_body 原来是字符串：
    // {"jsonrpc":"2.0","method":"echo","params":{"message":"hello"},"id":1}
    //
    // Json::parse 后，就变成 C++ 里可以访问字段的 Json 对象。
    Json request_json = Json::parse(request_body);

    // 情况一：批量请求
    //
    // JSON-RPC 支持一次发送多个请求。
    // 批量请求的格式是数组：
    //
    // [
    //   {"jsonrpc":"2.0","method":"echo","params":{"message":"a"},"id":1},
    //   {"jsonrpc":"2.0","method":"echo","params":{"message":"b"},"id":2}
    // ]
    if (request_json.is_array()) {
      if (request_json.empty()) {
        return MakeErrorResponse(error_code::InvalidRequest,
                                 "empty batch request");
      }

      // 用数组保存每个请求对应的响应
      Json batch_response = Json::array();

      // 遍历批量请求中的每一个 JSON-RPC 请求
      for (const auto &single_request_json : request_json) {
        std::string validate_error;

        // 校验单个请求是否合法
        if (!ValidateRequestJson(single_request_json, validate_error)) {
          JsonRpcResponse error_response = JsonRpcResponse::Error(
              Json(nullptr), error_code::InvalidRequest, validate_error);

          Json error_json = error_response;
          batch_response.push_back(error_json);
          continue;
        }

        // 把 Json 对象转换成 JsonRpcRequest 请求对象。
        //
        // JsonRpcRequest 里面会存：
        // method、params、id 等字段。
        JsonRpcRequest request = single_request_json.get<JsonRpcRequest>();

        // 把请求交给 dispatcher 处理。
        //
        // dispatcher 会根据 request.method 找到对应 handler，
        // 然后把 request.params 传进去执行。
        auto response = dispatcher_.Handle(request);

        // 如果有响应，就放入 batch_response。
        //
        // notification 请求没有 id，
        // 所以 dispatcher 可能返回空。
        if (response.has_value()) {
          Json response_json = response.value();
          batch_response.push_back(response_json);
        }
      }

      // 如果 batch 里面全是 notification，
      // 那么整个 batch 也没有响应内容。
      if (batch_response.empty()) {
        return "";
      }

      // 返回批量响应字符串
      return batch_response.dump();
    }

    // 情况二：单个 JSON-RPC 请求
    std::string validate_error;

    // 校验请求格式是否符合 JSON-RPC 规则。
    //
    // 比如：
    // 1. jsonrpc 是否是 "2.0"
    // 2. method 是否存在
    // 3. method 是否是字符串
    if (!ValidateRequestJson(request_json, validate_error)) {
      return MakeErrorResponse(error_code::InvalidRequest, validate_error);
    }

    // 把 Json 对象转成 JsonRpcRequest 请求对象。
    //
    // 转换后可以这样访问：
    // request.method
    // request.params
    // request.id
    JsonRpcRequest request = request_json.get<JsonRpcRequest>();

    // 核心处理：
    //
    // dispatcher_.Handle() 接收 JsonRpcRequest，
    // 根据 method 找 handler，
    // 执行 handler，
    // 最后生成 JsonRpcResponse。
    auto response = dispatcher_.Handle(request);

    // 如果 response 没有值，说明是 notification 请求。
    // notification 请求不返回响应。
    if (!response.has_value()) {
      return "";
    }

    // 把 JsonRpcResponse 转成 Json 对象，
    // 再 dump 成 JSON-RPC 响应字符串。
    Json response_json = response.value();
    return response_json.dump();
  } catch (const nlohmann::json::parse_error &e) {
    // JSON 解析错误。
    //
    // 比如客户端发来的 JSON 少了括号、逗号写错，
    // Json::parse() 就会抛出 parse_error。
    MCP_LOG_ERROR("HTTP JSON parse error: {}", e.what());

    return MakeErrorResponse(error_code::ParseError, e.what());
  } catch (const std::exception &e) {
    // 其他异常兜底处理。
    //
    // 比如 handler 内部抛异常，
    // 或者 get<JsonRpcRequest>() 转换失败。
    MCP_LOG_ERROR("HTTP request processing error: {}", e.what());

    return MakeErrorResponse(error_code::InternalError, e.what());
  }
}

} // namespace mcp::json_rpc
