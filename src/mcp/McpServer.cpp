#include "mcp/McpServer.h"

#include <ctime>
#include <stdexcept>
#include <utility>

#include "logger/Logger.h"

namespace mcp {

// 构造函数
//
// name：服务器名称
// version：服务器版本
//
// 作用：
// 1. 保存服务器名称和版本
// 2. 设置默认能力
McpServer::McpServer(std::string name, std::string version) {
  server_info_.name = std::move(name);
  server_info_.version = std::move(version);

  // 默认开启 tools/resources/prompts 的列表变化通知能力
  capabilities_.tools.list_changed = true;

  capabilities_.resources.subscribe = false;
  capabilities_.resources.list_changed = true;

  capabilities_.prompts.list_changed = true;

  MCP_LOG_INFO("McpServer initialized: {} v{}", server_info_.name,
               server_info_.version);
}

// 获取 initialize 结果
//
// 客户端 initialize 时，服务端需要告诉客户端：
// 1. 当前协议版本
// 2. 服务端支持哪些能力
// 3. 服务端名称和版本
InitializeResult McpServer::get_initialize_result() const {
  InitializeResult result;

  result.protocol_version = LATEST_PROTOCOL_VERSION;
  result.capabilities = capabilities_;
  result.server_info = server_info_;

  return result;
}

// 设置服务器能力
//
// 后面如果要自定义 capabilities，
// 可以通过这个函数统一设置。
void McpServer::set_capabilities(const ServerCapabilities &capabilities) {
  capabilities_ = capabilities;
}

//  Tool 管理

// 注册 Tool
//
// tool：工具定义，包含 name、description、input_schema
// handler：工具真正执行的函数
//
// 注册时做两件事：
// 1. tools_ 保存工具定义
// 2. tool_handlers_ 保存工具处理函数
void McpServer::register_tool(const Tool &tool, ToolHandler handler) {
  {
    std::lock_guard<std::mutex> lock(tools_mutex_);

    // 如果同名 Tool 已经存在，这里允许覆盖，
    // 但是打印 warning，方便后面排查。
    if (tools_.find(tool.name) != tools_.end()) {
      MCP_LOG_WARN("Tool '{}' already registered, overwriting", tool.name);
    }

    tools_[tool.name] = tool;
    tool_handlers_[tool.name] = std::move(handler);
  }

  MCP_LOG_INFO("Tool registered: {} ({})", tool.name, tool.description);

  // 通知外部：Tool 列表发生变化
  notify_event("tools_changed");
}

// 获取 Tool 列表
//
// 这里只返回 Tool 的定义信息，
// 不会真正执行 Tool。
std::vector<Tool> McpServer::list_tools() const {
  std::lock_guard<std::mutex> lock(tools_mutex_);

  std::vector<Tool> result;
  result.reserve(tools_.size());

  for (const auto &item : tools_) {
    result.push_back(item.second);
  }

  return result;
}

// 调用 Tool
//
// name：工具名
// arguments：客户端传来的参数
//
// 流程：
// 1. 根据 name 查找对应 handler
// 2. 找不到就返回错误 ToolResult
// 3. 找到就执行 handler(arguments)
// 4. 如果 handler 抛异常，统一包装成错误 ToolResult
ToolResult McpServer::call_tool(const std::string &name,
                                const Json &arguments) {
  ToolHandler handler;

  {
    std::lock_guard<std::mutex> lock(tools_mutex_);

    auto handler_it = tool_handlers_.find(name);
    if (handler_it == tool_handlers_.end()) {
      ToolResult error;
      error.is_error = true;

      ContentItem item;
      item.type = "text";
      item.text = "Tool not found: " + name;

      error.content.push_back(item);

      MCP_LOG_WARN("Tool not found: {}", name);
      return error;
    }

    // 把 handler 拷贝出来
    //
    // 这样做是为了避免执行 handler 时一直持有锁。
    // 如果 handler 里面又调用其他 MCP 接口，
    // 一直占用锁可能导致死锁。
    handler = handler_it->second;
  }

  try {
    ToolResult result = handler(arguments);

    MCP_LOG_DEBUG("Tool '{}' executed successfully", name);

    return result;
  } catch (const std::exception &e) {
    ToolResult error;
    error.is_error = true;

    ContentItem item;
    item.type = "text";
    item.text = std::string("Error executing tool: ") + e.what();

    error.content.push_back(item);

    MCP_LOG_ERROR("Tool '{}' execution failed: {}", name, e.what());

    return error;
  }
}

// 判断 Tool 是否存在
bool McpServer::has_tool(const std::string &name) const {
  std::lock_guard<std::mutex> lock(tools_mutex_);

  return tools_.find(name) != tools_.end();
}

//  Resource 管理

// 注册 Resource
//
// resource：资源定义
// provider：资源读取函数
//
// 注册时做两件事：
// 1. resources_ 保存资源定义
// 2. resource_providers_ 保存资源读取函数
void McpServer::register_resource(const Resource &resource,
                                  ResourceProvider provider) {
  {
    std::lock_guard<std::mutex> lock(resources_mutex_);

    if (resources_.find(resource.uri) != resources_.end()) {
      MCP_LOG_WARN("Resource '{}' already registered, overwriting",
                   resource.uri);
    }

    resources_[resource.uri] = resource;
    resource_providers_[resource.uri] = std::move(provider);
  }

  MCP_LOG_INFO("Resource registered: {}", resource.uri);

  // 通知外部：Resource 列表发生变化
  notify_event("resources_changed");
}

// 获取 Resource 列表
//
// 这里只返回 Resource 的定义信息，
// 不会读取资源具体内容。
std::vector<Resource> McpServer::list_resources() const {
  std::lock_guard<std::mutex> lock(resources_mutex_);

  std::vector<Resource> result;
  result.reserve(resources_.size());

  for (const auto &item : resources_) {
    result.push_back(item.second);
  }

  return result;
}

// 读取 Resource
//
// uri：资源地址，比如 system://info
//
// 流程：
// 1. 根据 uri 查找 provider
// 2. 找不到就抛异常
// 3. 找到就执行 provider(uri)
// 4. 返回 ResourceContent
ResourceContent McpServer::read_resource(const std::string &uri) {
  ResourceProvider provider;

  {
    std::lock_guard<std::mutex> lock(resources_mutex_);

    auto provider_it = resource_providers_.find(uri);
    if (provider_it == resource_providers_.end()) {
      MCP_LOG_WARN("Resource not found: {}", uri);
      throw std::runtime_error("Resource not found: " + uri);
    }

    // 拷贝 provider，避免读取资源时一直占用锁。
    provider = provider_it->second;
  }

  try {
    ResourceContent content = provider(uri);

    MCP_LOG_DEBUG("Resource '{}' read successfully", uri);

    return content;
  } catch (const std::exception &e) {
    MCP_LOG_ERROR("Failed to read resource '{}': {}", uri, e.what());
    throw;
  }
}

// 判断 Resource 是否存在
bool McpServer::has_resource(const std::string &uri) const {
  std::lock_guard<std::mutex> lock(resources_mutex_);

  return resources_.find(uri) != resources_.end();
}

//  Prompt 管理

// 注册 Prompt
//
// prompt：提示词定义
// generator：提示词生成函数
//
// 注册时做两件事：
// 1. prompts_ 保存提示词定义
// 2. prompt_generators_ 保存提示词生成函数
void McpServer::register_prompt(const Prompt &prompt,
                                PromptGenerator generator) {
  {
    std::lock_guard<std::mutex> lock(prompts_mutex_);

    if (prompts_.find(prompt.name) != prompts_.end()) {
      MCP_LOG_WARN("Prompt '{}' already registered, overwriting", prompt.name);
    }

    prompts_[prompt.name] = prompt;
    prompt_generators_[prompt.name] = std::move(generator);
  }

  MCP_LOG_INFO("Prompt registered: {}", prompt.name);

  // 通知外部：Prompt 列表发生变化
  notify_event("prompts_changed");
}

// 获取 Prompt 列表
//
// 这里只返回 Prompt 的定义信息，
// 不会生成具体提示词内容。
std::vector<Prompt> McpServer::list_prompts() const {
  std::lock_guard<std::mutex> lock(prompts_mutex_);

  std::vector<Prompt> result;
  result.reserve(prompts_.size());

  for (const auto &item : prompts_) {
    result.push_back(item.second);
  }

  return result;
}

// 获取 Prompt 生成结果
//
// name：提示词名称
// arguments：客户端传来的参数
//
// 流程：
// 1. 根据 name 查找 generator
// 2. 找不到就抛异常
// 3. 找到就执行 generator(arguments)
// 4. 返回 PromptMessage 列表
std::vector<PromptMessage> McpServer::get_prompt(const std::string &name,
                                                 const Json &arguments) {
  PromptGenerator generator;

  {
    std::lock_guard<std::mutex> lock(prompts_mutex_);

    auto generator_it = prompt_generators_.find(name);
    if (generator_it == prompt_generators_.end()) {
      MCP_LOG_WARN("Prompt not found: {}", name);
      throw std::runtime_error("Prompt not found: " + name);
    }

    // 拷贝 generator，避免生成提示词时一直占用锁。
    generator = generator_it->second;
  }

  try {
    std::vector<PromptMessage> messages = generator(arguments);

    MCP_LOG_DEBUG("Prompt '{}' generated successfully", name);

    return messages;
  } catch (const std::exception &e) {
    MCP_LOG_ERROR("Failed to generate prompt '{}': {}", name, e.what());
    throw;
  }
}

// 判断 Prompt 是否存在
bool McpServer::has_prompt(const std::string &name) const {
  std::lock_guard<std::mutex> lock(prompts_mutex_);

  return prompts_.find(name) != prompts_.end();
}

// SSE 事件通知

// 设置 SSE 回调
//
// 外部可以传入一个函数。
// 当 tools/resources/prompts 发生变化时，
// McpServer 会通过这个回调把事件通知出去。
void McpServer::set_sse_callback(SseEventCallback callback) {
  std::lock_guard<std::mutex> lock(sse_mutex_);

  sse_callback_ = std::move(callback);
}

// 发送事件通知
//
// type：事件类型，比如：
// tools_changed
// resources_changed
// prompts_changed
//
// 注意：
// McpServer 不直接依赖 HTTP SSE。
// 它只负责调用 sse_callback_。
// 真正怎么通过 HTTP 推送，由外部模块决定。
void McpServer::notify_event(const std::string &type) {
  SseEventCallback callback;

  {
    std::lock_guard<std::mutex> lock(sse_mutex_);
    callback = sse_callback_;
  }

  // 如果外部没有设置 SSE 回调，就什么都不做。
  if (!callback) {
    return;
  }

  Json event = {
      {"type", type},
      {"timestamp", std::time(nullptr)},
  };

  callback(event);
}

} // namespace mcp