#pragma once
#include <string>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <regex>
#include "Logger.hpp"
#include <boost/uuid/uuid.hpp>
#include <boost/uuid/uuid_generators.hpp>
#include <boost/uuid/uuid_io.hpp>

class FileUtil {
public:
    static bool readFile(const std::string &path, std::string &content) {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open()) {
            LOG_ERROR("无法打开文件: {}", path);
            return false;
        }

        file.seekg(0, std::ios::end);
        if (!file) {
            LOG_ERROR("移动到文件末尾失败");
            return false;
        }

        std::streampos file_size = file.tellg();
        if (file_size < 0) {
            LOG_ERROR("获取文件大小失败");
            return false;
        }

        content.resize(static_cast<size_t>(file_size));
        file.seekg(0, std::ios::beg);
        if (!file) {
            LOG_ERROR("移动到文件开头失败");
            return false;
        }

        if (file_size > 0) file.read(content.data(), static_cast<std::streamsize>(file_size));

        if (file.gcount() != static_cast<std::streamsize>(file_size)) {
            LOG_ERROR("实际读取字节数不符");
            return false;
        }

        return true;
    }

    static bool writeFile(const std::string &path, const std::string &content) {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) {
            LOG_ERROR("无法打开文件: {}", path);
            return false;
        }

        if (!content.empty()) {
            file.write(content.data(), static_cast<std::streamsize>(content.size()));
            if (!file) {
                LOG_ERROR("写入失败");
                file.close();
                return false;
            }
        }

        file.close();
        if (file.fail()) {
            LOG_ERROR("关闭文件时检测到写入错误");
            return false;
        }
        return true;
    }

    static std::string generateFileId() {
        static thread_local boost::uuids::random_generator gen;
        boost::uuids::uuid id = gen();
        return "file_" + boost::uuids::to_string(id);
    }

    static bool isValidFileId(const std::string& file_id) {
        static const std::regex pattern(
            R"(file_[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})"
        );

        return std::regex_match(file_id, pattern);
    }
};