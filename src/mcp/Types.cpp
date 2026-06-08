#include "mcp/Types.h"

namespace mcp {

// ToolInputSchema

Json ToolInputSchema::to_json() const {
  Json j;

  j["type"] = type;
  j["properties"] = properties;

  if (!required.empty()) {
    j["required"] = required;
  }

  return j;
}

ToolInputSchema ToolInputSchema::from_json(const Json &j) {
  ToolInputSchema schema;

  schema.type = j.value("type", "object");
  schema.properties = j.value("properties", Json::object());

  if (j.contains("required")) {
    for (const auto &item : j.at("required")) {
      schema.required.push_back(item.get<std::string>());
    }
  }

  return schema;
}

// Tool

Json Tool::to_json() const {
  Json j;

  j["name"] = name;
  j["description"] = description;
  j["inputSchema"] = input_schema.to_json();

  return j;
}

Tool Tool::from_json(const Json &j) {
  Tool tool;

  tool.name = j.at("name").get<std::string>();
  tool.description = j.value("description", "");

  if (j.contains("inputSchema")) {
    tool.input_schema = ToolInputSchema::from_json(j.at("inputSchema"));
  }

  return tool;
}

// ContentItem

Json ContentItem::to_json() const {
  Json j;

  j["type"] = type;

  if (text.has_value()) {
    j["text"] = text.value();
  }

  if (data.has_value()) {
    j["data"] = data.value();
  }

  if (mime_type.has_value()) {
    j["mimeType"] = mime_type.value();
  }

  if (uri.has_value()) {
    j["uri"] = uri.value();
  }

  return j;
}

ContentItem ContentItem::from_json(const Json &j) {
  ContentItem item;

  item.type = j.value("type", "text");

  if (j.contains("text")) {
    item.text = j.at("text").get<std::string>();
  }

  if (j.contains("data")) {
    item.data = j.at("data").get<std::string>();
  }

  if (j.contains("mimeType")) {
    item.mime_type = j.at("mimeType").get<std::string>();
  }

  if (j.contains("uri")) {
    item.uri = j.at("uri").get<std::string>();
  }

  return item;
}

// ToolResult

Json ToolResult::to_json() const {
  Json j;
  Json content_json = Json::array();

  for (const auto &item : content) {
    content_json.push_back(item.to_json());
  }

  j["content"] = content_json;
  j["isError"] = is_error;

  return j;
}

ToolResult ToolResult::from_json(const Json &j) {
  ToolResult result;

  if (j.contains("content")) {
    for (const auto &item : j.at("content")) {
      result.content.push_back(ContentItem::from_json(item));
    }
  }

  result.is_error = j.value("isError", false);

  return result;
}

// Resource

Json Resource::to_json() const {
  Json j;

  j["uri"] = uri;
  j["name"] = name;

  if (description.has_value()) {
    j["description"] = description.value();
  }

  if (mime_type.has_value()) {
    j["mimeType"] = mime_type.value();
  }

  return j;
}

Resource Resource::from_json(const Json &j) {
  Resource res;

  res.uri = j.at("uri").get<std::string>();
  res.name = j.at("name").get<std::string>();

  if (j.contains("description")) {
    res.description = j.at("description").get<std::string>();
  }

  if (j.contains("mimeType")) {
    res.mime_type = j.at("mimeType").get<std::string>();
  }

  return res;
}

// ResourceContent

Json ResourceContent::to_json() const {
  Json j;

  j["uri"] = uri;

  if (mime_type.has_value()) {
    j["mimeType"] = mime_type.value();
  }

  if (!text.empty()) {
    j["text"] = text;
  }

  if (blob.has_value()) {
    j["blob"] = blob.value();
  }

  return j;
}

ResourceContent ResourceContent::from_json(const Json &j) {
  ResourceContent content;

  content.uri = j.at("uri").get<std::string>();

  if (j.contains("mimeType")) {
    content.mime_type = j.at("mimeType").get<std::string>();
  }

  if (j.contains("text")) {
    content.text = j.at("text").get<std::string>();
  }

  if (j.contains("blob")) {
    content.blob = j.at("blob").get<std::string>();
  }

  return content;
}

// PromptArgument

Json PromptArgument::to_json() const {
  Json j;

  j["name"] = name;

  if (description.has_value()) {
    j["description"] = description.value();
  }

  if (required) {
    j["required"] = true;
  }

  return j;
}

PromptArgument PromptArgument::from_json(const Json &j) {
  PromptArgument arg;

  arg.name = j.at("name").get<std::string>();

  if (j.contains("description")) {
    arg.description = j.at("description").get<std::string>();
  }

  arg.required = j.value("required", false);

  return arg;
}

// Prompt

Json Prompt::to_json() const {
  Json j;

  j["name"] = name;

  if (description.has_value()) {
    j["description"] = description.value();
  }

  Json args_json = Json::array();

  for (const auto &arg : arguments) {
    args_json.push_back(arg.to_json());
  }

  j["arguments"] = args_json;

  return j;
}

Prompt Prompt::from_json(const Json &j) {
  Prompt prompt;

  prompt.name = j.at("name").get<std::string>();

  if (j.contains("description")) {
    prompt.description = j.at("description").get<std::string>();
  }

  if (j.contains("arguments")) {
    for (const auto &item : j.at("arguments")) {
      prompt.arguments.push_back(PromptArgument::from_json(item));
    }
  }

  return prompt;
}

// PromptMessage

std::string RoleToString(Role role) {
  switch (role) {
  case Role::User:
    return "user";
  case Role::Assistant:
    return "assistant";
  case Role::System:
    return "system";
  }

  return "user";
}

Role RoleFromString(const std::string &role) {
  if (role == "assistant") {
    return Role::Assistant;
  }

  if (role == "system") {
    return Role::System;
  }

  return Role::User;
}

Json PromptMessage::to_json() const {
  Json j;

  j["role"] = RoleToString(role);
  j["content"] = content;

  return j;
}

PromptMessage PromptMessage::from_json(const Json &j) {
  PromptMessage message;

  message.role = RoleFromString(j.at("role").get<std::string>());
  message.content = j.at("content");

  return message;
}

} // namespace mcp