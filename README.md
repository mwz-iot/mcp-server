# MCP Server

An MCP (Model Context Protocol) server framework implemented in C++17, designed to connect AI models with external tools, resources, and prompt templates. The project implements the JSON-RPC 2.0 protocol stack, dual HTTP/stdio transports, and the three core MCP capabilities: Tools, Resources, and Prompts.

## Features

- **JSON-RPC 2.0**: Supports core protocol models such as Request, Response, Error, and Notification.
- **Dual transports**: Supports both stdio and HTTP communication, covering local inter-process communication and web service scenarios.
- **MCP Server Core**: Encapsulates core MCP workflows, including initialization, tool listing, resource access, and prompt management.
- **Tools system**: Supports dynamic tool registration, with built-in example tools such as `echo`, `calculate`, `get_time`, `get_weather`, and `write_file`.
- **Resources system**: Supports resource registration, listing, and content reading.
- **Prompts templates**: Supports parameterized prompt registration and message generation.
- **Logging and configuration**: Logging is implemented with spdlog, and supports JSON configuration files and command-line arguments.
- **Build tooling**: Uses CMake + vcpkg for dependency management.

## Tech Stack

- C++17
- JSON-RPC 2.0
- nlohmann-json
- spdlog
- cpp-httplib
- CMake
- vcpkg

## Project Structure

```text
include/
  config/       Configuration module
  json_rpc/     JSON-RPC protocol and transport layer
  logger/       Logging module
  mcp/          MCP types and server core
src/
  config/
  json_rpc/
  logger/
  mcp/
  main.cpp      Unified service entry point
config/
  config.json   Default configuration example
```

## Build

```bash
cmake -S . -B build
cmake --build build
```

## Usage

HTTP mode:

```bash
./build/mcp_server --mode http --host 0.0.0.0 --port 8080
```

stdio mode:

```bash
./build/mcp_server --mode stdio
```

Enable both HTTP and stdio:

```bash
./build/mcp_server --mode both
```

Use a configuration file:

```bash
./build/mcp_server --config config/config.json
```

## Configuration Example

```json
{
  "server": {
    "port": 8080
  },
  "log": {
    "level": "debug",
    "file": "logs/app.log"
  }
}
```

## About the Project

This project is mainly intended for learning and practicing an engineering-oriented implementation of an MCP protocol server, with a focus on:

- The abstraction design of MCP's three core capability modules
- Request dispatch and error handling in the JSON-RPC protocol
- Unified encapsulation of the HTTP and stdio transport layers
- C++ project organization: module division, configuration management, logging, and build workflow

The repository contains no real keys or private configurations. Adjust `config/config.json` to your local environment at runtime.
