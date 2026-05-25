#include "../common/protocol.h"

#include <arpa/inet.h>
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

bool statement_complete(const oursql::OurString& sql) {
    bool in_string = false;
    char quote = 0;
    for (size_t i = 0; i < sql.size(); ++i) {
        char c = sql[i];
        if (in_string) {
            if (c == '\\') {
                ++i;
            } else if (c == quote) {
                in_string = false;
            }
        } else if (c == '\'' || c == '"') {
            in_string = true;
            quote = c;
        } else if (c == ';') {
            return true;
        }
    }
    return false;
}

oursql::OurString trim(const oursql::OurString& s) {
    std::size_t begin = 0;
    while (begin < s.size() && (s[begin] == ' ' || s[begin] == '\t' || s[begin] == '\r' || s[begin] == '\n')) {
        ++begin;
    }
    if (begin == s.size()) {
        return "";
    }
    std::size_t end = s.size();
    while (end > begin && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return s.substr(begin, end - begin);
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

int connect_to_server(int port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        throw std::runtime_error("socket failed");
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr) != 1) {
        oursql::protocol::close_fd(fd);
        throw std::runtime_error("invalid server address");
    }
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        oursql::protocol::close_fd(fd);
        throw std::runtime_error("connect failed");
    }
    return fd;
}

} // namespace

int main(int argc, char** argv) {
    try {
        int port = parse_port(argc, argv);
        bool debug_json = parse_debug_json(argc, argv);
        int fd = connect_to_server(port);
        std::cout << "OurSQL client connected to 127.0.0.1:" << port << "\n";
        std::cout << "Type exit or .exit to quit.\n";
        if (debug_json) {
            std::cout << "JSON debug output enabled\n";
        }

        oursql::OurString buffer;
        while (true) {
            std::cout << (buffer.empty() ? "> " : "  ");
            char raw_line[4096]{};
            if (!std::cin.getline(raw_line, sizeof(raw_line))) {
                break;
            }
            oursql::OurString line(raw_line);

            oursql::OurString stripped = trim(line);
            if (buffer.empty() && (stripped == "exit" || stripped == ".exit")) {
                oursql::OurString request_json = oursql::protocol::make_request_json("exit");
                if (debug_json) {
                    std::cout << "[raw request]\n" << request_json << "\n";
                }
                oursql::protocol::send_message(fd, request_json);
                oursql::OurString response;
                oursql::protocol::recv_message(fd, response);
                if (debug_json) {
                    std::cout << "[raw response]\n" << response << "\n";
                }
                std::cout << oursql::protocol::response_text_from_json(response);
                break;
            }
            if (stripped.empty()) {
                continue;
            }

            buffer += line;
            buffer += '\n';
            if (!statement_complete(buffer)) {
                continue;
            }

            oursql::OurString request_json = oursql::protocol::make_request_json(buffer);
            if (debug_json) {
                std::cout << "[raw request]\n" << request_json << "\n";
            }
            oursql::protocol::send_message(fd, request_json);
            oursql::OurString response;
            if (!oursql::protocol::recv_message(fd, response)) {
                std::cout << "server closed connection\n";
                break;
            }
            if (debug_json) {
                std::cout << "[raw response]\n" << response << "\n";
            }
            std::cout << oursql::protocol::response_text_from_json(response);
            buffer.clear();
        }

        oursql::protocol::close_fd(fd);
    } catch (const std::exception& e) {
        std::cerr << "client error: " << e.what() << "\n";
        return 1;
    }
}
