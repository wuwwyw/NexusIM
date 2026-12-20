#pragma once
#include <string>
#include <memory>
#include <vector>
#include <iostream>
#include <odb/mysql/database.hxx>
#include <odb/database.hxx>
#include "user-odb.hxx"
#include "Logger.hpp"

class UserTable{
public:
    UserTable(
        const std::string& user,
        const std::string& passwd,
        const std::string& db_name,
        const std::string& host,
        int port,
        size_t conn_pool_count
    ) {
        std::unique_ptr<odb::mysql::connection_factory> pool(
            new odb::mysql::connection_pool_factory(conn_pool_count)
        );

        _db = std::shared_ptr<odb::database> (
            new odb::mysql::database(
                user.c_str(), passwd.c_str(), db_name.c_str(), 
                host.c_str(), port, 0, "utf8", 0, std::move(pool)
            )
        );
    }

    UserTable(const std::shared_ptr<odb::database> &db) : _db(db) {}

    bool insert(const std::unique_ptr<User> &user) {
        try {
            auto tran = transaction(_db);
            _db->persist(*user);
            tran->commit();
            return true;
        } catch (const std::exception &e) {
            LOG_ERROR("mysql插入用户信息失败: {}", e.what());
            throw;
        }
    }

    bool update(const std::unique_ptr<User> &user) {
        try {
            auto tran = transaction(_db);
            _db->update(*user);
            tran->commit();
            return true;
        } catch (const std::exception &e) {
            LOG_ERROR("mysql更新用户信息失败: {}", e.what());
            throw;
        }
    }

    std::unique_ptr<User> select_by_nickname(const std::string& nickname) {
        try {
            auto tran = transaction(_db);
            typedef odb::query<User> query;
            std::unique_ptr <User> res(
                _db->query_one<User>(query::nickname == nickname)
            );
            tran->commit();
            return res;
        } catch (const std::exception &e) {
            LOG_ERROR("mysql用户名查询失败: {}", e.what());
            throw;
        }
    }

    std::unique_ptr<User> select_by_phone(const std::string& phone) {
        try {
            auto tran = transaction(_db);
            typedef odb::query<User> query;
            std::unique_ptr <User> res(
                _db->query_one<User>(query::phone_number == phone)
            );
            tran->commit();
            return res;
        } catch (const std::exception &e) {
            LOG_ERROR("mysql手机号查询失败: {}", e.what());
            throw;
        }
    }

    std::unique_ptr<User> select_by_id(const std::string& user_id) {
        try {
            auto tran = transaction(_db);
            typedef odb::query<User> query;
            std::unique_ptr <User> res(
                _db->query_one<User>(query::user_id == user_id)
            );
            tran->commit();
            return res;
        } catch (const std::exception &e) {
            LOG_ERROR("mysql用户ID查询失败: {}", e.what());
            throw;
        }
    }

    std::vector<User> select_by_ids(const std::vector<std::string>& user_ids) {
        try {
            std::vector<User> users;
            auto tran = transaction(_db);
            typedef odb::query<User> query;
            typedef odb::result<User> result;
            result res = _db->query<User>(query::user_id.in_range(user_ids.begin(), user_ids.end()));
            for (const auto &user : res) {
                users.push_back(user);
            }
            tran->commit();
            return users;
        } catch (const std::exception &e) {
            LOG_ERROR("mysql用户ID查询多用户失败: {}", e.what());
            throw;
        }
    }

    std::vector <std::unique_ptr<User>> select_unsynced(unsigned long after_id = 0) {
        try {
            auto tran = transaction(_db);
            std::vector <std::unique_ptr<User>> users_ptr;
            typedef odb::query<User> query;
            typedef odb::result<User> result;
            result res = _db->query<User>((query::es_synced == false && query::id > after_id) + " ORDER BY id LIMIT 100");
            for (const auto &user : res) {
                users_ptr.push_back(std::make_unique<User>(user));
            }
            tran->commit();
            return users_ptr;
        } catch (const std::exception &e) {
            LOG_ERROR("es未同步用户查询失败: {}", e.what());
            throw;
        }
    }

    void mark_synced(unsigned long id) {
        try {
            auto tran = transaction(_db);

            _db->execute(
                "UPDATE `user` SET es_synced = 1 WHERE id = " + std::to_string(id)
            );

            tran->commit();
        } catch (const std::exception& e) {
            LOG_ERROR("mysql用户 {} 同步更新异常: {}", id, e.what());
        }
    }

private:
    static std::shared_ptr<odb::transaction> transaction(
        const std::shared_ptr<odb::database> &db
    ) {
        return std::make_shared<odb::transaction>(db->begin());
    }


private:
    std::shared_ptr<odb::database> _db;
};
