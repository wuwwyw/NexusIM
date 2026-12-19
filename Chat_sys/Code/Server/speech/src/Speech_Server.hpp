#pragma once
#include <stdexcept>
#include <string>
#include "Asr.hpp"
#include "Config.hpp"
#include "Logger.hpp"
#include "NexusRPC/Rpc_server.hpp"
#include "speech.pb.h"

class SpeechServer {
public:
    SpeechServer(
        const std::string &host,
        uint64_t port,
        const std::string &instance_id,
        const std::string &api,
        const std::string &secret
    ) : _asr(api, secret), _server(host, port, prefix + "speech/" + instance_id) {
        if (!_server.register_method(
            "speech", 
            "SpeechRecognition", 
            [this] (
                const std::string &payload,
                nexus_rpc::Rpc_response &response
            ) {
                SpeechRecognition(payload, response);
            }
        )) {
            throw std::runtime_error("语音识别方法注册失败");
        }
    }

    ~SpeechServer() {
        _server.request_stop();
    }

    void start() {
        _server.loop();
    }

private:
    void SpeechRecognition(const std::string &payload, nexus_rpc::Rpc_response &response) {
        bite_im::SpeechRecognitionReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 SpeechRecognitionReq");
            return ;
        }

        bite_im::SpeechRecognitionRsp rsp;
        rsp.set_request_id(req.request_id());
        const auto &audio = req.speech_content();
        std::string text;
        if (audio.empty()) {
            rsp.set_errmsg("音频数据为空");
        } else if (audio.size() % 2 != 0) {
            rsp.set_errmsg("16 位 PCM 音频数据不完整");
        } else if (!_asr.recognize(audio, text) || text.empty()) {
            rsp.set_errmsg("语音识别失败");
        } else {
            rsp.set_success(true);
            rsp.set_recognition_result(text);
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 SpeechRecognitionRsp 失败");
            return;
        }
        response.set_status(0);
    }

private:
    AsrClient _asr;
    Rpc_server _server;
};
