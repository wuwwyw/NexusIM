#include "../src/ESUser.hpp"
#include "Config.hpp"
#include <algorithm>
#include <iostream>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

const std::string url = NEXUS_ES_URL;
const std::string username = NEXUS_ES_USER;
const std::string ca_file = NEXUS_ES_CA_FILE;
using Ids = std::vector<std::string>;

int failures = 0;

void check(bool ok, const char* message) {
    if (!ok) ++failures;
    std::cout << (ok ? "[通过] " : "[失败] ") << message << '\n';
}

// search() 只返回用户 ID，直接读取 _source 核对实际写入的字段。
json readSource(const std::string& index, const std::string& id) {
    const std::string id_path{cpr::util::urlEncode(id)};
    auto rsp = cpr::Get(
        cpr::Url{url + "/" + index + "/_source/" + id_path},
        cpr::Authentication{username, NEXUS_ES_PASSWORD, cpr::AuthMode::BASIC},
        cpr::Ssl(cpr::ssl::CaInfo{ca_file}), cpr::Timeout{5000}
    );
    if (rsp.error.code != cpr::ErrorCode::OK || rsp.status_code != 200) {
        throw std::runtime_error("读取文档 " + id + " 失败，HTTP " +
                                 std::to_string(rsp.status_code) + " " + rsp.error.message);
    }
    return json::parse(rsp.text);
}

void checkSearch(ESUser& es, const std::string& keyword, const Ids& exclude,
                 const Ids& expected, const char* message) {
    Ids actual;
    bool ok = es.search(keyword, exclude, actual);
    // 同分结果可能顺序不同，但不能多出、遗漏或重复任何 ID。
    const bool matched = ok && std::is_permutation(actual.begin(), actual.end(),
                                                   expected.begin(), expected.end());
    check(matched, message);
    if (!matched) {
        std::cerr << "关键词 " << keyword << "，期望 " << json(expected)
                  << "，实际 " << json(actual) << "，search 返回 " << ok << '\n';
    }
}

void testESUser(ESUser& es, const std::string& index) {
    const std::string alice = "uid001", bob = "uid002", carol = "uid003";
    const std::string phone = "13900000002";
    auto first = std::make_unique<User>(alice, "北京-Alice", "test_hash");
    auto second = std::make_unique<User>(bob, phone);
    auto third = std::make_unique<User>(carol, "北京-Carol", "test_hash");

    auto invalid = std::make_unique<User>();
    check(!es.insert(nullptr) && !es.insert(invalid), "拒绝插入空指针和空 ID");
    check(!es.update(nullptr) && !es.update(invalid), "拒绝更新空指针和空 ID");

    check(es.insert(first), "插入昵称注册用户");
    check(es.insert(second), "插入手机号注册用户");
    check(es.insert(third, true), "覆盖同步模式下创建新文档");
    const json original = {{"user_id", alice}, {"nickname", "北京-Alice"}};
    check(readSource(index, alice) == original, "只写入已设置的资料，不写密码");
    check(readSource(index, bob) == json{{"user_id", bob}, {"nickname", bob}, {"phone", phone}},
          "手机号写入 phone 字段，默认昵称为用户 ID");

    std::cout << "[预期] 重复插入同一 ID 会收到 HTTP 409\n" << std::flush;
    auto duplicate = std::make_unique<User>(alice, "duplicate", "test_hash");
    check(!es.insert(duplicate) && readSource(index, alice) == original,
          "拒绝重复 ID，原文档不被覆盖");

    checkSearch(es, phone, {}, {bob}, "按手机号精确搜索");
    checkSearch(es, "1390000", {}, {}, "手机号前缀不应匹配");
    checkSearch(es, "missinguser", {}, {}, "无匹配时返回成功和空列表");
    Ids ids;
    check(!es.search("", {}, ids), "拒绝空关键词");

    // 只提供昵称，检查未出现在更新请求中的手机号仍然保留。
    auto patch = std::make_unique<User>(bob, "北京-Bob", "test_hash");
    check(es.update(patch), "局部更新昵称");
    // search 同时匹配昵称。先改掉默认昵称 uid002，避免分词干扰 ID 断言。
    checkSearch(es, alice, {}, {alice}, "按用户 ID 精确搜索");
    checkSearch(es, "uid00", {}, {}, "用户 ID 前缀不应匹配");
    checkSearch(es, phone, {}, {bob}, "局部更新后仍能按原手机号搜索");
    checkSearch(es, "北京", {}, {alice, bob, carol}, "中文分词命中三个昵称");
    checkSearch(es, "北京", {alice, bob}, {carol}, "排除自己和已有好友");
    checkSearch(es, "北京", {alice, bob, carol}, {}, "全部排除后返回空列表");

    first->nickname("newalice");
    first->phone_number("13900000001");
    first->description("测试签名");
    first->avatar_id("avatar001");
    check(es.update(first), "更新昵称、手机号、签名和头像 ID");
    const json updated = {{"user_id", alice}, {"nickname", "newalice"},
                          {"phone", "13900000001"}, {"description", "测试签名"},
                          {"avatar_id", "avatar001"}};
    check(readSource(index, alice) == updated, "更新后的五个资料字段正确，不含密码");
    checkSearch(es, "北京", {}, {bob, carol}, "旧昵称不再命中");
    checkSearch(es, "newalice", {}, {alice}, "新昵称指向原用户");
    checkSearch(es, "13900000001", {}, {alice}, "按新绑定的手机号搜索");

    // 同一个输出参数连续查询，第二次不应保留第一次的结果。
    check(es.search(alice, {}, ids) && ids == Ids{alice} &&
          es.search(phone, {}, ids) && ids == Ids{bob}, "复用结果容器时清除上次的 ID");

    const json replacement = {{"user_id", alice}, {"nickname", "duplicate"}};
    check(es.insert(duplicate, true) && readSource(index, alice) == replacement,
          "覆盖同步同一 ID 时替换整份文档，不保留旧字段");
}

} // namespace

int main() {
    std::random_device random;
    const std::string index = "nexusim_user_test_" + std::to_string(random()) +
                              "_" + std::to_string(random());
    std::cout << "本次临时索引: " << index << std::endl;
    ESUser es(url, username, NEXUS_ES_PASSWORD, ca_file, index);
    if (!es.create_index()) {
        std::cerr << "[失败] 创建索引失败，请检查 ES 连接、证书、账号和 IK 插件\n";
        return 1;
    }

    try {
        testESUser(es, index);
    } catch (const std::exception& e) {
        ++failures;
        std::cerr << "[失败] " << e.what() << '\n';
    }

    // 只有本次创建成功才会执行到这里，删除目标始终是上面生成的完整索引名。
    auto rsp = cpr::Delete(
        cpr::Url{url + "/" + index},
        cpr::Authentication{username, NEXUS_ES_PASSWORD, cpr::AuthMode::BASIC},
        cpr::Ssl(cpr::ssl::CaInfo{ca_file}), cpr::Timeout{5000}
    );
    if (rsp.error.code != cpr::ErrorCode::OK || rsp.status_code != 200) {
        std::cerr << "[失败] 清理临时索引 " << index << " 失败，HTTP "
                  << rsp.status_code << ' ' << rsp.error.message << '\n';
        return 1;
    }
    std::cout << "已清理临时索引 " << index << '\n';
    std::cout << "[预期] 查询已删除的索引会收到 HTTP 404\n" << std::flush;
    Ids ids;
    check(!es.search("uid001", {}, ids), "索引不存在时应返回失败，区别于搜索无匹配");

    if (failures != 0) {
        std::cerr << "ESUser 有 " << failures << " 项测试失败\n";
        return 1;
    }
    std::cout << "ESUser 全部测试通过\n";
    return 0;
}
