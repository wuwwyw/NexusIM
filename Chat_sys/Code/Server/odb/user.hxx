#pragma once
#include <string>
#include <cstddef>
#include <odb/core.hxx>
#include <odb/nullable.hxx>

#pragma db object table("user")
class User {
public:
    User() = default;

    User(
        const std::string &user_id, 
        const std::string &nickname, 
        const std::string &passwd
    ) : _user_id(user_id), _nickname(nickname), _passwd(passwd) {}

    User(
        const std::string &user_id,
        const std::string &phone_number
    ) : _user_id(user_id), _nickname(user_id), _phone_number(phone_number) {}

    const std::string& user_id() const { return _user_id; }
    unsigned long id() const { return _id; }

    const odb::nullable<std::string>& nickname() const { return _nickname; }
    void nickname(const std::string &nickname) { _nickname = nickname; }

    const odb::nullable<std::string>& description() const { return _description; }
    void description(const std::string &description) { _description = description; }

    const odb::nullable<std::string>& password() const { return _passwd; }
    void password(const std::string &password) { _passwd = password; }

    const odb::nullable<std::string>& phone_number() const { return _phone_number; }
    void phone_number(const std::string &phone_number) { _phone_number = phone_number; }

    const odb::nullable<std::string>& avatar_id() const { return _avatar_id; }
    void avatar_id(const std::string &avatar_id) { _avatar_id = avatar_id; }

    bool es_synced() const { return _es_synced; }
    void es_synced(bool synced) { _es_synced = synced; }

private:
    friend class odb::access;

    #pragma db id auto
    unsigned long _id;
    #pragma db unique type("VARCHAR(127)")
    std::string _user_id;
    #pragma db unique type("VARCHAR(63)")
    odb::nullable<std::string> _nickname;
    odb::nullable<std::string> _passwd;
    #pragma db unique type("VARCHAR(15)")
    odb::nullable<std::string> _phone_number;
    odb::nullable<std::string> _avatar_id;
    odb::nullable<std::string> _description;
    #pragma db default(false) index
    bool _es_synced = false;
};