// Sharing an app's files over Wi-Fi: a small HTTP server, for a page to
// browse them and download them, one by one or all in a zip (Zip below).
// From xochitl-helpers (backend/http_share.h).
//
// Plain sockets, no Qt. Either the backend polls fd() with AppLoad's socket
// and calls accept() when it's readable, each request answered at once by the
// handler given to start(); or startInBackground() does it all in a thread of
// its own, which takes uploads too.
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
//
//   const std::string url = server.startInBackground([](const share::Request &request) {
//       // request.method, path, query, contentType, body; in the server's thread
//       return share::Server::Response { ... };
//   }, 32 * 1024 * 1024); // the largest upload
#pragma once

#include <arpa/inet.h>
#include <fcntl.h>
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
#include <sys/time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 // macOS: SO_NOSIGPIPE instead, below
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <ctime>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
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
        if (text[i] == '%' && i + 2 < text.size() && isxdigit((unsigned char)text[i + 1])
            && isxdigit((unsigned char)text[i + 2])) {
            out += char(std::stoi(text.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += text[i] == '+' ? ' ' : text[i];
        }
    }
    return out;
}

// The other way round
inline std::string urlEncoded(const std::string &text)
{
    static const char digits[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : text) {
        if (c < 0x80 && (isalnum(c) || (c && strchr("-._~", c)))) {
            out += char(c);
        } else {
            out += { '%', digits[c >> 4], digits[c & 15] };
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

// What a browser asked for
struct Request {
    std::string method; // "GET", "POST"
    std::string path;   // decoded, query apart
    std::string query;  // "" if none
    std::string contentType;
    std::string body;
};

// Runs in one thread, apart from what startInBackground() does in its own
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

    Server() = default;
    Server(const Server &) = delete;
    Server &operator=(const Server &) = delete;
    ~Server() { stop(); }

    // Listens on a port (the first free of a few); returns the page's
    // address, with its key, or "" if it couldn't. Only GET requests.
    std::string start(Handler handler)
    {
        stop();
        m_handler = [handler = std::move(handler)](const Request &request) {
            return request.method == "GET" ? handler(request.path, request.query)
                                           : Response { "405 Method Not Allowed", "text/plain", "Only GET", "" };
        };
        m_maxBody = 0;
        return listenOnFreePort();
    }

    // The same, answering in a thread of its own until stop(): nothing to
    // poll. Every method, with bodies of up to maxBody bytes. The handler runs
    // in that thread, one request at a time; a browser slow to send its
    // request holds up nobody else's.
    std::string startInBackground(std::function<Response(const Request &)> handler, size_t maxBody = 0)
    {
        stop();
        m_handler = std::move(handler);
        m_maxBody = maxBody;
        const std::string url = listenOnFreePort();
        if (url.empty()) {
            return "";
        }
        if (pipe(m_wake) != 0) {
            stop();
            return "";
        }
        m_thread = std::thread([this] { serve(); });
        return url;
    }

    // Not from the handler
    void stop()
    {
        if (m_thread.joinable()) {
            close(m_wake[1]); // seen by its poll
            m_thread.join();
            close(m_wake[0]);
        }
        if (m_fd != -1) {
            close(m_fd);
            m_fd = -1;
        }
    }

    bool running() const { return m_fd != -1; }

    // To poll, after start(); -1 when stopped
    int fd() const { return m_fd; }

    // A browser's request, answered
    void accept()
    {
        Client client;
        if (!take(&client)) {
            return;
        }
        // Waiting a moment at most for it all
        while (!answerIfComplete(client)) {
            pollfd wait { client.fd, POLLIN, 0 };
            if (poll(&wait, 1, 3000) <= 0 || !receive(client)) {
                break;
            }
        }
        close(client.fd);
    }

private:
    using Clock = std::chrono::steady_clock;

    static constexpr size_t MAX_HEADERS = 65536;
    static constexpr size_t MAX_CLIENTS = 32;

    struct Client {
        int fd = -1;
        std::string received;
        Clock::time_point heard = Clock::now();
    };

    std::string listenOnFreePort()
    {
        m_key = randomKey();
        if (m_key.empty()) {
            return "";
        }
        for (int port : { 8080, 8081, 8082 }) {
            m_fd = socket(AF_INET, SOCK_STREAM, 0);
            fcntl(m_fd, F_SETFD, FD_CLOEXEC);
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

    // The background thread: every browser at once, until stop()
    void serve()
    {
        std::vector<Client> clients;
        for (;;) {
            std::vector<pollfd> fds { { m_wake[0], POLLIN, 0 },
                { clients.size() < MAX_CLIENTS ? m_fd : -1, POLLIN, 0 } };
            for (const Client &client : clients) {
                fds.push_back({ client.fd, POLLIN, 0 });
            }
            if (poll(fds.data(), nfds_t(fds.size()), clients.empty() ? -1 : 1000) < 0) {
                continue; // a signal
            }
            if (fds[0].revents) {
                break;
            }
            for (size_t i = 0; i < clients.size(); i++) {
                Client &client = clients[i];
                bool done = false;
                if (fds[i + 2].revents) {
                    done = !receive(client) || answerIfComplete(client);
                } else {
                    done = Clock::now() - client.heard > std::chrono::seconds(15);
                }
                if (done) {
                    close(client.fd);
                    client.fd = -1;
                }
            }
            clients.erase(std::remove_if(clients.begin(), clients.end(), [](const Client &c) { return c.fd == -1; }),
                clients.end());
            if (fds[1].revents) {
                Client client;
                if (take(&client)) {
                    clients.push_back(std::move(client));
                }
            }
        }
        for (const Client &client : clients) {
            close(client.fd);
        }
    }

    // A browser that connected
    bool take(Client *client)
    {
        client->fd = ::accept(m_fd, nullptr, nullptr);
        if (client->fd < 0) {
            return false;
        }
        fcntl(client->fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
        // A closed browser tab mustn't kill the backend (macOS has no
        // MSG_NOSIGNAL)
        const int yes = 1;
        setsockopt(client->fd, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
        // Nor one gone from the Wi-Fi hold it up
        const timeval patience { 10, 0 };
        setsockopt(client->fd, SOL_SOCKET, SO_SNDTIMEO, &patience, sizeof patience);
        return true;
    }

    // What there is to read; false once there's nothing more
    static bool receive(Client &client)
    {
        char buffer[65536];
        const ssize_t got = read(client.fd, buffer, sizeof buffer);
        if (got <= 0) {
            return false;
        }
        client.received.append(buffer, size_t(got));
        client.heard = Clock::now();
        return true;
    }

    // Answers a request once it's all there, or as soon as it's refused;
    // false if more of it is needed
    bool answerIfComplete(Client &client)
    {
        const std::string &received = client.received;
        const size_t end = received.find("\r\n\r\n");
        if (end == std::string::npos) {
            return received.size() >= MAX_HEADERS; // dropped
        }
        const std::string headers = received.substr(0, end + 2);
        Request request;
        const std::string line = headers.substr(0, headers.find("\r\n"));
        const size_t space = line.find(' ');
        if (space == std::string::npos) {
            return true;
        }
        request.method = line.substr(0, space);
        const std::string target = line.substr(space + 1, line.find(' ', space + 1) - space - 1);
        const size_t question = target.find('?');
        const std::string path = target.substr(0, question);
        request.query = question == std::string::npos ? "" : target.substr(question + 1);
        if (!hasCookie(headers)) {
            // Before its body is read
            if (request.method == "GET" && takeKey(&request.query)) {
                // The key traded for a cookie, and out of the address bar
                const std::string back = path.size() > 0 && path[0] == '/' && path.rfind("//", 0) != 0 ? path : "/";
                respond(client.fd, { "303 See Other", "text/plain", "", "" },
                    "Location: " + back + (request.query.empty() ? "" : "?" + request.query) + "\r\nSet-Cookie: "
                        + m_cookie + "=" + m_key + "; Path=/; HttpOnly; SameSite=Strict\r\n");
            } else {
                respond(client.fd, { "403 Forbidden", "text/html; charset=utf-8",
                    "<!DOCTYPE html><meta name=viewport content=\"width=device-width\"><p>Open the address "
                    "shown on the tablet, with its key.</p>", "" });
            }
            return true;
        }
        const unsigned long long length = strtoull(header(headers, "content-length").c_str(), nullptr, 10);
        if (m_maxBody > 0 && length > m_maxBody) {
            respond(client.fd, { "413 Payload Too Large", "text/plain", "Too large", "" });
            return true;
        }
        if (m_maxBody > 0) {
            if (received.size() - end - 4 < length) {
                return false;
            }
            request.body = received.substr(end + 4, size_t(length));
        }
        request.path = urlDecoded(path);
        request.contentType = header(headers, "content-type");
        respond(client.fd, m_handler(request));
        return true;
    }

    static void respond(int client, const Response &response, const std::string &extraHeaders = "")
    {
        std::string head = "HTTP/1.1 " + response.status + "\r\nContent-Type: " + response.type
            + "\r\nContent-Length: " + std::to_string(response.body.size()) + "\r\nConnection: close\r\n"
            + "Cache-Control: no-store\r\n" + extraHeaders;
        if (!response.filename.empty()) {
            head += "Content-Disposition: attachment; filename=\"" + safeFilename(response.filename)
                + "\"; filename*=UTF-8''" + urlEncoded(response.filename) + "\r\n";
        }
        head += "\r\n";
        if (sendAll(client, head)) {
            sendAll(client, response.body);
        }
    }

    static bool sendAll(int client, const std::string &data)
    {
        for (size_t sent = 0; sent < data.size();) {
            // (a browser gone mustn't stop the backend with SIGPIPE)
            const ssize_t wrote = send(client, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
            if (wrote <= 0) {
                return false;
            }
            sent += size_t(wrote);
        }
        return true;
    }

    // A header's value, by its name in lower case, or ""
    static std::string header(const std::string &headers, const char *name)
    {
        const size_t length = strlen(name);
        size_t at = 0;
        while ((at = headers.find("\r\n", at)) != std::string::npos) {
            at += 2;
            if (strncasecmp(headers.c_str() + at, name, length) == 0 && headers[at + length] == ':') {
                size_t from = at + length + 1;
                while (headers[from] == ' ') {
                    from++;
                }
                return headers.substr(from, headers.find("\r\n", from) - from);
            }
        }
        return "";
    }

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
    bool hasCookie(const std::string &headers) const
    {
        const std::string cookies = header(headers, "cookie"), wanted = m_cookie + "=";
        for (size_t i = 0; i < cookies.size();) {
            while (i < cookies.size() && (cookies[i] == ' ' || cookies[i] == ';')) {
                i++;
            }
            const size_t next = std::min(cookies.find(';', i), cookies.size());
            const std::string pair = cookies.substr(i, next - i);
            if (pair.rfind(wanted, 0) == 0 && isKey(pair.substr(wanted.size()))) {
                return true;
            }
            i = next;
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
    int m_wake[2] = { -1, -1 }; // closed to end the thread
    std::thread m_thread;
    std::function<Response(const Request &)> m_handler;
    size_t m_maxBody = 0;
    std::string m_key;
    std::string m_cookie;
};

} // namespace share
