#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "mcp/Types.h"

namespace mcp {

// MCP 协议版本
inline constexpr const char *LATEST_PROTOCOL_VERSION = "2024-11-05";

// 服务器基本信息
struct ServerInfo {
  std::string name;
  std::string version;
};

// Tool 能力
struct ToolsCapability {
  bool list_changed{true};
};

// Resource 能力
struct ResourcesCapability {
  bool subscribe{false};
  bool list_changed{true};
};

// Prompt 能力
struct PromptsCapability {
  bool list_changed{true};
};

// 服务端能力集合
struct ServerCapabilities {
  ToolsCapability tools;
  ResourcesCapability resources;
  PromptsCapability prompts;
};

// initialize 返回结果
struct InitializeResult {
  std::string protocol_version;
  ServerCapabilities capabilities;
  ServerInfo server_info;
};

// McpServer 是 MCP 服务端核心类
// 负责管理 Tool / Resource / Prompt 三大能力
class McpServer {
public:
  using ToolHandler = std::function<ToolResult(const Json &arguments)>;

  using ResourceProvider =
      std::function<ResourceContent(const std::string &uri)>;

  using PromptGenerator =
      std::function<std::vector<PromptMessage>(const Json &arguments)>;

  using SseEventCallback = std::function<void(const Json &event)>;

public:
  McpServer(std::string name, std::string version);

  // 获取 initialize 返回结果
  InitializeResult get_initialize_result() const;

  // 设置服务端能力
  void set_capabilities(const ServerCapabilities &capabilities);

  // ==================== Tool 接口 ====================

  // 注册工具
  void register_tool(const Tool &tool, ToolHandler handler);

  // 获取工具列表
  std::vector<Tool> list_tools() const;

  // 调用工具
  ToolResult call_tool(const std::string &name, const Json &arguments);

  // 判断工具是否存在
  bool has_tool(const std::string &name) const;

  // ==================== Resource 接口 ====================

  // 注册资源
  void register_resource(const Resource &resource, ResourceProvider provider);

  // 获取资源列表
  std::vector<Resource> list_resources() const;

  // 读取资源
  ResourceContent read_resource(const std::string &uri);

  // 判断资源是否存在
  bool has_resource(const std::string &uri) const;

  // ==================== Prompt 接口 ====================

  // 注册提示词模板
  void register_prompt(const Prompt &prompt, PromptGenerator generator);

  // 获取提示词列表
  std::vector<Prompt> list_prompts() const;

  // 生成提示词消息
  std::vector<PromptMessage> get_prompt(const std::string &name,
                                        const Json &arguments);

  // 判断提示词是否存在
  bool has_prompt(const std::string &name) const;

  // ==================== SSE 接口 ====================

  // 设置 SSE 事件回调
  void set_sse_callback(SseEventCallback callback);

private:
  // 触发事件通知
  void notify_event(const std::string &type);

private:
  ServerInfo server_info_;
  ServerCapabilities capabilities_;

  // Tool 信息表和 Tool 处理函数表
  std::unordered_map<std::string, Tool> tools_;
  std::unordered_map<std::string, ToolHandler> tool_handlers_;
  mutable std::mutex tools_mutex_;

  // Resource 信息表和 Resource 读取函数表
  std::unordered_map<std::string, Resource> resources_;
  std::unordered_map<std::string, ResourceProvider> resource_providers_;
  mutable std::mutex resources_mutex_;

  // Prompt 信息表和 Prompt 生成函数表
  std::unordered_map<std::string, Prompt> prompts_;
  std::unordered_map<std::string, PromptGenerator> prompt_generators_;
  mutable std::mutex prompts_mutex_;

  // SSE 回调
  SseEventCallback sse_callback_;
  mutable std::mutex sse_mutex_;
};

} // namespace mcp