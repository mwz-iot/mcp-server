#include "config/Config.h"

#include <fstream>
#include <iostream>

Config& Config::GetInstance(){
    static Config instance;
    return instance;
}

bool Config::LoadFromFile(const std::string& path){
    std::ifstream file(path);

     if (!file.is_open()) {
        std::cerr << "Failed to open config file: " << path << std::endl;
        loaded_ = false;
        return false;
    }

    try{
        file >> data_;

        loaded_ = true;
        return true;

    }catch (const std::exception& e){
        std::cerr << "Failed to parse config file: " << e.what() << std::endl;
        loaded_ = false;
        return false;
    }


}
//配置是否加载成功
bool Config::IsLoaded() const{
    return loaded_;
}

int Config::GetServerPort() const {
    // 如果配置文件里没有 server 字段，或者 server 不是一个 JSON 对象，那就直接返回默认端口 8080 
     if (!data_.contains("server") || !data_["server"].is_object()) {
        return 8080;
    }
    
    int port = data_["server"].value("port", 8080);

    if(port<=0 || port >65535){
        return 8080;
    }
    return port;
}

std::string Config::GetLogFilePath() const {
    if (!data_.contains("log") || !data_["log"].is_object()) {
        return "logs/app.log";
    }

    return data_["log"].value("file", "logs/app.log");
}

// 获取日志等级
std::string Config::GetLogLevel() const {
    // 如果没有 log 字段，默认日志等级是 info
    if (!data_.contains("log") || !data_["log"].is_object()) {
        return "info";
    }

    // 从 log 对象中读取 level
    // 如果没有 level，就使用默认值 info
    std::string level = data_["log"].value("level", "info");

    // 校验日志等级是否合法
    // 这些是 spdlog 常见的日志等级
    if (level != "trace" &&
        level != "debug" &&
        level != "info" &&
        level != "warn" &&
        level != "error" &&
        level != "critical") {
        return "info";
    }

    return level;
}

