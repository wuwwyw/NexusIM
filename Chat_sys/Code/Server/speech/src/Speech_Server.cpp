#include "Speech_Server.hpp"

int main() {
    try {
        SpeechServer server("127.0.0.1", 19091, "speech-1", ASR_key, ASR_Secret);
        LOG_INFO("语音识别服务启动，监听 127.0.0.1:19091");
        server.start();
    } catch (const std::exception &e) {
        LOG_ERROR("语音识别服务异常: {}", e.what());
        return 1;
    }
    return 0;
}
