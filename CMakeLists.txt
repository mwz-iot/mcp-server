cmake_minimum_required(VERSION 3.16)

project(mcp_server LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(nlohmann_json CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(httplib CONFIG REQUIRED)

add_executable(mcp_server
    src/main.cpp
    src/config/Config.cpp
    src/logger/Logger.cpp
    src/json_rpc/JsonRpc.cpp
    src/json_rpc/StdioJsonRpcServer.cpp
    src/json_rpc/HttpJsonRpcServer.cpp
    src/mcp/McpServer.cpp
    src/mcp/Types.cpp
)

target_include_directories(mcp_server PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(mcp_server PRIVATE
    nlohmann_json::nlohmann_json
    spdlog::spdlog
    httplib::httplib
)