#pragma once
#include "ESUser.hpp"
#include "UserTable.hpp"
#include "Redis.hpp"
#include "NexusRPC/Rpc_server.hpp"
#include "user.pb.h"
#include "Password.hpp"
#include <memory>
#include <stdexcept>
#include <atomic>
#include <thread>
#include <chrono>


class UserServer {
public:
    UserServer(
        const std::string& host,
        uint64_t port,
        const std::string& instance_id,
        std::unique_ptr<UserTable> mysql,
        std::unique_ptr<ESUser> es,
        std::unique_ptr<Redis> redis
    ) : 
        _mysql(std::move(mysql)), 
        _es(std::move(es)), 
        _redis(std::move(redis)),  
        _server(host, port, prefix + "user/" + instance_id
    ) {
        auto reg = [this] (const std::string &name, auto func) {
            if (!_server.register_method(
                        "user", 
                        name, 
                        [this, func] (const std::string& payload, nexus_rpc::Rpc_response& response) {
                            (this->*func)(payload, response);
                    }
                )
            ) {
                throw std::runtime_error(name + " 注册失败");
            }
        };

        reg("UserRegister", &UserServer::UserRegister);
        reg("UserLogin", &UserServer::UserLogin);

        _es_sync_thread = std::thread([this]() {
            es_sync_loop();
        });
    }

    ~UserServer() {
        _server.request_stop();

        _stop_sync.store(true);

        if (_es_sync_thread.joinable()) {
            _es_sync_thread.join();
        }
    }

    void start() {
        _server.loop();
    }

private:
    static std::string generateUserId() {
        static thread_local boost::uuids::random_generator gen;
        boost::uuids::uuid id = gen();
        return "user_" + boost::uuids::to_string(id);
    }

    void es_sync_loop() {
        unsigned long after_id = 0;
        while (!_stop_sync.load()) {
            try {
                auto users = _mysql->select_unsynced(after_id);
                for (const auto &user : users) {
                    if (_stop_sync.load()) return ;

                    after_id = user->id();
                    if (_es->insert(user, true)) {
                        _mysql->mark_synced(after_id);
                    } else {
                        LOG_ERROR("用户同步ES失败: {}", user->user_id());
                    }
                }

                if (users.size() == 100) {
                    continue;
                }
                after_id = 0;
            } catch (const std::exception& e) {
                LOG_ERROR("ES同步线程异常: {}", e.what());
                after_id = 0;
            }

            std::this_thread::sleep_for(
                std::chrono::seconds(2)
            );
        }

    }

    void UserRegister(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::UserRegisterReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 UserRegisterReq");
            return ;
        }

        bite_im::UserRegisterRsp rsp;
        rsp.set_success(true);
        rsp.set_request_id(req.request_id());

        if (req.nickname().empty() || req.password().empty()) {
            rsp.set_success(false);
            rsp.set_errmsg("名称或密码非法");
        } else {
            try {
                if (_mysql->select_by_nickname(req.nickname()) != nullptr) {
                    rsp.set_success(false);
                    rsp.set_errmsg("用户名被占用");
                }
            } catch (const std::exception &e) {
                response.set_status(3);
                response.set_error_message("数据库查询错误");
                return ;
            }
        }

        if (rsp.success()) {
            const std::string user_id = generateUserId();
            std::string pswd;
            try {
                pswd = PasswordUilt::hash(req.password());
            } catch (const std::exception &e) {
                response.set_status(4);
                response.set_error_message("密码加密失败");
                return ;
            }
            auto user = std::make_unique<User>(user_id, req.nickname(), pswd);

            try {
                if (!_mysql->insert(std::move(user))) {
                    rsp.set_success(false);
                    rsp.set_errmsg("用户注册失败");
                }
            } catch (const std::exception &e) {
                response.set_status(3);
                response.set_error_message("数据库插入错误");
                return ;
            }
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 UserRegisterRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void UserLogin(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::UserLoginReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 UserLoginReq");
            return ;
        }

        bite_im::UserLoginRsp rsp;
        rsp.set_request_id(req.request_id());
        rsp.set_success(true);

        try {
            auto user = _mysql->select_by_nickname(req.nickname());
            if (user != nullptr) {
                if (_redis->is_login(user->user_id())) {
                    rsp.set_success(false);
                    rsp.set_errmsg("该账号正在别处登录");
                } else if (!user->password()) {
                    rsp.set_success(false);
                    rsp.set_errmsg("该账号没有设置密码");
                } else if (!PasswordUilt::verify(req.password(), *user->password())) {
                    rsp.set_success(false);
                    rsp.set_errmsg("密码不正确");
                } else if (!_redis->create_session(user->user_id(), 604800, rsp.mutable_login_session_id())) {
                    rsp.clear_login_session_id();
                    rsp.set_success(false);
                    rsp.set_errmsg("创建session_id失败");
                }
            } else {
                rsp.set_success(false);
                rsp.set_errmsg("用户不存在");
            }
        } catch (const std::exception &e) {
            LOG_ERROR("登录异常: {}", e.what());
            response.set_status(3);
            response.set_error_message("登录服务异常");
            return ;
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 UserLoginRsp 失败");
            return ;
        }
        response.set_status(0);
    }

private:
    std::unique_ptr<UserTable> _mysql;
    std::unique_ptr<ESUser> _es;
    std::unique_ptr<Redis> _redis;
    Rpc_server _server;
    std::atomic<bool> _stop_sync{false};
    std::thread _es_sync_thread;
};