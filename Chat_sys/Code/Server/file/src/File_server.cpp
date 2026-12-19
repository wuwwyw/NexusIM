#include "File_server.hpp"

int main() {
    try {
        FileServer server("127.0.0.1", 19092, "file-1");
        LOG_INFO("文件存储服务启动，监听 127.0.0.1:19092");
        server.start();
    } catch (const std::exception &e) {
        LOG_ERROR("文件存储服务异常: {}", e.what());
        return 1;
    }
    return 0;
}