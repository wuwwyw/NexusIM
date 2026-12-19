#include <iostream>
#include "../../Code/Server/common/Config.hpp"
#include "../../Code/Server/common/icsearch.hpp"

int main() {
    const std::string password = NEXUS_ES_PASSWORD;

    auto client = std::make_shared<ESClient>(
        NEXUS_ES_URL,
        NEXUS_ES_USER,
        password,
        NEXUS_ES_CA_FILE
    );

    ESindex index("nexusim_ik_demo", client);

    if (!index.append("nikename").append("phone", "keyword").create()) {
        return 1;
    }

    ESinsert insert("nexusim_ik_demo", client);

    if (!insert.append("nikename", "zhangsan").append("phone", "12341234123").insert("00001")) {
        return 1;
    }

    json user = ESsearch("nexusim_ik_demo", client).should_match("phone", "12341234123").search();
    if (user.is_array() == false) {
        return 1;
    }
    std::cout << std::endl;
    for (int i = 0; i < user.size(); ++i) {
        std::cout << user[i].at("_source").at("nikename") << std::endl;
    }
    std::cout << std::endl;

    ESremove remove("nexusim_ik_demo", client);
    remove.remove("00001");

    return 0;
}