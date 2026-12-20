#pragma once
#include <string>
#include <memory>
#include <exception>
#include <nlohmann/json.hpp>
#include <alibabacloud/Dypnsapi20170525.hpp>
#include <openssl/rand.h>
#include "../common/Config.hpp"
#include "../common/Redis.hpp"
#include "Logger.hpp"

namespace Dypns = AlibabaCloud::Dypnsapi20170525;
using Config = AlibabaCloud::OpenApi::Utils::Models::Config;
using json = nlohmann::json;

class SmsClient {
public:
    SmsClient(const std::string &id, const std::string &secret) {
        Config config;
        config.setAccessKeyId(id);
        config.setAccessKeySecret(secret);
        config.setEndpoint("dypnsapi.aliyuncs.com");

        _client = std::make_unique<Dypns::Client>(config);
    }

    bool send(const std::string &phone, size_t size, Redis &redis, std::string &code_id) {
        try {
            std::string code = generate_code(size);

            if (!redis.setnx("limit:" + phone, "1", 60)) {
                LOG_WARN("验证码发送过于频繁");
                return false;
            }

            code_id = generate_code_id();
            redis.set("code:" + phone, code_id + ":" + code, 300);

            Dypns::Models::SendSmsVerifyCodeRequest request;
            request.setPhoneNumber(phone);
            request.setSignName("恒创联众");
            request.setTemplateCode("100001");

            json param;
            param["code"] = code;
            param["min"] = "5";

            request.setTemplateParam(param.dump());

            Dypns::Models::SendSmsVerifyCodeResponse response = _client->sendSmsVerifyCode(request);
            auto body = response.getBody();
            if (!body.getSuccess() || body.getCode() != "OK") {
                LOG_ERROR("发送失败: {}", body.getMessage());
                redis.compare_and_del("code:" + phone, code_id + ":" + code);
                return false;
            }

            return true;
        } catch (const sw::redis::Error &e) {
            LOG_ERROR("验证码存储失败: {}", e.what());
            return false;
        } catch (const std::exception &e) {
            LOG_ERROR("发送失败: {}", e.what());
            return false;
        }
    }

    bool verify(const std::string &phone, const std::string &code, Redis &redis, const std::string &code_id) {
        try {
            return redis.compare_and_del("code:" + phone, code_id + ":" + code);
        } catch (const std::exception &e) {
            LOG_ERROR("验证异常: {}", e.what());
            return false;
        }
    }

private:
    std::string generate_code_id() {
        static thread_local boost::uuids::random_generator gen;
        boost::uuids::uuid id = gen();
        return "verify_" + boost::uuids::to_string(id);
    }

    std::string generate_code(size_t size) {
        std::string code;
        if (size < 4 || size > 8) {
            throw std::invalid_argument("验证码长度非法");
        }

        while (code.size() < size) {
            unsigned char num;
            if (RAND_bytes(&num, 1) != 1) {
                throw std::runtime_error("验证码生成失败");
            }

            if (num < 250) {
                code += ('0' + num%10);
            }
        }
        return code;
    }

private:
    std::unique_ptr<Dypns::Client> _client;
};