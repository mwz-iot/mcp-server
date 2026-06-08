#include "logger/Logger.h"

#include <algorithm>
#include <filesystem>
#include <vector>

#include <spdlog/sinks/rotating_file_sink.h> //文件轮转sink
#include <spdlog/sinks/stdout_color_sinks.h> //控制台颜色输出sink

namespace mcp::logger {

// 获取 Logger 单例
Logger &Logger::GetInstance() {
  // static 局部变量只会创建一次
  // C++11 以后保证初始化线程安全
  static Logger instance;
  return instance;
}

// 初始化日志系统
void Logger::Init(const std::string &logger_name,
                  const std::string &log_file_path, size_t max_file_size,
                  size_t max_files, bool console_output) {
  // 防止重复初始化
  if (initialized_) {
    return;
  }

  // sink 可以理解成“日志输出目标”
  // 一个 logger 可以有多个 sink
  std::vector<spdlog::sink_ptr> sinks;

  // 1. 控制台 sink
  if (console_output) {
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();

    // 控制台日志格式
    // %H:%M:%S.%e  时间
    // %^%l%$       彩色日志等级
    // %n           logger 名字
    // %s:%#        文件名和行号
    // %v           日志内容
    console_sink->set_pattern("[%H:%M:%S.%e] [%^%l%$] [%n] [%s:%#] %v");

    sinks.push_back(console_sink);
  }

  // 2. 文件 sink
  if (!log_file_path.empty()) {
    std::filesystem::path path(log_file_path);

    // 如果日志路径有父目录，比如 logs/app.log
    // 就自动创建 logs 目录
    if (path.has_parent_path()) {
      std::filesystem::create_directories(path.parent_path());
    }

    // rotating_file_sink_mt 表示“按大小轮转”的日志文件
    //
    // 例如：
    // logs/app.log 超过 max_file_size 后，会自动生成旧日志文件
    auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
        log_file_path, max_file_size, max_files);

    // 文件日志格式
    // 文件里不需要彩色，所以不使用 %^ %$
    file_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] [%n] [%s:%#] %v");

    sinks.push_back(file_sink);
  }

  // 如果用户既不输出控制台，也不输出文件
  // 那就默认加一个控制台输出，避免 logger 没有输出目标
  if (sinks.empty()) {
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console_sink->set_pattern("[%H:%M:%S.%e] [%^%l%$] [%n] %v");
    sinks.push_back(console_sink);
  }

  // 创建真正的 spdlog logger
  logger_ =
      std::make_shared<spdlog::logger>(logger_name, sinks.begin(), sinks.end());

  // 默认日志等级是 info
  logger_->set_level(spdlog::level::info);

  // info 及以上级别自动刷新
  // 这样重要日志能更快写入文件
  logger_->flush_on(spdlog::level::info);

  // 注册到 spdlog 全局管理器
  spdlog::register_logger(logger_);

  initialized_ = true;

  logger_->info("Logger initialized successfully - name: {}", logger_name);
}

// 判断是否已经初始化
bool Logger::IsInitialized() const { return initialized_; }

// 设置日志等级
void Logger::SetLevel(spdlog::level::level_enum level) {
  if (!logger_) {
    return;
  }

  logger_->set_level(level);
  logger_->flush_on(level);

  logger_->info("Logger level set to: {}",
                spdlog::level::to_string_view(level));
}

// 通过字符串设置日志等级
void Logger::SetLevelFromString(const std::string &level) {
  SetLevel(ParseLevel(level));
}

// 获取 spdlog logger
std::shared_ptr<spdlog::logger> Logger::GetLogger() const { return logger_; }

// 刷新日志
void Logger::Flush() { // 强制把缓冲区里的日志立刻写出去
  if (logger_) {
    logger_->flush();
  }
}

// 关闭日志系统
void Logger::Shutdown() {
  if (!initialized_ || !logger_) {
    return;
  }

  logger_->info("Logger shutting down...");
  logger_->flush();

  // 从 spdlog 全局管理器中移除
  spdlog::drop(logger_->name());

  logger_.reset();
  initialized_ = false;
}

// 字符串转日志等级
spdlog::level::level_enum Logger::ParseLevel(const std::string &level) {
  std::string lower = level;

  // 转小写
  std::transform(
      lower.begin(), lower.end(), lower.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

  if (lower == "trace") {
    return spdlog::level::trace;
  }

  if (lower == "debug") {
    return spdlog::level::debug;
  }

  if (lower == "info") {
    return spdlog::level::info;
  }

  if (lower == "warn" || lower == "warning") {
    return spdlog::level::warn;
  }

  if (lower == "error" || lower == "err") {
    return spdlog::level::err;
  }

  if (lower == "critical") {
    return spdlog::level::critical;
  }

  if (lower == "off") {
    return spdlog::level::off;
  }

  // 默认 info
  return spdlog::level::info;
}

} // namespace mcp::logger