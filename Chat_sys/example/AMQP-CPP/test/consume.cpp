#include "../../../Code/Server/common/Config.hpp"
#include "../../../Code/Server/common/Rabbitmq.hpp"
#include "gflags/gflags.h"

DEFINE_string(user, MQ_USER, "user");
DEFINE_string(pswd, "", "password override");
DEFINE_string(host, "127.0.0.1:5672/", "host");
DEFINE_string(exchange_name, "test-exchange", "exchange_name");
DEFINE_string(queue, "test-queue", "queue");
DEFINE_string(routine_key, "test-queue-key", "routine_key");

int main(int argc, char *argv[]) {
    google::ParseCommandLineFlags(&argc, &argv, true);
    MQclient mq_client(FLAGS_user, FLAGS_pswd.empty() ? MQ_PSWD : FLAGS_pswd, FLAGS_host);

    mq_client.declare_copt(FLAGS_exchange_name, FLAGS_queue, FLAGS_routine_key);
    mq_client.consume(FLAGS_queue, "consume-tag", [] (const std::string &message, uint64_t size) {
        std::string msg = message.substr(0, size);
        std::cout << msg << std::endl;
    });

    sleep(10);
    return 0;
}