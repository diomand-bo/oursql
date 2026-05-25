#pragma once

#include "containers/our_string.h"
#include "containers/our_vector.h"

#include <arpa/inet.h>
#include <cstdint>
#include <stdexcept>
#include <sys/socket.h>
#include <unistd.h>

namespace oursql::protocol {

inline OurString json_escape(const OurString& text) {
    OurString out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (c == '"') {
            out += "\\\"";
        } else if (c == '\\') {
            out += "\\\\";
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else if (c == '\t') {
            out += "\\t";
        } else {
            out += c;
        }
    }
    return out;
}

inline OurString json_unescape(const OurString& text) {
    OurString out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            char n = text[++i];
            if (n == 'n') {
                out += '\n';
            } else if (n == 'r') {
                out += '\r';
            } else if (n == 't') {
                out += '\t';
            } else {
                out += n;
            }
        } else {
            out += text[i];
        }
    }
    return out;
}

inline bool json_get_string(const OurString& json, const char* field, OurString& out) {
    OurString key("\"");
    key += field;
    key += "\":";
    std::size_t pos = json.find(key);
    if (pos == OurString::npos) {
        return false;
    }
    pos += key.size();
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\n' || json[pos] == '\r' || json[pos] == '\t')) {
        ++pos;
    }
    if (pos >= json.size() || json[pos] != '"') {
        return false;
    }
    ++pos;
    OurString raw;
    bool escaped = false;
    while (pos < json.size()) {
        char c = json[pos++];
        if (escaped) {
            raw += '\\';
            raw += c;
            escaped = false;
        } else if (c == '\\') {
            escaped = true;
        } else if (c == '"') {
            out = json_unescape(raw);
            return true;
        } else {
            raw += c;
        }
    }
    return false;
}

inline OurVector<OurString> split_lines(const OurString& text) {
    OurVector<OurString> lines;
    OurString current;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\r') {
            continue;
        }
        if (text[i] == '\n') {
            lines.push_back(current);
            current.clear();
        } else {
            current += text[i];
        }
    }
    if (!current.empty()) {
        lines.push_back(current);
    }
    return lines;
}

inline OurVector<OurString> split_columns(const OurString& line) {
    OurVector<OurString> columns;
    OurString current;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (i + 2 < line.size() && line[i] == ' ' && line[i + 1] == '|' && line[i + 2] == ' ') {
            columns.push_back(current);
            current.clear();
            i += 2;
        } else {
            current += line[i];
        }
    }
    columns.push_back(current);
    return columns;
}

inline bool starts_with(const OurString& text, const char* prefix) {
    OurString p(prefix);
    if (text.size() < p.size()) {
        return false;
    }
    for (std::size_t i = 0; i < p.size(); ++i) {
        if (text[i] != p[i]) {
            return false;
        }
    }
    return true;
}

inline bool is_row_count_line(const OurString& line) {
    return line.find(" row(s)") != OurString::npos;
}

inline OurString make_request_json(const OurString& sql) {
    OurString json("{\"sql\":\"");
    json += json_escape(sql);
    json += "\"}";
    return json;
}

inline bool parse_request_json(const OurString& json, OurString& sql) {
    return json_get_string(json, "sql", sql);
}

inline OurString make_response_json(const OurString& text) {
    if (starts_with(text, "ERROR: ")) {
        OurString error = text.substr(7, text.size() - 7);
        if (!error.empty() && error[error.size() - 1] == '\n') {
            error = error.substr(0, error.size() - 1);
        }
        OurString json("{\"ok\":false,\"error\":\"");
        json += json_escape(error);
        json += "\",\"text\":\"";
        json += json_escape(text);
        json += "\"}";
        return json;
    }

    OurString json("{\"ok\":true,\"columns\":[");
    OurVector<OurString> lines = split_lines(text);
    OurVector<OurString> columns;
    OurString message;
    std::size_t row_begin = 0;
    std::size_t row_end = lines.size();

    if (!lines.empty()) {
        if (is_row_count_line(lines.back()) || lines[0] == "plan") {
            columns = split_columns(lines[0]);
            row_begin = 1;
            if (is_row_count_line(lines.back())) {
                message = lines.back();
                row_end = lines.size() - 1;
            }
        } else {
            message = lines[0];
        }
    }

    for (std::size_t i = 0; i < columns.size(); ++i) {
        if (i) {
            json += ',';
        }
        json += '"';
        json += json_escape(columns[i]);
        json += '"';
    }
    json += "],\"rows\":[";
    for (std::size_t i = row_begin; i < row_end; ++i) {
        if (i > row_begin) {
            json += ',';
        }
        OurVector<OurString> values = split_columns(lines[i]);
        json += '[';
        for (std::size_t j = 0; j < values.size(); ++j) {
            if (j) {
                json += ',';
            }
            json += '"';
            json += json_escape(values[j]);
            json += '"';
        }
        json += ']';
    }
    json += "],\"message\":\"";
    json += json_escape(message);
    json += "\",\"text\":\"";
    json += json_escape(text);
    json += "\"}";
    return json;
}

inline OurString response_text_from_json(const OurString& json) {
    OurString text;
    if (json_get_string(json, "text", text)) {
        return text;
    }
    OurString error;
    if (json_get_string(json, "error", error)) {
        return OurString("ERROR: ") + error + "\n";
    }
    return "ERROR: bad JSON response\n";
}

inline void send_all(int fd, const void* data, size_t size) {
    const char* p = static_cast<const char*>(data);
    while (size > 0) {
        ssize_t n = ::send(fd, p, size, 0);
        if (n <= 0) {
            throw std::runtime_error("socket send failed");
        }
        p += n;
        size -= static_cast<size_t>(n);
    }
}

inline bool recv_all(int fd, void* data, size_t size) {
    char* p = static_cast<char*>(data);
    while (size > 0) {
        ssize_t n = ::recv(fd, p, size, 0);
        if (n == 0) {
            return false;
        }
        if (n < 0) {
            throw std::runtime_error("socket recv failed");
        }
        p += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}

inline bool recv_message(int fd, OurString& out) {
    uint32_t network_size = 0;
    if (!recv_all(fd, &network_size, sizeof(network_size))) {
        return false;
    }
    uint32_t size = ntohl(network_size);
    out.clear();
    out.reserve(size);
    if (size == 0) {
        return true;
    }
    for (uint32_t i = 0; i < size; ++i) {
        char ch = 0;
        if (!recv_all(fd, &ch, 1)) {
            return false;
        }
        out.push_back(ch);
    }
    return true;
}

inline void send_message(int fd, const OurString& message) {
    uint32_t size = static_cast<uint32_t>(message.size());
    uint32_t network_size = htonl(size);
    send_all(fd, &network_size, sizeof(network_size));
    if (size > 0) {
        send_all(fd, message.c_str(), message.size());
    }
}

inline void close_fd(int fd) {
    if (fd >= 0) {
        ::close(fd);
    }
}

} // namespace oursql::protocol
