#pragma once
#include <sw/redis++/redis++.h>
#include <memory>
#include <chrono>
#include <boost/uuid/uuid.hpp>
#include <boost/uuid/uuid_generators.hpp>
#include <boost/uuid/uuid_io.hpp>
#include "Logger.hpp"


class Redis {
public:
    using redis = sw::redis::Redis;
    using option = sw::redis::ConnectionOptions;
    using opt_pool = sw::redis::ConnectionPoolOptions;

    Redis(const std::string &host, uint64_t port, int db = 0, int pool_size = 8) {
        option opts;
        opts.host = host;
        opts.port = port;
        opts.db = db;

        opt_pool pool_opt;
        pool_opt.size = pool_size;
        _redis = std::make_unique<redis>(opts, pool_opt);
    }

    bool create_session(const std::string& user_id, int ttl, std::string *const session_id) {
        if (ttl <= 0) return false;

        *session_id = generateSessionId();

        const std::string script = R"(
            if redis.call('EXISTS', KEYS[1], KEYS[2]) > 0 then
                return 0
            end

            redis.call('SET', KEYS[1], ARGV[1], 'EX', ARGV[3])
            redis.call('SET', KEYS[2], ARGV[2], 'EX', ARGV[3])

            return 1
        )";

        return _redis->eval<long long>(
            script,
            {"session:" + *session_id, "login:" + user_id},
            {user_id, *session_id, std::to_string(ttl)}
        ) == 1;
    }

    sw::redis::OptionalString get_user_id(const std::string &session_id) {
        return get("session:" + session_id);
    }

    bool is_login(const std::string& user_id) {
        return get("login:" + user_id).has_value();
    }

    bool remove_session(const std::string& user_id, const std::string& session_id) {
        const std::string script = R"(
            if redis.call('GET', KEYS[1]) == ARGV[1]
                and redis.call('GET', KEYS[2]) == ARGV[2] then

                redis.call('DEL', KEYS[1], KEYS[2])
                return 1
            end

            return 0
        )";

        return _redis->eval<long long>(
            script,
            {"session:" + session_id, "login:" + user_id},
            {user_id, session_id}
        ) == 1;
    }

    bool setnx(const std::string &key, const std::string &val, int time) {
        return _redis->set(
            key,
            val,
            std::chrono::seconds(time),
            sw::redis::UpdateType::NOT_EXIST
        );
    }

    void set(const std::string &key, const std::string &val, int time) {
        _redis->set(key, val, std::chrono::seconds(time));
    }

    void del(const std::string &key) {
        _redis->del(key);
    }

    sw::redis::OptionalString get(const std::string &key) {
        return _redis->get(key);
    }

    bool compare_and_del(const std::string &key, const std::string &val) {
        static const std::string script = R"(
            if redis.call('GET', KEYS[1]) == ARGV[1] then
                return redis.call('DEL', KEYS[1])
            end
            return 0
        )";

        return _redis->eval<long long>(script, {key}, {val}) == 1;
    }

private:
    static std::string generateSessionId() {
        static thread_local boost::uuids::random_generator gen;
        boost::uuids::uuid id = gen();
        return "Session_" + boost::uuids::to_string(id);
    }

private:
    std::unique_ptr<redis> _redis;
};
