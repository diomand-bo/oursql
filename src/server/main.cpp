#include "../common/protocol.h"
#include "../core/oursql_core.h"

#include <arpa/inet.h>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <netinet/in.h>
#include <stdexcept>
#include <sys/socket.h>
#include <unistd.h>

namespace {

bool is_debug_json_arg(const char* arg) {
    return std::strcmp(arg, "--debug-json") == 0;
}

int parse_port(int argc, char** argv) {
    int port = 9000;
    for (int i = 1; i < argc; ++i) {
        if (is_debug_json_arg(argv[i])) {
            continue;
        }
        port = std::atoi(argv[i]);
        if (port <= 0 || port > 65535) {
            throw std::runtime_error("invalid port");
        }
    }
    return port;
}

bool parse_debug_json(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (is_debug_json_arg(argv[i])) {
            return true;
        }
    }
    return false;
}

int create_server_socket(int port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        throw std::runtime_error("socket failed");
    }

    int yes = 1;
    if (::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) < 0) {
        oursql::protocol::close_fd(fd);
        throw std::runtime_error("setsockopt failed");
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(static_cast<uint16_t>(port));

    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        oursql::protocol::close_fd(fd);
        throw std::runtime_error("bind failed");
    }
    if (::listen(fd, 16) < 0) {
        oursql::protocol::close_fd(fd);
        throw std::runtime_error("listen failed");
    }
    return fd;
}

void handle_client(int client_fd, bool debug_json) {
    oursql::Database db("data");
    oursql::OurString request;
    while (oursql::protocol::recv_message(client_fd, request)) {
        if (debug_json) {
            std::cout << "[raw request]\n" << request << "\n";
        }
        oursql::OurString sql;
        if (!oursql::protocol::parse_request_json(request, sql)) {
            sql = request;
        }
        std::cout << "[sql]\n" << sql;
        if (sql == ".exit" || sql == "exit") {
            oursql::OurString response_json = oursql::protocol::make_response_json("bye\n");
            if (debug_json) {
                std::cout << "[raw response]\n" << response_json << "\n";
            }
            oursql::protocol::send_message(client_fd, response_json);
            break;
        }
        oursql::OurString response = db.execute_sql(sql);
        std::cout << "[result] " << response;
        oursql::OurString response_json = oursql::protocol::make_response_json(response);
        if (debug_json) {
            std::cout << "[raw response]\n" << response_json << "\n";
        }
        oursql::protocol::send_message(client_fd, response_json);
    }
}

} // namespace

int main(int argc, char** argv) {
    try {
        int port = parse_port(argc, argv);
        bool debug_json = parse_debug_json(argc, argv);
        int server_fd = create_server_socket(port);
        std::cout << "OurSQL server listening on 127.0.0.1:" << port << "\n";
        if (debug_json) {
            std::cout << "JSON debug output enabled\n";
        }

        while (true) {
            sockaddr_in client_addr{};
            socklen_t len = sizeof(client_addr);
            int client_fd = ::accept(server_fd, reinterpret_cast<sockaddr*>(&client_addr), &len);
            if (client_fd < 0) {
                std::cerr << "accept failed: " << std::strerror(errno) << "\n";
                continue;
            }
            std::cout << "client connected\n";
            try {
                handle_client(client_fd, debug_json);
            } catch (const std::exception& e) {
                std::cerr << "client error: " << e.what() << "\n";
            }
            oursql::protocol::close_fd(client_fd);
            std::cout << "client disconnected\n";
        }
    } catch (const std::exception& e) {
        std::cerr << "server error: " << e.what() << "\n";
        return 1;
    }
}
