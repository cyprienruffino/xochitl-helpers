// Sharing an app's files over Wi-Fi: a small HTTP server, for a page to
// browse them and download them, one by one or all in a zip (Zip below).
// From xochitl-helpers (backend/http_share.h).
//
// Plain sockets, no Qt: the backend polls fd() with AppLoad's socket, and
// calls accept() when it's readable; each request is answered at once, by
// the handler given to start():
//
// Only the people given the address get in: it carries a key, new each
// time the server starts, which the first visit trades for a cookie (so the
// page's own links, fetches and forms need nothing). Without either, a
// request gets 403.
//
//   share::Server server;
//   const std::string url = server.start([](const std::string &path, const std::string &query) {
//       return share::Server::Response { "200 OK", "text/html; charset=utf-8", "<h1>Hello</h1>" };
//   });
//   // in the poll loop: if (fds[n].revents & POLLIN) server.accept();
#pragma once

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#ifdef __APPLE__
#include <stdlib.h> // arc4random_buf
#else
#include <sys/random.h>
#endif
#include <sys/socket.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 // macOS: SO_NOSIGPIPE instead, below
#endif

#include <cstdint>
#include <cstring>
#include <strings.h>
#include <ctime>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace share {

// The tablet's address on the Wi-Fi (or any network but loopback and USB), or ""
inline std::string address()
{
    std::string found, fallback;
    ifaddrs *list = nullptr;
    if (getifaddrs(&list) != 0) {
        return "";
    }
    for (ifaddrs *entry = list; entry; entry = entry->ifa_next) {
        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET || (entry->ifa_flags & IFF_LOOPBACK)) {
            continue;
        }
        char text[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(entry->ifa_addr)->sin_addr, text, sizeof text);
        const std::string name = entry->ifa_name;
        if (name.rfind("wlan", 0) == 0) {
            found = text;
        } else if (name != "usb0" && fallback.empty()) {
            fallback = text;
        }
    }
    freeifaddrs(list);
    return found.empty() ? fallback : found;
}

// Zip archives, stored (the files are small)
class Zip {
public:
    void add(const std::string &name, const std::string &data)
    {
        const uint32_t crc = crc32(data);
        const uint32_t offset = uint32_t(m_out.size());
        // Local header
        put32(0x04034b50); put16(20); put16(0x0800); put16(0); put16(0); put16(0x21);
        put32(crc); put32(uint32_t(data.size())); put32(uint32_t(data.size())); put16(uint16_t(name.size())); put16(0);
        m_out += name;
        m_out += data;
        m_entries.push_back({ name, crc, uint32_t(data.size()), offset });
    }

    std::string finish()
    {
        const uint32_t start = uint32_t(m_out.size());
        for (const Entry &e : m_entries) {
            put32(0x02014b50); put16(20); put16(20); put16(0x0800); put16(0); put16(0); put16(0x21);
            put32(e.crc); put32(e.size); put32(e.size); put16(uint16_t(e.name.size())); put16(0); put16(0); put16(0); put16(0);
            put32(0); put32(e.offset);
            m_out += e.name;
        }
        const uint32_t size = uint32_t(m_out.size()) - start;
        put32(0x06054b50); put16(0); put16(0); put16(uint16_t(m_entries.size())); put16(uint16_t(m_entries.size()));
        put32(size); put32(start); put16(0);
        return m_out;
    }

private:
    struct Entry {
        std::string name;
        uint32_t crc, size, offset;
    };

    static uint32_t crc32(const std::string &data)
    {
        static uint32_t table[256];
        static bool ready = false;
        if (!ready) {
            for (uint32_t i = 0; i < 256; i++) {
                uint32_t c = i;
                for (int k = 0; k < 8; k++) {
                    c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                }
                table[i] = c;
            }
            ready = true;
        }
        uint32_t crc = 0xFFFFFFFFu;
        for (unsigned char c : data) {
            crc = table[(crc ^ c) & 0xFF] ^ (crc >> 8);
        }
        return crc ^ 0xFFFFFFFFu;
    }

    void put16(uint16_t v) { m_out += char(v & 0xFF); m_out += char(v >> 8); }
    void put32(uint32_t v) { put16(uint16_t(v & 0xFFFF)); put16(uint16_t(v >> 16)); }

    std::string m_out;
    std::vector<Entry> m_entries;
};

// "%20" and such, decoded
inline std::string urlDecoded(const std::string &text)
{
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '%' && i + 2 < text.size()) {
            out += char(std::stoi(text.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += text[i] == '+' ? ' ' : text[i];
        }
    }
    return out;
}

// A random key, in characters that read and type unambiguously
inline std::string randomKey(size_t length = 8)
{
    static const char alphabet[] = "abcdefghijkmnpqrstuvwxyz23456789"; // 32
    std::string key;
    unsigned char bytes[64];
    if (length > sizeof bytes) {
        return "";
    }
#ifdef __APPLE__
    arc4random_buf(bytes, length);
#else
    if (getrandom(bytes, length, 0) != ssize_t(length)) {
        return "";
    }
#endif
    for (size_t i = 0; i < length; i++) {
        key += alphabet[bytes[i] % 32];
    }
    return key;
}

class Server {
public:
    struct Response {
        std::string status = "200 OK";
        std::string type = "text/plain; charset=utf-8";
        std::string body;
        std::string filename; // to download it under this name
    };
    // The path asked for (decoded, query apart), and its query ("" if none)
    using Handler = std::function<Response(const std::string &path, const std::string &query)>;

    ~Server() { stop(); }

    // Listens on a port (the first free of a few); returns the page's
    // address, with its key, or "" if it couldn't
    std::string start(Handler handler)
    {
        stop();
        m_handler = std::move(handler);
        m_key = randomKey();
        if (m_key.empty()) {
            return "";
        }
        for (int port : { 8080, 8081, 8082 }) {
            m_fd = socket(AF_INET, SOCK_STREAM, 0);
            const int yes = 1;
            setsockopt(m_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
            sockaddr_in where {};
            where.sin_family = AF_INET;
            where.sin_port = htons(uint16_t(port));
            where.sin_addr.s_addr = htonl(INADDR_ANY);
            if (bind(m_fd, reinterpret_cast<sockaddr *>(&where), sizeof where) == 0 && listen(m_fd, 8) == 0) {
                const std::string host = address();
                m_cookie = "share" + std::to_string(port);
                return "http://" + (host.empty() ? std::string("<the tablet's address>") : host) + ":" + std::to_string(port)
                    + "/?key=" + m_key;
            }
            close(m_fd);
            m_fd = -1;
        }
        return "";
    }

    void stop()
    {
        if (m_fd != -1) {
            close(m_fd);
            m_fd = -1;
        }
    }

    int fd() const { return m_fd; }

    // A browser's request, answered
    void accept()
    {
        const int client = ::accept(m_fd, nullptr, nullptr);
        if (client < 0) {
            return;
        }
#ifdef SO_NOSIGPIPE
        // A closed browser tab mustn't kill the backend (macOS has no
        // MSG_NOSIGNAL)
        const int yes = 1;
        setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
        std::string request;
        char buffer[4096];
        // The request line and headers, waiting a moment at most
        while (request.find("\r\n\r\n") == std::string::npos && request.size() < 65536) {
            pollfd wait { client, POLLIN, 0 };
            if (poll(&wait, 1, 3000) <= 0) {
                break;
            }
            const ssize_t got = read(client, buffer, sizeof buffer);
            if (got <= 0) {
                break;
            }
            request.append(buffer, size_t(got));
        }
        Response response;
        std::string extraHeaders;
        const size_t end = request.find("\r\n");
        const std::string line = request.substr(0, end);
        if (line.rfind("GET ", 0) != 0) {
            response = { "405 Method Not Allowed", "text/plain", "Only GET", "" };
        } else {
            std::string target = line.substr(4, line.find(' ', 4) - 4);
            const size_t question = target.find('?');
            const std::string path = target.substr(0, question);
            std::string query = question == std::string::npos ? "" : target.substr(question + 1);
            if (hasCookie(request)) {
                response = m_handler(urlDecoded(path), query);
            } else if (takeKey(&query)) {
                // The key traded for a cookie, and out of the address bar
                response = { "303 See Other", "text/plain", "", "" };
                const std::string back = path.size() > 0 && path[0] == '/' && path.rfind("//", 0) != 0 ? path : "/";
                extraHeaders = "Location: " + back + (query.empty() ? "" : "?" + query) + "\r\nSet-Cookie: "
                    + m_cookie + "=" + m_key + "; Path=/; HttpOnly; SameSite=Strict\r\n";
            } else {
                response = { "403 Forbidden", "text/html; charset=utf-8",
                    "<!DOCTYPE html><meta name=viewport content=\"width=device-width\"><p>Open the address "
                    "shown on the tablet, with its key.</p>", "" };
            }
        }
        std::string head = "HTTP/1.1 " + response.status + "\r\nContent-Type: " + response.type
            + "\r\nContent-Length: " + std::to_string(response.body.size()) + "\r\nConnection: close\r\n"
            + "Cache-Control: no-store\r\n" + extraHeaders;
        if (!response.filename.empty()) {
            head += "Content-Disposition: attachment; filename=\"" + safeFilename(response.filename) + "\"\r\n";
        }
        head += "\r\n";
        const std::string all = head + response.body;
        for (size_t sent = 0; sent < all.size();) {
            // (a browser gone mustn't stop the backend with SIGPIPE)
            const ssize_t wrote = send(client, all.data() + sent, all.size() - sent, MSG_NOSIGNAL);
            if (wrote <= 0) {
                break;
            }
            sent += size_t(wrote);
        }
        close(client);
    }

private:
    // The key, compared in constant time
    bool isKey(const std::string &value) const
    {
        if (value.size() != m_key.size()) {
            return false;
        }
        unsigned char diff = 0;
        for (size_t i = 0; i < value.size(); i++) {
            diff |= (unsigned char)(value[i] ^ m_key[i]);
        }
        return diff == 0;
    }

    // Whether the request's Cookie header has this server's cookie
    bool hasCookie(const std::string &request) const
    {
        size_t at = 0;
        while ((at = request.find("\r\n", at)) != std::string::npos) {
            at += 2;
            const size_t eol = request.find("\r\n", at);
            const std::string header = request.substr(at, eol - at);
            if (header.size() > 7 && strncasecmp(header.c_str(), "cookie:", 7) == 0) {
                const std::string wanted = m_cookie + "=";
                for (size_t i = 7; i < header.size();) {
                    while (i < header.size() && (header[i] == ' ' || header[i] == ';')) {
                        i++;
                    }
                    const size_t next = header.find(';', i);
                    const std::string pair = header.substr(i, next - i);
                    if (pair.rfind(wanted, 0) == 0 && isKey(pair.substr(wanted.size()))) {
                        return true;
                    }
                    i = next == std::string::npos ? header.size() : next;
                }
            }
            if (eol == std::string::npos) {
                break;
            }
        }
        return false;
    }

    // Whether the query has key=<the key>; takes it out if so
    bool takeKey(std::string *query) const
    {
        std::string rest;
        bool found = false;
        size_t i = 0;
        while (i <= query->size()) {
            const size_t amp = query->find('&', i);
            const std::string part = query->substr(i, amp - i);
            if (part.rfind("key=", 0) == 0 && isKey(part.substr(4))) {
                found = true;
            } else if (!part.empty()) {
                rest += (rest.empty() ? "" : "&") + part;
            }
            if (amp == std::string::npos) {
                break;
            }
            i = amp + 1;
        }
        if (found) {
            *query = rest;
        }
        return found;
    }

    // A download's name, without what would break its header
    static std::string safeFilename(const std::string &name)
    {
        std::string out;
        for (const char c : name) {
            out += (c == '"' || c == '\\' || (unsigned char)c < 0x20) ? '_' : c;
        }
        return out;
    }

    int m_fd = -1;
    Handler m_handler;
    std::string m_key;
    std::string m_cookie;
};

} // namespace share
