#include "User_Server.hpp"

int main() {
    try {
        auto mysql = std::make_unique<UserTable>(
            ODB_USER, ODB_PSWD, ODB_DB,
            ODB_HOST, ODB_PORT, ODB_MAX_POOL
        );

        auto es = std::make_unique<ESUser>(
            NEXUS_ES_URL, NEXUS_ES_USER,
            NEXUS_ES_PASSWORD, NEXUS_ES_CA_FILE,
            "nexusim_user"
        );

        auto redis = std::make_unique<Redis>(
            REDIS_HOST, REDIS_PORT
        );

        auto sms = std::make_unique<SmsClient>(
            SMS_ID, SMS_SECRET
        );

        UserServer server(
            "127.0.0.1", 19093, "user-1",
            std::move(mysql),
            std::move(es),
            std::move(redis),
            std::move(sms)
        );

        LOG_INFO("用户服务启动，监听 127.0.0.1:19093");
        server.start();

    } catch (const std::exception &e) {
        LOG_ERROR("用户服务异常: {}", e.what());
        return 1;
    }

    return 0;
}