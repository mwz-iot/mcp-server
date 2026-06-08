#include <atomic>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "json_rpc/HttpJsonRpcServer.h"
#include "json_rpc/JsonRpc.h"
#include "json_rpc/StdioJsonRpcServer.h"
#include "logger/Logger.h"
#include "mcp/McpServer.h"

namespace {

using Json = mcp::Json;

// 全局运行标志，用于 Ctrl+C 优雅退出
std::atomic<bool> g_running{true};

// HTTP Server 指针，信号处理时用于停止 HTTP 服务
std::unique_ptr<mcp::json_rpc::HttpJsonRpcServer> g_http_server{nullptr};

// 命令行配置
struct AppOptions {
  std::string mode{"http"};
  std::string host{"0.0.0.0"};
  int port{8080};
  std::string config_file;
  std::string log_level{"debug"};
};

// Ctrl+C / kill 信号处理
void SignalHandler(int signal) {
  std::cerr << "\nReceived signal " << signal << ", shutting down..."
            << std::endl;

  g_running = false;

  if (g_http_server) {
    g_http_server->Stop();
  }
}

// 打印帮助信息
void PrintUsage(const char *program_name) {
  std::cout << "Usage: " << program_name << " [OPTIONS]\n"
            << "Options:\n"
            << "  --mode MODE      Server mode: http, stdio, or both "
               "(default: http)\n"
            << "  --config FILE    Configuration file path\n"
            << "  --host HOST      Server host for HTTP mode "
               "(default: 0.0.0.0)\n"
            << "  --port PORT      Server port for HTTP mode "
               "(default: 8080)\n"
            << "  --http           Compatible option, same as --mode http\n"
            << "  --stdio          Compatible option, same as --mode stdio\n"
            << "  --help, -h       Show this help message\n";
}

bool IsValidMode(const std::string &mode) {
  return mode == "http" || mode == "stdio" || mode == "both";
}

// 从 JSON 配置文件中读取配置
void ApplyConfigJson(const Json &config, AppOptions &options) {
  if (config.contains("server") && config.at("server").is_object()) {
    const Json &server = config.at("server");

    if (server.contains("mode") && server.at("mode").is_string()) {
      options.mode = server.at("mode").get<std::string>();
    }

    if (server.contains("host") && server.at("host").is_string()) {
      options.host = server.at("host").get<std::string>();
    }

    if (server.contains("port") && server.at("port").is_number_integer()) {
      options.port = server.at("port").get<int>();
    }
  }

  if (config.contains("log") && config.at("log").is_object()) {
    const Json &log = config.at("log");

    if (log.contains("level") && log.at("level").is_string()) {
      options.log_level = log.at("level").get<std::string>();
    }
  }

  if (config.contains("logger") && config.at("logger").is_object()) {
    const Json &logger = config.at("logger");

    if (logger.contains("level") && logger.at("level").is_string()) {
      options.log_level = logger.at("level").get<std::string>();
    }
  }
}

bool LoadConfigFile(const std::string &config_file, AppOptions &options) {
  if (config_file.empty()) {
    return true;
  }

  std::ifstream file(config_file);

  if (!file.is_open()) {
    std::cerr << "Failed to open config file: " << config_file << std::endl;
    return false;
  }

  try {
    Json config;
    file >> config;
    ApplyConfigJson(config, options);
    return true;
  } catch (const std::exception &e) {
    std::cerr << "Failed to parse config file: " << e.what() << std::endl;
    return false;
  }
}

// 解析命令行参数
bool ParseCommandLine(int argc, char *argv[], AppOptions &options) {
  // 第一遍先找 --config，这样配置文件可以先加载
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];

    if (arg == "--config" && i + 1 < argc) {
      options.config_file = argv[++i];
    }
  }

  if (!LoadConfigFile(options.config_file, options)) {
    return false;
  }

  // 第二遍解析命令行参数，命令行优先级高于配置文件
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];

    if (arg == "--help" || arg == "-h") {
      PrintUsage(argv[0]);
      std::exit(0);
    }

    if (arg == "--http") {
      options.mode = "http";
    } else if (arg == "--stdio") {
      options.mode = "stdio";
    } else if (arg == "--mode" && i + 1 < argc) {
      options.mode = argv[++i];
    } else if (arg == "--config" && i + 1 < argc) {
      ++i;
    } else if (arg == "--host" && i + 1 < argc) {
      options.host = argv[++i];
    } else if (arg == "--port" && i + 1 < argc) {
      options.port = std::stoi(argv[++i]);
    } else {
      std::cerr << "Unknown or invalid argument: " << arg << std::endl;
      PrintUsage(argv[0]);
      return false;
    }
  }

  if (!IsValidMode(options.mode)) {
    std::cerr << "Invalid mode: " << options.mode
              << " (must be http, stdio, or both)" << std::endl;
    return false;
  }

  if (options.port <= 0 || options.port > 65535) {
    std::cerr << "Invalid port: " << options.port << std::endl;
    return false;
  }

  return true;
}

// ==================== 类型转换 ====================

Json ToolToJson(const mcp::Tool &tool) { return tool.to_json(); }

Json ToolResultToJson(const mcp::ToolResult &result) {
  return result.to_json();
}

Json ResourceToJson(const mcp::Resource &resource) {
  return resource.to_json();
}

Json ResourceContentToJson(const mcp::ResourceContent &content) {
  return content.to_json();
}

Json PromptToJson(const mcp::Prompt &prompt) { return prompt.to_json(); }

Json PromptMessageToJson(const mcp::PromptMessage &message) {
  return message.to_json();
}

Json InitializeResultToJson(const mcp::InitializeResult &result) {
  return Json{
      {"protocolVersion", result.protocol_version},
      {"capabilities",
       {{"tools", {{"listChanged", result.capabilities.tools.list_changed}}},
        {"resources",
         {{"subscribe", result.capabilities.resources.subscribe},
          {"listChanged", result.capabilities.resources.list_changed}}},
        {"prompts",
         {{"listChanged", result.capabilities.prompts.list_changed}}}}},
      {"serverInfo",
       {{"name", result.server_info.name},
        {"version", result.server_info.version}}},
  };
}

// ==================== 注册 MCP 示例能力 ====================

void SetupMcpServer(mcp::McpServer &mcp_server) {
  // 1. 注册 echo 工具
  mcp::Tool echo_tool;
  echo_tool.name = "echo";
  echo_tool.description = "Echo back the input message";
  echo_tool.input_schema.type = "object";
  echo_tool.input_schema.properties = Json{
      {"message", {{"type", "string"}}},
  };
  echo_tool.input_schema.required = {"message"};

  mcp_server.register_tool(echo_tool, [](const Json &args) -> mcp::ToolResult {
    if (!args.contains("message") || !args.at("message").is_string()) {
      throw std::invalid_argument("missing or invalid message");
    }

    const std::string message = args.at("message").get<std::string>();

    mcp::ToolResult result;

    mcp::ContentItem item;
    item.type = "text";
    item.text = "Echo: " + message;

    result.content.push_back(item);
    return result;
  });

  // 2. 注册 system://info 资源
  mcp::Resource system_resource;
  system_resource.uri = "system://info";
  system_resource.name = "System Information";
  system_resource.description = "Basic system information";
  system_resource.mime_type = "text/plain";

  mcp_server.register_resource(
      system_resource, [](const std::string &uri) -> mcp::ResourceContent {
        mcp::ResourceContent content;
        content.uri = uri;
        content.mime_type = "text/plain";
        content.text = "This is a demo MCP server.";
        return content;
      });

  // 3. 注册 code_review 提示词
  mcp::Prompt code_review_prompt;
  code_review_prompt.name = "code_review";
  code_review_prompt.description = "Generate a code review prompt";

  mcp::PromptArgument code_arg;
  code_arg.name = "code";
  code_arg.description = "Code content to review";
  code_arg.required = true;

  code_review_prompt.arguments.push_back(code_arg);

  mcp_server.register_prompt(
      code_review_prompt,
      [](const Json &args) -> std::vector<mcp::PromptMessage> {
        if (!args.contains("code") || !args.at("code").is_string()) {
          throw std::invalid_argument("missing or invalid code");
        }

        const std::string code = args.at("code").get<std::string>();

        mcp::PromptMessage message;
        message.role = mcp::Role::User;
        message.content = Json{
            {"type", "text"},
            {"text", "Please review this code:\n" + code},
        };

        return {message};
      });
}

// ==================== 注册 JSON-RPC 方法 ====================

void RegisterMcpHandlers(mcp::json_rpc::JsonRpcDispatcher &dispatcher,
                         mcp::McpServer &mcp_server) {
  // initialize
  dispatcher.RegisterHandler("initialize", [&mcp_server](const Json &) -> Json {
    return InitializeResultToJson(mcp_server.get_initialize_result());
  });

  // tools/list
  dispatcher.RegisterHandler("tools/list", [&mcp_server](const Json &) -> Json {
    Json tools = Json::array();

    for (const auto &tool : mcp_server.list_tools()) {
      tools.push_back(ToolToJson(tool));
    }

    return Json{{"tools", tools}};
  });

  // tools/call
  dispatcher.RegisterHandler(
      "tools/call", [&mcp_server](const Json &params) -> Json {
        const std::string name = params.at("name").get<std::string>();
        const Json arguments = params.value("arguments", Json::object());

        mcp::ToolResult result = mcp_server.call_tool(name, arguments);

        return ToolResultToJson(result);
      });

  // resources/list
  dispatcher.RegisterHandler(
      "resources/list", [&mcp_server](const Json &) -> Json {
        Json resources = Json::array();

        for (const auto &resource : mcp_server.list_resources()) {
          resources.push_back(ResourceToJson(resource));
        }

        return Json{{"resources", resources}};
      });

  // resources/read
  dispatcher.RegisterHandler(
      "resources/read", [&mcp_server](const Json &params) -> Json {
        const std::string uri = params.at("uri").get<std::string>();

        mcp::ResourceContent content = mcp_server.read_resource(uri);

        Json contents = Json::array();
        contents.push_back(ResourceContentToJson(content));

        return Json{{"contents", contents}};
      });

  // prompts/list
  dispatcher.RegisterHandler(
      "prompts/list", [&mcp_server](const Json &) -> Json {
        Json prompts = Json::array();

        for (const auto &prompt : mcp_server.list_prompts()) {
          prompts.push_back(PromptToJson(prompt));
        }

        return Json{{"prompts", prompts}};
      });

  // prompts/get
  dispatcher.RegisterHandler(
      "prompts/get", [&mcp_server](const Json &params) -> Json {
        const std::string name = params.at("name").get<std::string>();
        const Json arguments = params.value("arguments", Json::object());

        std::vector<mcp::PromptMessage> prompt_messages =
            mcp_server.get_prompt(name, arguments);

        Json messages = Json::array();

        for (const auto &message : prompt_messages) {
          messages.push_back(PromptMessageToJson(message));
        }

        return Json{{"messages", messages}};
      });
}

// ==================== 运行模式 ====================

void RunHttpMode(mcp::McpServer &mcp_server, const std::string &host,
                 int port) {
  MCP_LOG_INFO("Starting HTTP server on {}:{}", host, port);

  mcp::json_rpc::JsonRpcDispatcher dispatcher;
  RegisterMcpHandlers(dispatcher, mcp_server);

  g_http_server = std::make_unique<mcp::json_rpc::HttpJsonRpcServer>(
      dispatcher, host, port);

  g_http_server->Run();

  g_http_server.reset();

  MCP_LOG_INFO("HTTP server stopped");
}

void RunStdioMode(mcp::McpServer &mcp_server) {
  MCP_LOG_INFO("Starting stdio server");

  mcp::json_rpc::JsonRpcDispatcher dispatcher;
  RegisterMcpHandlers(dispatcher, mcp_server);

  mcp::json_rpc::StdioJsonRpcServer stdio_server(dispatcher);
  stdio_server.Run();

  MCP_LOG_INFO("stdio server stopped");
}

void RunBothModes(mcp::McpServer &mcp_server, const std::string &host,
                  int port) {
  MCP_LOG_INFO("Starting both HTTP and stdio modes");

  mcp::json_rpc::JsonRpcDispatcher dispatcher;
  RegisterMcpHandlers(dispatcher, mcp_server);

  std::thread http_thread([&dispatcher, &host, port]() {
    g_http_server = std::make_unique<mcp::json_rpc::HttpJsonRpcServer>(
        dispatcher, host, port);

    g_http_server->Run();

    g_http_server.reset();
  });

  mcp::json_rpc::StdioJsonRpcServer stdio_server(dispatcher);
  stdio_server.Run();

  g_running = false;

  if (g_http_server) {
    g_http_server->Stop();
  }

  if (http_thread.joinable()) {
    http_thread.join();
  }

  MCP_LOG_INFO("Both modes stopped");
}

} // namespace

int main(int argc, char *argv[]) {
  AppOptions options;

  if (!ParseCommandLine(argc, argv, options)) {
    return 1;
  }

  std::filesystem::create_directories("logs");

  const bool console_output = options.mode != "stdio";

  MCP_LOG_INIT("mcp_server", "logs/app.log", 10 * 1024 * 1024, 5,
               console_output);

  MCP_LOG_SET_LEVEL_STR(options.log_level);

  try {
    MCP_LOG_INFO("MCP server starting");
    MCP_LOG_INFO("mode={}, host={}, port={}", options.mode, options.host,
                 options.port);

    mcp::McpServer mcp_server("mcp_server", "1.0.0");

    SetupMcpServer(mcp_server);

    std::signal(SIGINT, SignalHandler);
    std::signal(SIGTERM, SignalHandler);

    if (options.mode == "http") {
      RunHttpMode(mcp_server, options.host, options.port);
    } else if (options.mode == "stdio") {
      RunStdioMode(mcp_server);
    } else if (options.mode == "both") {
      RunBothModes(mcp_server, options.host, options.port);
    }

    MCP_LOG_INFO("MCP server shutdown complete");
  } catch (const std::exception &e) {
    MCP_LOG_ERROR("Fatal error: {}", e.what());
    std::cerr << "Fatal error: " << e.what() << std::endl;
    MCP_LOG_SHUTDOWN();
    return 1;
  }

  MCP_LOG_SHUTDOWN();

  return 0;
}
