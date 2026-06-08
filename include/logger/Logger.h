#pragma once

#include <memory>
#include <string>

#include <spdlog/spdlog.h>

// 这里使用命名空间，避免以后类名冲突
// mcp::logger::Logger 表示：MCP 项目里的日志模块 Logger
namespace mcp::logger {

class Logger {
public:
    // 获取 Logger 的全局唯一实例
    // 和 Config 一样，也是单例模式
    static Logger& GetInstance();

    // 初始化日志系统
    //
    // logger_name: 日志器名字，比如 "mcp_server"
    // log_file_path: 日志文件路径，比如 "logs/app.log"
    // max_file_size: 单个日志文件最大大小，默认 10MB
    // max_files: 最多保留几个日志文件
    // console_output: 是否输出到控制台
    void Init(const std::string& logger_name = "mcp",
              const std::string& log_file_path = "",
              size_t max_file_size = 10 * 1024 * 1024,
              size_t max_files = 5,
              bool console_output = true);

    // 判断日志系统是否已经初始化
    bool IsInitialized() const;

    // 设置日志等级
    // 例如 spdlog::level::debug、spdlog::level::info
    void SetLevel(spdlog::level::level_enum level);

    // 通过字符串设置日志等级
    // 例如 "debug"、"info"、"warn"
    void SetLevelFromString(const std::string& level);

    // 获取真正的 spdlog logger 对象
    // 宏定义里会用它来打印日志
    std::shared_ptr<spdlog::logger> GetLogger() const;

    // 手动刷新日志
    // 把缓冲区里的日志立即写入文件
    void Flush();

    // 关闭日志系统
    void Shutdown();

private:
    // 构造函数私有化，外部不能直接创建 Logger 对象
    Logger() = default;

    // 禁止拷贝
    Logger(const Logger&) = delete;

    // 禁止赋值
    Logger& operator=(const Logger&) = delete;

    // 把字符串转换成 spdlog 的日志等级
    static spdlog::level::level_enum ParseLevel(const std::string& level);

private:
    // spdlog 的 logger 对象
    // 它真正负责输出日志
    std::shared_ptr<spdlog::logger> logger_;

    // 是否已经初始化
    bool initialized_ = false;
};

}  // namespace mcp::logger

// 日志宏定义
// 有了这些宏，以后业务代码里就可以写：
// MCP_LOG_INFO("server started");
// MCP_LOG_ERROR("load config failed: {}", reason);
//
// 而不用每次都写很长的 Logger::GetInstance().GetLogger()->info(...)

#define MCP_LOG_INIT(name, file, max_size, max_files, console) \
    mcp::logger::Logger::GetInstance().Init(name, file, max_size, max_files, console)

#define MCP_LOG_SET_LEVEL(level) \
    mcp::logger::Logger::GetInstance().SetLevel(level)

#define MCP_LOG_SET_LEVEL_STR(level) \
    mcp::logger::Logger::GetInstance().SetLevelFromString(level)

#define MCP_LOG_FLUSH() \
    mcp::logger::Logger::GetInstance().Flush()

#define MCP_LOG_SHUTDOWN() \
    mcp::logger::Logger::GetInstance().Shutdown()


// 底层通用日志宏
// spdlog::source_loc 会记录当前文件名、行号、函数名
#define MCP_LOG(level, ...)                                                       \
    do {                                                                          \
        auto logger = mcp::logger::Logger::GetInstance().GetLogger();             \
        if (logger) {                                                             \
            logger->log(spdlog::source_loc{__FILE__, __LINE__, SPDLOG_FUNCTION},  \
                        level,                                                    \
                        __VA_ARGS__);                                             \
        }                                                                         \
    } while (0)

#define MCP_LOG_TRACE(...)    MCP_LOG(spdlog::level::trace, __VA_ARGS__)
#define MCP_LOG_DEBUG(...)    MCP_LOG(spdlog::level::debug, __VA_ARGS__)
#define MCP_LOG_INFO(...)     MCP_LOG(spdlog::level::info, __VA_ARGS__)
#define MCP_LOG_WARN(...)     MCP_LOG(spdlog::level::warn, __VA_ARGS__)
#define MCP_LOG_ERROR(...)    MCP_LOG(spdlog::level::err, __VA_ARGS__)
#define MCP_LOG_CRITICAL(...) MCP_LOG(spdlog::level::critical, __VA_ARGS__)


// 条件日志
// condition 为 true 时才打印
#define MCP_LOG_DEBUG_IF(condition, ...)  \
    do {                                  \
        if (condition) {                  \
            MCP_LOG_DEBUG(__VA_ARGS__);   \
        }                                 \
    } while (0)
