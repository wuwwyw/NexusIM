#include "../src/UserTable.hpp"
#include "Config.hpp"
#include <gflags/gflags.h>
#include <mysql/mysqld_error.h>
#include <odb/exceptions.hxx>
#include <odb/mysql/connection-factory.hxx>
#include <odb/mysql/exceptions.hxx>
#include <iostream>
#include <memory>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

DEFINE_string(host, ODB_HOST, "MySQL host");
DEFINE_int32(port, ODB_PORT, "MySQL port");
DEFINE_string(db, ODB_DB, "Test database");
DEFINE_string(user, ODB_USER, "MySQL user");
DEFINE_string(pswd, "", "MySQL password (defaults to Config.hpp)");
DEFINE_string(cest, "utf8mb4", "MySQL character set");
DEFINE_int32(max_pool, ODB_MAX_POOL, "Maximum connections");

namespace {

using Users = std::vector<std::unique_ptr<User>>;

// 只清理本次插入成功的行，同时核对自增主键和业务 ID。
void cleanup(odb::database& db, const Users& inserted) {
    if (inserted.empty()) return;
    using Query = odb::query<User>;
    odb::transaction tran(db.begin());
    for (const auto& user : inserted) {
        auto id = odb::object_traits<User>::id(*user);
        auto count = db.erase_query<User>(Query::id == id && Query::user_id == user->user_id());
        if (count != 1) throw std::runtime_error("清理失败: " + user->user_id());
    }
    tran.commit();
    std::cout << "已清理本次插入的 " << inserted.size() << " 条测试记录\n";
}

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
    std::cout << "[通过] " << message << '\n';
}

void testUserTable(UserTable& table, Users& inserted) {
    std::random_device random;
    const auto suffix = std::to_string(std::uniform_int_distribution<int>(100000000, 999999999)(random));
    const std::string first = "test_user_" + suffix;
    const std::string second = "test_phone_" + suffix;
    const std::string missing = "test_missing_" + suffix;
    const std::string nickname = "test_" + suffix;
    const std::string new_name = "new_" + suffix;
    const std::string phone = "13" + suffix;
    std::cout << "本次测试编号: " << suffix << std::endl;

    inserted.reserve(3);
    auto insert = [&](std::unique_ptr<User> user) {
        // 这些临时记录只测试 MySQL，避免后台同步线程把它们写入业务 ES 索引。
        user->es_synced(true);
        if (!table.insert(user)) return false;
        inserted.push_back(std::move(user));
        return true;
    };
    check(insert(std::make_unique<User>(first, nickname, "test_hash")), "插入用户名注册的用户");
    check(insert(std::make_unique<User>(second, phone)), "插入手机号注册的用户");

    auto by_name = table.select_by_nickname(nickname);
    check(by_name && by_name->user_id() == first &&
          by_name->password() && *by_name->password() == "test_hash" &&
          by_name->phone_number().null(), "按昵称查询，未绑定手机号为 NULL");

    auto by_phone = table.select_by_phone(phone);
    check(by_phone && by_phone->user_id() == second &&
          by_phone->nickname() && *by_phone->nickname() == second &&
          by_phone->password().null(), "按手机号查询，默认昵称为用户 ID，密码为 NULL");

    auto by_id = table.select_by_id(first);
    check(by_id && by_id->user_id() == first && by_id->nickname() && *by_id->nickname() == nickname,
          "按业务用户 ID 查询");
    check(!table.select_by_id(missing), "不存在的用户返回空指针");

    std::cout << "[预期] 下一次插入会触发昵称唯一索引错误\n" << std::flush;
    bool rejected = false;
    try {
        insert(std::make_unique<User>(missing, nickname, "other_hash"));
    } catch (const odb::object_already_persistent&) {
        rejected = true;
    } catch (const odb::mysql::database_exception& e) {
        if (e.error() != ER_DUP_ENTRY) throw;
        rejected = true;
    }
    check(rejected && !table.select_by_id(missing), "拒绝重复昵称，未写入新记录");

    // IN 查询不保证返回顺序，重复的 ID 也只应返回一条记录。
    auto users = table.select_by_ids({second, missing, first, second});
    std::set<std::string> ids;
    for (const auto& user : users) ids.insert(user.user_id());
    check(users.size() == 2 && ids.count(first) && ids.count(second),
          "批量查询仅返回两个匹配的用户");
    check(table.select_by_ids({}).empty(), "空 ID 列表返回空结果");

    // 复用插入时已回填主键的对象，更新后仍由 inserted 持有，供清理使用。
    const auto& first_user = inserted.front();
    first_user->nickname(new_name);
    first_user->description("测试签名");
    first_user->avatar_id("avatar_001");
    check(table.update(first_user), "更新昵称、签名和头像 ID");

    auto updated = table.select_by_id(first);
    check(updated && updated->id() == by_id->id() &&
          updated->nickname() && *updated->nickname() == new_name &&
          updated->description() && *updated->description() == "测试签名" &&
          updated->avatar_id() && *updated->avatar_id() == "avatar_001",
          "重新查询确认修改已保存");
    check(!table.select_by_nickname(nickname), "旧昵称已失效");
    auto renamed = table.select_by_nickname(new_name);
    check(renamed && renamed->user_id() == first, "新昵称仍指向原用户");
}

} // namespace

int main(int argc, char* argv[]) {
    gflags::ParseCommandLineFlags(&argc, &argv, true);
    try {
        if (FLAGS_port < 1 || FLAGS_port > 65535 || FLAGS_max_pool < 1) {
            throw std::invalid_argument("端口应为 1~65535，连接池大小应大于 0");
        }
        auto db = std::make_shared<odb::mysql::database>(
            FLAGS_user, FLAGS_pswd.empty() ? ODB_PSWD : FLAGS_pswd,
            FLAGS_db, FLAGS_host, FLAGS_port, nullptr, FLAGS_cest, 0,
            std::make_unique<odb::mysql::connection_pool_factory>(FLAGS_max_pool));
        UserTable table(db);
        Users inserted;
        try {
            testUserTable(table, inserted);
        } catch (...) {
            cleanup(*db, inserted);
            throw;
        }
        cleanup(*db, inserted);
        std::cout << "UserTable 全部测试通过\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "[失败] " << e.what() << '\n';
        return 1;
    }
}
