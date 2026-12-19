#include <websocketpp/config/asio.hpp>
#include <websocketpp/server.hpp>
#include "../../Code/Server/common/Config.hpp"

typedef websocketpp::server<websocketpp::config::asio> Server; 

int main() {
    Server server;
    server.set_access_channels(websocketpp::log::alevel::none);
    server.init_asio();

    server.set_open_handler([] (websocketpp::connection_hdl hdl) {

    });
    server.set_close_handler([] (websocketpp::connection_hdl hdl) {

    });
    server.set_message_handler([&server] (websocketpp::connection_hdl hdl, Server::message_ptr meg) {
        std::string body = meg->get_payload();

        auto conn = server.get_con_from_hdl(hdl);
        conn->send(body, websocketpp::frame::opcode::value::text);
    });

    server.set_reuse_addr(true);
    server.listen(WebSocket_port);
    server.start_accept();
    server.run();
    return 0;
}