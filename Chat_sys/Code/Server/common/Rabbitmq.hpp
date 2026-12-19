#include <ev.h>
#include <amqpcpp.h>
#include <amqpcpp/libev.h>
#include <openssl/ssl.h>
#include <openssl/opensslv.h>
#include "Logger.hpp"

class MQclient {
public:
    using Message_callback = std::function<void(const std::string &message, uint64_t size)>;

    MQclient(
        const std::string &user, 
        const std::string &pswd, 
        const std::string &host
    ) : _loop(EV_DEFAULT) {
        _handler = std::make_unique<AMQP::LibEvHandler>(_loop);
        std::string addr = "amqp://" + user + ":" + pswd + "@" + host + "/";
        AMQP::Address address(addr);
        _conn = std::make_unique<AMQP::TcpConnection> (_handler.get(), address);
        _channel = std::make_unique<AMQP::TcpChannel> (_conn.get());

        _loop_thread = std::thread([this] () {
            ev_run(_loop, 0);
        });
    }

    ~MQclient() {
        struct ev_async async_watcher;
        ev_async_init(&async_watcher, [] (struct ev_loop *loop, ev_async *watcher, int32_t revents) {
            ev_break(loop, EVBREAK_ALL);
        });
        ev_async_start(_loop, &async_watcher);
        ev_async_send(_loop, &async_watcher);
        _loop_thread.join();
        ev_async_stop(_loop, &async_watcher);
        _channel.reset();
        _conn.reset();
        _handler.reset();
        ev_loop_destroy(_loop);
    }

    void declare_copt(
        const std::string &exchange_name, 
        const std::string &queue, 
        const std::string &routine_key, 
        AMQP::ExchangeType exchange_type = AMQP::ExchangeType::direct,
        int queue_type = AMQP::durable
    ) {
        auto defer = &_channel->declareExchange(exchange_name, exchange_type);
        defer->onError([] (const char *message) {
            LOG_CRIT("exchange failed: {}", message);
            exit(0);
        });
        defer->onSuccess([] () {
            LOG_INFO("exchange sucess");
        });

        auto queue_defer = &_channel->declareQueue(queue, queue_type);
        queue_defer->onError([] (const char *message) {
            LOG_CRIT("queue failed: {}", message);
            exit(0);
        });
        queue_defer->onSuccess([] () {
            LOG_INFO("queue sucess");
        });

        auto bind_defer = &_channel->bindQueue(exchange_name, queue, routine_key);
        bind_defer->onError([] (const char *message) {
            LOG_CRIT("bindQueue failed: {}", message);
            exit(0);
        });
        bind_defer->onSuccess([] () {
            LOG_INFO("bindQueue sucess");
        });
    }

    bool publish(
        const std::string &exchange,
        const std::string &msg,
        const std::string &routine_key = "routine_key"
    ) {
        bool ret = _channel->publish(exchange, routine_key, msg);
        if (!ret) {
            LOG_ERROR("{} publish failed", exchange);
            return false;
        }
        return true;
    }

    void consume(
        const std::string &queue,
        const std::string &tag,
        const Message_callback &cb
    ) {
        auto consume_defer = &_channel->consume(queue, tag);
        consume_defer->onError([] (const char *message) {
            LOG_ERROR("consume_defer failed: {}", message);
            exit(0);
        });
        consume_defer->onReceived([this, cb] (const AMQP::Message &message, uint64_t deliveryTag, bool redelivered) {
            cb(message.body(), message.bodySize());
            _channel->ack(deliveryTag);
        });
    }

private:
    struct ev_loop *_loop;
    std::unique_ptr<AMQP::LibEvHandler> _handler;
    std::unique_ptr<AMQP::TcpConnection> _conn;
    std::unique_ptr<AMQP::TcpChannel> _channel;
    std::thread _loop_thread;
};