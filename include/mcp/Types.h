#pragma once

#include <optional>
#include <string>
#include <vector>

#include "json_rpc/JsonRpc.h"

namespace mcp {

// 复用 JSON-RPC 模块中的 Json 类型
using Json = json_rpc::Json;

// Tool 输入参数
//
// ToolInputSchema 用来描述工具需要哪些参数。
// 本质上是 JSON Schema。
struct ToolInputSchema {
  // 参数整体类型，一般固定为 object
  std::string type{"object"};

  // 参数定义
  // key 是参数名，value 是这个参数的 schema
  Json properties{Json::object()};

  // 必填参数列表
  // 不在 required 里的参数就是可选参数
  std::vector<std::string> required;

  // C++ 对象转 Json
  Json to_json() const;

  // Json 转 C++ 对象
  static ToolInputSchema from_json(const Json& j);
};

// Tool 定义
//
// Tool 是 MCP Server 暴露给客户端调用的工具说明。
// 它只描述工具，不负责真正执行。
// 真正执行逻辑在 ToolHandler 里。
struct Tool {
  // 工具名称，唯一标识
  std::string name;

  // 工具描述
  std::string description;

  // 工具输入参数格式
  ToolInputSchema input_schema;

  // C++ 对象转 Json
  Json to_json() const;

  // Json 转 C++ 对象
  static Tool from_json(const Json& j);
};

// Tool 返回内容项
//
// ContentItem 是 ToolResult 里的单条内容。
// 一个 ToolResult 可以包含多个 ContentItem。
struct ContentItem {
  // 内容类型：text / image / resource
  std::string type{"text"};

  // 文本内容
  std::optional<std::string> text;

  // base64 编码后的二进制数据
  std::optional<std::string> data;

  // 媒体类型，例如 image/png、text/plain
  std::optional<std::string> mime_type;

  // 资源 URI
  std::optional<std::string> uri;

  // C++ 对象转 Json
  Json to_json() const;

  // Json 转 C++ 对象
  static ContentItem from_json(const Json& j);
};

// Tool 调用结果
//
// ToolResult 表示工具执行后的结果。
struct ToolResult {
  // 返回内容，可以有多条
  std::vector<ContentItem> content;

  // 是否是错误结果
  bool is_error{false};

  // C++ 对象转 Json
  Json to_json() const;

  // Json 转 C++ 对象
  static ToolResult from_json(const Json& j);
};

// Resource 定义
//
// Resource 表示 MCP Server 暴露给客户端读取的资源。
// 它只描述资源的基本信息，不保存真正的资源内容。
// 真正读取出来的内容由 ResourceContent 表示。
struct Resource {
  // 资源唯一标识
  // 例如 system://info、file:///etc/config.json
  std::string uri;

  // 资源显示名称
  std::string name;

  // 资源描述，可选
  std::optional<std::string> description;

  // 资源 MIME 类型，可选
  // 例如 text/plain、application/json、image/png
  std::optional<std::string> mime_type;

  // C++ 对象转 Json
  Json to_json() const;

  // Json 转 C++ 对象
  static Resource from_json(const Json& j);
};

// Resource 内容
//
// ResourceContent 表示通过 resources/read 真正读取出来的资源内容。
// 文本资源放在 text 中，二进制资源一般放在 blob 中。
struct ResourceContent {
  // 资源 URI
  std::string uri;

  // MIME 类型，可选
  std::optional<std::string> mime_type;

  // 文本内容
  // 适合 text/plain、application/json 等文本资源
  std::string text;

  // 二进制内容
  // 通常是 Base64 编码后的字符串
  std::optional<std::string> blob;

  // C++ 对象转 Json
  Json to_json() const;

  // Json 转 C++ 对象
  static ResourceContent from_json(const Json& j);
};

// Prompt 参数
//
// PromptArgument 用来描述 Prompt 需要哪些参数。
struct PromptArgument {
  // 参数名称
  // 例如 code、language、topic
  std::string name;

  // 参数描述，可选
  std::optional<std::string> description;

  // 是否必填
  bool required{false};

  // C++ 对象转 Json
  Json to_json() const;

  // Json 转 C++ 对象
  static PromptArgument from_json(const Json& j);
};

// Prompt 定义
//
// Prompt 是 MCP Server 暴露给客户端使用的提示词模板。
// 它只描述模板信息，不负责真正生成内容。
// 真正生成逻辑在 PromptGenerator 里。
struct Prompt {
  // Prompt 名称
  // 例如 code_review、summary、translate
  std::string name;

  // Prompt 描述，可选
  std::optional<std::string> description;

  // Prompt 参数列表
  std::vector<PromptArgument> arguments;

  // C++ 对象转 Json
  Json to_json() const;

  // Json 转 C++ 对象
  static Prompt from_json(const Json& j);
};

// Prompt 消息角色
//
// 表示生成出来的 PromptMessage 属于哪个角色。
enum class Role {
  User,
  Assistant,
  System,
};

// 角色转字符串
std::string RoleToString(Role role);

// 字符串转角色
Role RoleFromString(const std::string& role);

// Prompt 消息
//
// PromptMessage 是 prompts/get 返回的真正消息内容。
// 它最终会返回给客户端，用于提供给 LLM。
struct PromptMessage {
  // 消息角色
  Role role{Role::User};

  // 消息内容
  // 一般是：{"type": "text", "text": "..."}
  Json content{Json::object()};

  // C++ 对象转 Json
  Json to_json() const;

  // Json 转 C++ 对象
  static PromptMessage from_json(const Json& j);
};

}  // namespace mcp