#pragma
#include <string>
#include <nlohmann/json.hpp>

class Config{
public:
    //一个可以通过类名直接调用的函数 GetInstance 返回引用类型
    static Config& GetInstance();

    bool LoadFromFile(const std::string& path);//从指定路径加载配置文件
    bool IsLoaded() const;

    int GetServerPort() const;

    std::string GetLogFilePath() const ;//日志路径

    std::string GetLogLevel() const;//日志等级 
    //外部只能通过GetInstance获取对象
    private:
        //默认情况
        Config() = default;
        //禁止拷贝构造
        Config(const Config&) = delete;

        Config& operator=(const Config&) = delete;

    private:

        bool loaded_ = false;

        nlohmann::json data_;

};