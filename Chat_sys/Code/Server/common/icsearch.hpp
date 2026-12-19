#pragma once
#include <nlohmann/json.hpp>
#include <cpr/cpr.h>
#include <cpr/util.h>
#include "Logger.hpp"

using json = nlohmann::json;

class ESClient {
public:
    ESClient(std::string base_url,
             const std::string& username,
             const std::string& password,
             const std::string& ca_file)
        : _base_url(std::move(base_url)),
          _auth(username, password, cpr::AuthMode::BASIC),
          _ssl(cpr::Ssl(cpr::ssl::CaInfo{ca_file})) {}

    cpr::Response create_index(const std::string& name, const std::string& body) {
        return cpr::Put(
            cpr::Url{_base_url + "/" + name},
            _auth,
            _ssl,
            cpr::Header{{"Content-Type", "application/json"}},
            cpr::Body{body},
            cpr::Timeout{5000}
        );
    }

    cpr::Response insert_doc(const std::string &index, const std::string &id, const std::string &body, bool overwrite) {
        std::string index_path{cpr::util::urlEncode(index)};
        std::string path = "/" + index_path + "/_doc";

        if (!id.empty()) {
            const std::string id_path{cpr::util::urlEncode(id)};
            path = "/" + index_path + (overwrite ? "/_doc/" : "/_create/") + id_path;
        }

        return cpr::Post(
            cpr::Url{_base_url + path},
            _auth,
            _ssl,
            cpr::Header{{"Content-Type", "application/json"}},
            cpr::Parameters{{"refresh", "wait_for"}},
            cpr::Body{body},
            cpr::Timeout{5000}
        );
        
    }

    cpr::Response update_doc(const std::string &index, const std::string &id, const std::string &body) {
        std::string index_path(cpr::util::urlEncode(index));
        std::string id_path(cpr::util::urlEncode(id));
        std::string path = "/" + index_path + "/_update/" + id_path;

        return cpr::Post(
            cpr::Url{_base_url + path},
            _auth,
            _ssl,
            cpr::Header{{"Content-Type", "application/json"}},
            cpr::Parameters{{"refresh", "wait_for"}},
            cpr::Body{body},
            cpr::Timeout{5000}
        );
    }

    cpr::Response remove_doc(const std::string &index, const std::string &id) {
        std::string index_path{cpr::util::urlEncode(index)};
        std::string id_path{cpr::util::urlEncode(id)};
        std::string path = "/" + index_path + "/_doc/" + id_path;

        return cpr::Delete(
            cpr::Url{_base_url + path},
            _auth,
            _ssl,
            cpr::Timeout{5000}
        );
    }

    cpr::Response search_doc(const std::string& index, const std::string& body) {
        const std::string index_path{cpr::util::urlEncode(index)};

        return cpr::Post(
            cpr::Url{_base_url + "/" + index_path + "/_search"},
            _auth,
            _ssl,
            cpr::Header{{"Content-Type", "application/json"}},
            cpr::Body{body},
            cpr::Timeout{5000}
        );
    }

private:
    std::string _base_url;
    cpr::Authentication _auth;
    cpr::SslOptions _ssl;
};


class ESindex {
public:
    ESindex(const std::string &name, std::shared_ptr<ESClient> &client) : _name(name), _client(client) {}

    ESindex& append(
        const std::string &key,
        const std::string &type = "text",
        const std::string &analyzer = "ik_max_word",
        bool enable = true
    ) {
        json field;
        field["type"] = type;
        if (type == "text" && !analyzer.empty() && enable) field["analyzer"] = analyzer;
        if (!enable) field["index"] = false;

        _properties[key] = std::move(field);
        return *this;
    }

    bool create() {
        if (!_client) {
            LOG_ERROR("create es index {} failed", _name);
            return false;
        }
        
        try {
            json request = {
                {"mappings", {
                    {"dynamic", true},
                    {"properties", _properties}
                }}
            };
            
            std::string body = request.dump();
            auto rsp = _client->create_index(_name, body);

            if (rsp.error.code != cpr::ErrorCode::OK) {
                LOG_ERROR("create es index {} failed: {}", _name, rsp.error.message);
                return false;
            }

            if (rsp.status_code < 200 || rsp.status_code >= 300) {
                LOG_ERROR("create es index {} failed, HTTP {}, {}", _name, rsp.status_code, rsp.text);
                return false;
            }

            LOG_INFO("create es index {} success, return HTTP {}, {}", _name, rsp.status_code, rsp.text);
            return true;
        } catch (const std::exception &e) {
            LOG_ERROR("create es index {} failed, {}", _name, e.what());
            return false;
        }
    }
private:
    std::string _name;
    std::shared_ptr<ESClient> _client;
    json _properties = json::object();
};

class ESinsert {
public:
    ESinsert(const std::string name, std::shared_ptr<ESClient> &client) : _name(name), _client(client) {}

    template<class T>
    ESinsert& append(const std::string &key, const T &val) {
        _item[key] = val;
        return *this;
    }

    bool insert(const std::string &id = "", bool overwrite = false) {
        std::string body;

        try {
            body = _item.dump();
            auto rsp = _client->insert_doc(_name, id, body, overwrite);

            if (rsp.error.code != cpr::ErrorCode::OK) {
                LOG_ERROR("insert doc {} failed: {}", body, rsp.error.message);
                return false;
            }

            if (rsp.status_code != 201 && !(overwrite && rsp.status_code == 200)) {
                LOG_ERROR("insert doc {} failed, HTTP {} error, {}", body, rsp.status_code, rsp.text);
                return false;
            }

            LOG_INFO("insert doc {} success, return HTTP {}, {}", body, rsp.status_code, rsp.text);
            return true;
        } catch (const std::exception &e) {
            LOG_ERROR("insert doc {} failed {}", body, e.what());
            return false;
        }
    }
private:
    std::string _name;
    std::shared_ptr<ESClient> _client;
    json _item;
};


class ESremove {
public:
    ESremove(const std::string name, std::shared_ptr<ESClient> &client) : _name(name), _client(client) {}

    bool remove(const std::string &id) {
        auto rsp = _client->remove_doc(_name, id);

        if (rsp.error.code != cpr::ErrorCode::OK) {
            LOG_ERROR("delete id {} failed: {}", id, rsp.error.message);
            return false;
        }

        if (rsp.status_code != 200) {
            LOG_ERROR("delete id {} failed, HTTP {} error, {}", id, rsp.status_code, rsp.text);
            return false;
        }

        LOG_INFO("delete id {} success, return HTTP {}, {}", id, rsp.status_code, rsp.text);
        return true;
    }

private:
    std::string _name;
    std::shared_ptr<ESClient> _client;
};


class ESsearch {
public:
    ESsearch(const std::string name, std::shared_ptr<ESClient> &client) : _name(name), _client(client) {}

    ESsearch& must_not_term(const std::string &key, const std::vector<std::string> &vals) {
        json fields = json::object();
        fields[key] = vals;

        _must_not.push_back({{"terms", fields}});
        return *this;
    }

    ESsearch& should_match(const std::string &key, const std::string &val) {
        json field = json::object();
        field[key] = val;

        _should.push_back({{"match", field}});
        return *this;
    }

    json search() {
        json cond = json::object({{"must_not", _must_not}, {"should", _should}});
        json query = json::object({{"query", {{"bool", cond}}}});
        std::string body;

        try {
            body = query.dump();
            auto rsp = _client->search_doc(_name, body);

            if (rsp.error.code != cpr::ErrorCode::OK || rsp.status_code != 200) {
                LOG_ERROR("search index {} failed: {}, HTTP {}, {}", _name, rsp.error.message, rsp.status_code, rsp.text);
                return nullptr;
            }

            const json response = json::parse(rsp.text);
            return response.at("hits").at("hits");
        } catch (const json::exception& e) {
            LOG_ERROR("search index {} handle JSON failed: {}", _name, e.what());
            return nullptr;
        }
    }

private:
    std::string _name;
    std::shared_ptr<ESClient> _client;
    json _must_not = json::array();
    json _should = json::array();
};

class ESupdate {
public:
    ESupdate(std::string &name, std::shared_ptr<ESClient> &client) : _name(name), _client(client) {}

    ESupdate& append(const std::string &key, const std::string &val) {
        _field[key] = val;
        return *this;
    }

    bool update(const std::string &id) {
        std::string body;

        try {
            json request = {{"doc", _field}};
            body = request.dump();

            auto rsp = _client->update_doc(_name, id, body);

            if (rsp.error.code != cpr::ErrorCode::OK) {
                LOG_ERROR("update doc {} failed: {}", body, rsp.error.message);
                return false;
            }

            if (rsp.status_code != 200) {
                LOG_ERROR("update doc {} failed, HTTP {} error, {}", body, rsp.status_code, rsp.text);
                return false;
            }

            LOG_INFO("update doc {} success, return HTTP {}, {}", body, rsp.status_code, rsp.text);
            return true;

        } catch (const std::exception &e) {
            LOG_ERROR("update doc {} failed {}", body, e.what());
            return false;
        }
    }
private:
    std::string _name;
    std::shared_ptr<ESClient> _client;
    json _field = json::object();
};