#pragma once
#include "ESUser.hpp"
#include "UserTable.hpp"
#include "Redis.hpp"
#include "NexusRPC/Rpc_server.hpp"
#include "user.pb.h"
#include "file.pb.h"
#include "Password.hpp"
#include "SmsClient.hpp"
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
        std::unique_ptr<Redis> redis,
        std::unique_ptr<SmsClient> sms
    ) : 
        _mysql(std::move(mysql)), 
        _es(std::move(es)), 
        _redis(std::move(redis)),
        _sms(std::move(sms)),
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
        reg("GetPhoneVerifyCode", &UserServer::GetPhoneVerifyCode);
        reg("PhoneRegister", &UserServer::PhoneRegister);
        reg("PhoneLogin", &UserServer::PhoneLogin);
        reg("GetUserInfo", &UserServer::GetUserInfo);
        reg("GetMultiUserInfo", &UserServer::GetMultiUserInfo);
        reg("SetUserAvatar", &UserServer::SetUserAvatar);
        reg("SetUserNickname", &UserServer::SetUserNickname);
        reg("SetUserDescription", &UserServer::SetUserDescription);
        reg("SetUserPhoneNumber", &UserServer::SetUserPhoneNumber);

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
                } else if (!_redis->create_session(user->user_id(), 604800, *rsp.mutable_login_session_id())) {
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

    void GetPhoneVerifyCode(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::PhoneVerifyCodeReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 PhoneVerifyCodeReq");
            return ;
        }

        bite_im::PhoneVerifyCodeRsp rsp;
        rsp.set_request_id(req.request_id());
        if (!_sms->send(req.phone_number(), 6, *_redis, *rsp.mutable_verify_code_id())) {
            rsp.clear_verify_code_id();
            rsp.set_success(false);
            rsp.set_errmsg("获取验证码失败");
        } else {
            rsp.set_success(true);
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 PhoneVerifyCodeRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void PhoneRegister(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::PhoneRegisterReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 PhoneRegisterReq");
            return ;
        }

        bite_im::PhoneRegisterRsp rsp;
        rsp.set_success(true);
        rsp.set_request_id(req.request_id());
        if (!_redis->compare_and_del("code:" + req.phone_number(), req.verify_code_id() + ":" + req.verify_code())) {
            rsp.set_success(false);
            rsp.set_errmsg("验证失败");
        } else {
            auto user = _mysql->select_by_phone(req.phone_number());
            if (user) {
                rsp.set_success(false);
                rsp.set_errmsg("改手机号已经注册账号");
            } else {
                std::string user_id = generateUserId();
                try {
                    _mysql->insert(
                        std::make_unique<User>(user_id, req.phone_number())
                    );
                } catch (const std::exception &e) {
                    LOG_ERROR("注册异常: {}", e.what());
                    response.set_status(3);
                    response.set_error_message("注册服务异常");
                    return ;
                }
            }
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 PhoneRegisterRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void PhoneLogin(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::PhoneLoginReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 PhoneLoginReq");
            return ;
        }

        bite_im::PhoneLoginRsp rsp;
        rsp.set_request_id(req.request_id());
        rsp.set_success(true);
        if (!_redis->compare_and_del("code:" + req.phone_number(), req.verify_code_id() + ":" + req.verify_code())) {
            rsp.set_success(false);
            rsp.set_errmsg("验证失败");
        } else {
            try {
                auto user = _mysql->select_by_phone(req.phone_number());
                if (!user) {
                    rsp.set_success(false);
                    rsp.set_errmsg("用户不存在");
                } else if (_redis->is_login(user->user_id())) {
                    rsp.set_success(false);
                    rsp.set_errmsg("该账号正在别处登录");
                } else if (!_redis->create_session(user->user_id(), 604800, *rsp.mutable_login_session_id())) {
                    rsp.clear_login_session_id();
                    rsp.set_success(false);
                    rsp.set_errmsg("创建session_id失败");
                }
            } catch (const std::exception &e) {
                LOG_ERROR("登录异常: {}", e.what());
                response.set_status(3);
                response.set_error_message("登录服务异常");
                return ;
            }
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 PhoneLoginRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void GetUserInfo(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::GetUserInfoReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 GetUserInfoReq");
            return ;
        }

        bite_im::GetUserInfoRsp rsp;
        rsp.set_request_id(req.request_id());
        
        try {
            if (req.session_id().empty()) {
                rsp.set_success(false);
                rsp.set_errmsg("未登录");
            } else if (auto uid = _redis->get_user_id(req.session_id());
                    !uid || uid->empty()) {
                rsp.set_success(false);
                rsp.set_errmsg("登录状态已失效");
            } else if (auto user = _mysql->select_by_id(*uid); !user) {
                rsp.set_success(false);
                rsp.set_errmsg("用户不存在");
            } else {
                auto info = rsp.mutable_user_info();
                info->set_user_id(user->user_id());
                if (user->nickname()) {
                    info->set_nickname(*user->nickname());
                }
                if (user->phone_number()) {
                    info->set_phone(*user->phone_number());
                }
                if (user->description()) {
                    info->set_description(*user->description());
                }

                if (user->avatar_id() && !user->avatar_id()->empty()) {
                    bite_im::GetSingleFileReq file_req;
                    bite_im::GetSingleFileRsp file_rsp;

                    file_req.set_request_id(req.request_id());
                    file_req.set_file_id(*user->avatar_id());

                    std::string file_payload;
                    nexus_rpc::Rpc_response file_response;

                    try {
                        thread_local Rpc_user client;
                        if (!file_req.SerializeToString(&file_payload) ||
                            !client.Call("file", "GetSingleFile",
                                        file_payload, file_response, 5000) ||
                            file_response.status() != 0 ||
                            !file_rsp.ParseFromString(file_response.payload()) ||
                            !file_rsp.success()) {

                            LOG_ERROR("获取用户头像失败");
                        } else {
                            info->set_avatar(file_rsp.file_data().file_content());
                        }
                    } catch (const std::exception &e) {
                        LOG_ERROR("获取用户头像失败: {}", e.what());
                    }
                }

                rsp.set_success(true);
            }
        } catch (const std::exception &e) {
            LOG_ERROR("获取用户信息异常: {}", e.what());
            response.set_status(3);
            response.set_error_message("获取用户信息异常");
            return ;
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 GetUserInfoRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void GetMultiUserInfo(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::GetMultiUserInfoReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 GetMultiUserInfoReq");
            return ;
        }

        bite_im::GetMultiUserInfoRsp rsp;
        rsp.set_request_id(req.request_id());

        std::vector<std::string> ids(
        req.users_id().begin(),
        req.users_id().end()
        );

        std::vector<User> users;
        try {
            if (!ids.empty()) {
                users = _mysql->select_by_ids(ids);
            }
        } catch (const std::exception &e) {
            response.set_status(3);
            response.set_error_message("获取多用户信息异常");
            return ;
        }

        auto infos = rsp.mutable_users_info();

        bite_im::GetMultiFileReq file_req;
        file_req.set_request_id(req.request_id());

        for (const auto &user : users) {
            auto &info = (*infos)[user.user_id()];
            info.set_user_id(user.user_id());

            if (user.nickname()) {
                info.set_nickname(*user.nickname());
            }
            if (user.phone_number()) {
                info.set_phone(*user.phone_number());
            }
            if (user.description()) {
                info.set_description(*user.description());
            }
            if (user.avatar_id() && !user.avatar_id()->empty()) {
                file_req.add_file_id_list(*user.avatar_id());
            }
        }

        if (file_req.file_id_list_size() > 0) {
            bite_im::GetMultiFileRsp file_rsp;
            nexus_rpc::Rpc_response file_response;
            std::string file_payload;

            try {
                thread_local Rpc_user client;

                if (!file_req.SerializeToString(&file_payload) ||
                    !client.Call("file", "GetMultiFile",
                                file_payload, file_response, 5000) ||
                    file_response.status() != 0 ||
                    !file_rsp.ParseFromString(file_response.payload()) ||
                    !file_rsp.success()) {

                    LOG_ERROR("批量获取头像失败");
                } else {
                    const auto &files = file_rsp.file_data();

                    for (const auto &user : users) {
                        if (!user.avatar_id()) continue;

                        auto it = files.find(*user.avatar_id());
                        if (it == files.end()) continue;

                        auto &info = (*infos)[user.user_id()];
                        info.set_avatar(it->second.file_content());
                    }
                }
            } catch (const std::exception &e) {
                LOG_ERROR("批量获取头像异常: {}", e.what());
            }
        }

        rsp.set_success(true);

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 GetMultiUserInfoRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void SetUserAvatar(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::SetUserAvatarReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 SetUserAvatarReq");
            return ;
        }

        bite_im::SetUserAvatarRsp rsp;
        rsp.set_request_id(req.request_id());

        try {
            if (req.session_id().empty()) {
                rsp.set_success(false);
                rsp.set_errmsg("未登录");
            } else if (req.avatar().empty()) {
                rsp.set_success(false);
                rsp.set_errmsg("头像不能为空");
            } else if (auto uid = _redis->get_user_id(req.session_id());
                    !uid || uid->empty()) {
                rsp.set_success(false);
                rsp.set_errmsg("登录状态已失效");
            } else if (auto user = _mysql->select_by_id(*uid); !user) {
                rsp.set_success(false);
                rsp.set_errmsg("用户不存在");
            } else {
                bite_im::PutSingleFileReq file_req;
                bite_im::PutSingleFileRsp file_rsp;

                file_req.set_request_id(req.request_id());

                auto data = file_req.mutable_file_data();
                data->set_file_name("avatar");
                data->set_file_size(req.avatar().size());
                data->set_file_content(req.avatar());

                std::string file_payload;
                nexus_rpc::Rpc_response file_response;

                thread_local Rpc_user client;

                if (!file_req.SerializeToString(&file_payload) ||
                    !client.Call("file", "PutSingleFile",
                                file_payload, file_response, 5000) ||
                    file_response.status() != 0 ||
                    !file_rsp.ParseFromString(file_response.payload()) ||
                    !file_rsp.success() ||
                    file_rsp.file_info().file_id().empty()) {

                    rsp.set_success(false);
                    rsp.set_errmsg("上传头像失败");

                } else {
                    user->avatar_id(file_rsp.file_info().file_id());
                    user->es_synced(false);

                    if (!_mysql->update(user)) {
                        rsp.set_success(false);
                        rsp.set_errmsg("更新用户头像失败");
                    } else {
                        rsp.set_success(true);
                    }
                }
            }
        } catch (const std::exception &e) {
            LOG_ERROR("修改用户头像异常: {}", e.what());
            response.set_status(3);
            response.set_error_message("修改用户头像异常");
            return;
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 SetUserAvatarRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void SetUserNickname(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::SetUserNicknameReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 SetUserNicknameReq");
            return ;
        }

        bite_im::SetUserNicknameRsp rsp;
        rsp.set_request_id(req.request_id());

        try {
            if (req.session_id().empty()) {
                rsp.set_success(false);
                rsp.set_errmsg("未登录");
            } else if (req.nickname().empty()) {
                rsp.set_success(false);
                rsp.set_errmsg("昵称不能为空");
            } else if (
                auto uid = _redis->get_user_id(req.session_id());
                !uid || uid->empty()
            ) {
                rsp.set_success(false);
                rsp.set_errmsg("登录状态已失效");
            } else if (auto user = _mysql->select_by_id(*uid); !user) {
                rsp.set_success(false);
                rsp.set_errmsg("用户不存在");
            } else if (user->nickname() && *user->nickname() == req.nickname()) {
                rsp.set_success(true);
            } else if (
                auto other = _mysql->select_by_nickname(req.nickname());
                other && other->user_id() != *uid
            ) {
                rsp.set_success(false);
                rsp.set_errmsg("昵称已被占用");
            } else {
                user->nickname(req.nickname());
                user->es_synced(false);

                if (!_mysql->update(user)) {
                    rsp.set_success(false);
                    rsp.set_errmsg("修改昵称失败");
                } else {
                    rsp.set_success(true);
                }
            }
        } catch (const std::exception &e) {
            LOG_ERROR("修改昵称异常: {}", e.what());
            response.set_status(3);
            response.set_error_message("修改昵称异常");
            return;
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 SetUserNicknameRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void SetUserDescription(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::SetUserDescriptionReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 SetUserDescriptionReq");
            return ;
        }

        bite_im::SetUserDescriptionRsp rsp;
        rsp.set_request_id(req.request_id());

        try {
            if (req.session_id().empty()) {
                rsp.set_success(false);
                rsp.set_errmsg("未登录");
            } else if (auto uid = _redis->get_user_id(req.session_id());
                    !uid || uid->empty()) {
                rsp.set_success(false);
                rsp.set_errmsg("登录状态已失效");
            } else if (auto user = _mysql->select_by_id(*uid); !user) {
                rsp.set_success(false);
                rsp.set_errmsg("用户不存在");
            } else {
                user->description(req.description());
                user->es_synced(false);

                if (!_mysql->update(user)) {
                    rsp.set_success(false);
                    rsp.set_errmsg("修改签名失败");
                } else {
                    rsp.set_success(true);
                }
            }
        } catch (const std::exception &e) {
            LOG_ERROR("修改签名异常: {}", e.what());
            response.set_status(3);
            response.set_error_message("修改签名异常");
            return;
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 SetUserDescriptionRsp 失败");
            return ;
        }
        response.set_status(0);
    }

    void SetUserPhoneNumber(const std::string& payload, nexus_rpc::Rpc_response& response) {
        bite_im::SetUserPhoneNumberReq req;
        if (!req.ParseFromString(payload)) {
            response.set_status(1);
            response.set_error_message("非法的 SetUserPhoneNumberReq");
            return ;
        }

        bite_im::SetUserPhoneNumberRsp rsp;
        rsp.set_request_id(req.request_id());

        try {
            rsp.set_success(false);

            if (req.session_id().empty()) {
                rsp.set_errmsg("未登录");
            } else if (
                req.phone_number().empty() ||
                req.phone_verify_code().empty() ||
                req.phone_verify_code_id().empty()
            ) {
                rsp.set_errmsg("手机号或验证码不能为空");
            } else if (
                auto uid = _redis->get_user_id(req.session_id());
                !uid || uid->empty()
            ) {
                rsp.set_errmsg("登录状态已失效");
            } else if (auto user = _mysql->select_by_id(*uid); !user) {
                rsp.set_errmsg("用户不存在");
            } else if (
                !_sms->verify(
                req.phone_number(),
                req.phone_verify_code(),
                *_redis,
                req.phone_verify_code_id()
            )) {
                rsp.set_errmsg("验证码验证失败");
            } else if (
                user->phone_number() &&
                *user->phone_number() == req.phone_number()
            ) {
                rsp.set_success(true);
            } else if (_mysql->select_by_phone(req.phone_number())) {
                rsp.set_errmsg("该手机号已被绑定");
            } else {
                user->phone_number(req.phone_number());
                user->es_synced(false);

                if (!_mysql->update(user)) {
                    rsp.set_errmsg("修改手机号失败");
                } else {
                    rsp.set_success(true);
                }
            }
        } catch (const std::exception &e) {
            LOG_ERROR("修改手机号异常: {}", e.what());
            response.set_status(3);
            response.set_error_message("修改手机号异常");
            return;
        }

        if (!rsp.SerializeToString(response.mutable_payload())) {
            response.clear_payload();
            response.set_status(2);
            response.set_error_message("序列化 SetUserPhoneNumberRsp 失败");
            return ;
        }
        response.set_status(0);
    }

private:
    std::unique_ptr<UserTable> _mysql;
    std::unique_ptr<ESUser> _es;
    std::unique_ptr<Redis> _redis;
    std::unique_ptr<SmsClient> _sms;
    Rpc_server _server;
    std::atomic<bool> _stop_sync{false};
    std::thread _es_sync_thread;
};