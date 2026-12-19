#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unordered_map>

namespace nexus_config {

// CMake 只传入文件路径。手动编译的示例默认从当前工作目录读取 .env。
inline std::unordered_map<std::string, std::string> read_settings() {
    const char* path = std::getenv("NEXUSIM_ENV_FILE");
    if (!path) {
#ifdef NEXUSIM_DEFAULT_ENV_FILE
        path = NEXUSIM_DEFAULT_ENV_FILE;
#else
        path = ".env";
#endif
    }

    std::ifstream input(path);
    std::unordered_map<std::string, std::string> settings;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;
        const auto pos = line.find('=');
        if (pos == std::string::npos || pos == 0) continue;
        // 保留第一个等号之后的所有字符，包括密码中的 #、空格和等号。
        settings[line.substr(0, pos)] = line.substr(pos + 1);
    }
    return settings;
}

inline std::string get(const char* key, const char* fallback = "") {
    if (const char* value = std::getenv(key)) return value;
    static const auto settings = read_settings();
    const auto it = settings.find(key);
    return it == settings.end() ? std::string(fallback) : it->second;
}

} // namespace nexus_config

// 文件存储与 RPC
inline const std::string STORAGEPATH = nexus_config::get("NEXUSIM_STORAGE_PATH", "./storage");
inline const std::string host = nexus_config::get("NEXUSIM_ETCD_URL", "http://127.0.0.1:2379");
inline const std::string prefix = "/NexusiM/test/";
inline constexpr int reactor_num = 4;
inline constexpr std::size_t event_size = 1024;
inline constexpr std::uint64_t WebSocket_port = 8080;

// Elasticsearch
inline const std::string NEXUS_ES_URL = nexus_config::get("NEXUSIM_ES_URL", "https://127.0.0.1:9200");
inline const std::string NEXUS_ES_USER = nexus_config::get("NEXUSIM_ES_USER", "elastic");
inline const std::string NEXUS_ES_PASSWORD = nexus_config::get("NEXUSIM_ES_PASSWORD");
inline const std::string NEXUS_ES_CA_FILE = nexus_config::get("NEXUSIM_ES_CA_FILE");

// ODB / MySQL
inline const std::string ODB_HOST = nexus_config::get("NEXUSIM_DB_HOST", "127.0.0.1");
inline constexpr std::uint64_t ODB_PORT = 3306;
inline const std::string ODB_DB = nexus_config::get("NEXUSIM_DB_NAME", "TestDB");
inline const std::string ODB_USER = nexus_config::get("NEXUSIM_DB_USER");
inline const std::string ODB_PSWD = nexus_config::get("NEXUSIM_DB_PASSWORD");
inline const std::string ODB_CAST = "Utf-8";
inline constexpr std::uint32_t ODB_MAX_POOL = 3;

// RabbitMQ / Redis
inline const std::string MQ_USER = nexus_config::get("NEXUSIM_MQ_USER");
inline const std::string MQ_PSWD = nexus_config::get("NEXUSIM_MQ_PASSWORD");
inline const std::string MQ_HOST = nexus_config::get("NEXUSIM_MQ_HOST", "127.0.0.1:5672");
inline const std::string REDIS_HOST = nexus_config::get("NEXUSIM_REDIS_HOST", "127.0.0.1");
inline constexpr std::uint64_t REDIS_PORT = 6379;

// 阿里云短信 / 百度语音识别
inline const std::string SMS_ID = nexus_config::get("NEXUSIM_SMS_ID");
inline const std::string SMS_SECRET = nexus_config::get("NEXUSIM_SMS_SECRET");
inline const std::string ASR_key = nexus_config::get("NEXUSIM_ASR_KEY");
inline const std::string ASR_Secret = nexus_config::get("NEXUSIM_ASR_SECRET");
