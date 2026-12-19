#pragma once
#include <string>
#include <chrono>
#include <mutex>
#include <cpr/cpr.h>
#include <nlohmann/json.hpp>
#include <openssl/evp.h>
#include "Logger.hpp"

using json = nlohmann::json;

class AsrClient {
public:
    AsrClient(
        const std::string &api,
        const std::string &secret
    ) : _api_key(api), _secret_key(secret) {
        if (!get_token()) {
            throw std::runtime_error("语音识别客户端初始化失败");
        }
    }

    bool recognize(const std::string &audio, std::string &text, const std::string &format = "pcm", int rate = 16000) {
        if (audio.empty()) {
            LOG_ERROR("音频数据为空");
            return false;
        }

        std::string token;
        if (!check_token(token)) {
            LOG_ERROR("识别错误");
            return false;
        }

        std::string encoded = base64_encode(audio);

        json request;
        request["format"] = format;
        request["rate"] = rate;
        request["channel"] = 1;
        request["cuid"] = "NexusIM";
        request["model"] = "qianfan-asr-v1";
        request["token"] = token;
        request["speech"] = encoded;
        request["len"] = audio.size();

        auto response = cpr::Post(
            cpr::Url{"https://aip.baidubce.com/rest/2.0/speech/publiccloudspeech/v1/voice/server_api"},
            cpr::Header{{"Content-Type", "application/json"}},
            cpr::Body{request.dump()},
            cpr::Timeout{30000}
        );

        if (response.error.code != cpr::ErrorCode::OK) {
            LOG_ERROR("识别错误: {}", response.error.message);
            return false;
        }

        if (response.status_code != 200) {
            LOG_ERROR("识别错误: {}, return HTTP: {}", response.error.message, response.status_code);
            return false;
        }

        auto rsp = json::parse(response.text,nullptr, false);
        if (
            rsp.is_discarded() ||
            !rsp.contains("err_no") ||
            !rsp.contains("err_msg") ||
            !rsp["err_no"].is_number_integer() ||
            !rsp["err_msg"].is_string()
        ) {
            LOG_ERROR("响应不是预期的 response");
            return false;
        }

        int err_no = rsp["err_no"].get<int>();
        std::string err_msg = rsp["err_msg"].get<std::string>();

        if (err_no != 0) {
            LOG_ERROR("rsp 错误, err_no: {}, err_msg: {}", err_no, err_msg);
            return false;
        }

        if (
            !rsp.contains("result") ||
            !rsp["result"].is_array() ||
            rsp["result"].empty() ||
            !rsp["result"][0].is_string()
        ) {
            LOG_ERROR("响应不是预期的 response");
            return false;
        }

        std::string rsp_text = rsp["result"][0].get<std::string>();

        text = rsp_text;
        return true;
    }

private:
    bool get_token() {
        auto response = cpr::Post(
            cpr::Url{"https://aip.baidubce.com/oauth/2.0/token"},
            cpr::Payload{
                {"grant_type", "client_credentials"},
                {"client_id", _api_key},
                {"client_secret", _secret_key}
            },
            cpr::Timeout{10000}
        );

        if (response.error.code != cpr::ErrorCode::OK) {
            LOG_ERROR("token 获取失败: {}", response.error.message);
            return false;
        }

        if (response.status_code != 200) {
            LOG_ERROR("token 获取失败: {}, return HTTP: {}", response.error.message, response.status_code);
            return false;
        }
        
        auto rsp = json::parse(response.text,nullptr, false);

        if (
            rsp.is_discarded() || 
            !rsp.contains("access_token") || 
            !rsp.contains("expires_in") || 
            !rsp["access_token"].is_string() ||
            !rsp["expires_in"].is_number_integer()
        ) {
            LOG_ERROR("响应不是预期的 JSON");
            return false;
        }

        _token = rsp["access_token"].get<std::string>();
        _expire_time = std::chrono::steady_clock::now() + std::chrono::seconds(rsp["expires_in"].get<int>());
        
        return true;
    }

    bool check_token(std::string &token) {
        {
            std::lock_guard<std::mutex> lock(_mutex);
            if (std::chrono::steady_clock::now() + std::chrono::seconds(60) >= _expire_time) {
                if (!get_token()) {
                    LOG_ERROR("重新获取token失败");
                    return false;
                }
            }
            token = _token;
        }
        
        return true;
    }

    std::string base64_encode(const std::string &audio) {
        size_t len = 4 * ((audio.size() + 2) / 3) + 1;

        std::string res(len, '\0');
        int sz = EVP_EncodeBlock(
            reinterpret_cast<unsigned char*>(res.data()), 
            reinterpret_cast<const unsigned char*>(audio.data()), 
            static_cast<int>(audio.size())
        );

        res.resize(sz);
        return res;
    }

private:
    std::string _api_key;
    std::string _secret_key;
    std::string _token;
    std::chrono::steady_clock::time_point _expire_time;
    std::mutex _mutex;
};