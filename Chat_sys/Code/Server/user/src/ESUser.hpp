#pragma once
#include "icsearch.hpp"
#include "user.hxx"

class ESUser {
public:
    ESUser(
        std::string base_url,
        const std::string& username,
        const std::string& password,
        const std::string& ca_file,
        const std::string& name
    ) : _name(name) {
        _esClient = std::make_shared<ESClient>(base_url, username, password, ca_file);
    }

    bool create_index() {
        ESindex es_index(_name, _esClient);
        return es_index.append("user_id", "keyword")
                    .append("nickname")
                    .append("phone", "keyword")
                    .append("description", "text", "", false)
                    .append("avatar_id", "text", "", false)
                    .create();
    }

    bool insert(const std::unique_ptr<User> &user, bool overwrite = false) {
        if (!user || user->user_id().empty()) return false;

        ESinsert es_insert(_name, _esClient);
        es_insert.append("user_id", user->user_id());

        if (user->nickname()) {
            es_insert.append("nickname", *user->nickname());
        }
        if (user->phone_number()) {
            es_insert.append("phone", *user->phone_number());
        }
        if (user->description()) {
            es_insert.append("description", *user->description());
        }
        if (user->avatar_id()) {
            es_insert.append("avatar_id", *user->avatar_id());
        }

        return es_insert.insert(user->user_id(), overwrite);
    }

    bool update(const std::unique_ptr<User> &user) {
        if (!user || user->user_id().empty()) return false;

        ESupdate es_update(_name, _esClient);
        if (user->nickname()) {
            es_update.append("nickname", *user->nickname());
        }
        if (user->phone_number()) {
            es_update.append("phone", *user->phone_number());
        }
        if (user->description()) {
            es_update.append("description", *user->description());
        }
        if (user->avatar_id()) {
            es_update.append("avatar_id", *user->avatar_id());
        }

        return es_update.update(user->user_id());
    }

    bool search(
        const std::string& keyword,
        const std::vector<std::string>& exclude_ids,
        std::vector<std::string>& user_ids
    ) {
        user_ids.clear();
        if (keyword.empty()) return false;

        ESsearch es_search(_name, _esClient);
        if (!exclude_ids.empty()) {
            es_search.must_not_term("user_id", exclude_ids);
        }

        es_search.should_match("user_id", keyword)
                .should_match("nickname", keyword)
                .should_match("phone", keyword);
            
        json result = es_search.search();

        if (!result.is_array()) return false;

        try {
            for (const auto& item : result) {
                user_ids.push_back(
                    item.at("_source").at("user_id").get<std::string>()
                );
            }
        } catch (const json::exception& e) {
            LOG_ERROR("解析用户搜索结果失败: {}", e.what());
            user_ids.clear();
            return false;
        }

        return true;
    }

private:
    std::string _name;
    std::shared_ptr<ESClient> _esClient;
};