#include <iostream>
#include <fstream>
#include <iterator>
#include "../../common/NexusRPC/NexusRPC/Rpc_uesr.hpp"
#include "../../proto/speech.pb.h"

int main() {
    // 1. 读取音频文件
    std::ifstream file("Chat_sys/tools/16k.pcm", std::ios::binary);
    if (!file.is_open()) {
        LOG_ERROR("音频文件打开失败");
        return 1;
    }

    std::string audio(
        (std::istreambuf_iterator<char>(file)),
        std::istreambuf_iterator<char>()
    );

    // 2. 构造业务请求
    bite_im::SpeechRecognitionReq req;
    req.set_request_id("test-001");
    req.set_speech_content(audio);

    // 3. 序列化
    std::string payload;
    if (!req.SerializeToString(&payload)) {
        LOG_ERROR("请求序列化失败");
        return 1;
    }

    // 4. 发起 RPC 调用
    Rpc_user client;
    nexus_rpc::Rpc_response response;

    if (!client.Call("speech", "SpeechRecognition",
                     payload, response, 45000)) {
        LOG_ERROR("RPC 调用失败");
        return 1;
    }

    // 5. 检查 RPC 状态
    if (response.status() != 0) {
        LOG_ERROR("RPC 处理失败: {}", response.error_message());
        return 1;
    }

    // 6. 反序列化业务响应
    bite_im::SpeechRecognitionRsp rsp;
    if (!rsp.ParseFromString(response.payload())) {
        LOG_ERROR("响应反序列化失败");
        return 1;
    }

    // 7. 检查业务结果
    if (!rsp.success()) {
        LOG_ERROR("语音识别失败: {}", rsp.errmsg());
        return 1;
    }

    LOG_INFO("请求ID: {}", rsp.request_id());
    LOG_INFO("识别结果: {}", rsp.recognition_result());

    return 0;
}