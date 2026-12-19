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
    for (int i = 0; i < 10; ++i) {
        std::string mess = "hello world-" + std::to_string(i);
        mq_client.publish(FLAGS_exchange_name, mess, FLAGS_routine_key);
    }
    sleep(10);
    return 0;
}