#include <iostream>
#include <cstdlib>
#include <alibabacloud/Dypnsapi20170525.hpp>
#include "../../Code/Server/common/SmsClient.hpp"

using Config = AlibabaCloud::OpenApi::Utils::Models::Config;

int main() {
    const auto phone = nexus_config::get("NEXUSIM_SMS_TEST_PHONE");
    if (phone.empty() || SMS_ID.empty() || SMS_SECRET.empty()) {
        std::cerr << "请先配置短信凭据和 NEXUSIM_SMS_TEST_PHONE\n";
        return 1;
    }
    SmsClient SClient(SMS_ID, SMS_SECRET);
    Redis redis{REDIS_HOST, REDIS_PORT};
    if (!SClient.send(phone, 4, redis)) return 1;
    std::string code;
    std::cin >> code;

    if (SClient.verify(phone, code, redis)) {
        LOG_INFO("验证成功");
    } else {
        LOG_ERROR("验证失败");
    }

    // 再次验证，应该失败
    if (!SClient.verify(phone, code, redis)) {
        LOG_INFO("验证码已失效");
    }

    return 0;
}