# Sharing over Wi-Fi

[`backend/http_share.h`](../backend/http_share.h) serves an app's files to browsers on
the same Wi-Fi, from the backend: a small HTTP server on plain sockets (no
Qt), polled with AppLoad's socket, answering each request at once through a
handler of yours. It comes with the tablet's Wi-Fi address (for the URL to
show) and a zip writer, to download everything at once.

```cpp
#include "http_share.h"

share::Server server;
const std::string url = server.start([](const std::string &path, const std::string &query) {
    if (path == "/") {
        return share::Server::Response { "200 OK", "text/html; charset=utf-8", "<h1>Hello</h1>" };
    }
    return share::Server::Response { "404 Not Found", "text/plain", "Not found" };
});
// url: "http://192.168.1.42:8080/?key=k7mq2vxa" (8081 or 8082 if taken), "" if it couldn't listen

// In the backend's poll loop, beside AppLoad's socket (poll skips the -1 of a stopped server):
pollfd fds[2] = { { appload.fd(), POLLIN, 0 }, { server.fd(), POLLIN, 0 } };
poll(fds, 2, -1);
if (fds[1].revents & POLLIN) {
    server.accept();
}
```

Only the people given the address get in. Its key is new each time the
server starts: the first visit trades it for a cookie and drops it from the
address bar, so the page's own links, fetches and forms need nothing
special. A request with neither gets 403. Show the whole address, key
included. It's still plain HTTP, readable by anyone on the same Wi-Fi who
listens in: keep sharing on only while it's used.

A `Response` can set `filename` for the browser to save it rather than show
it. Keep the handler's paths inside the app's folder: Dice & Life's serves `/file/<path>` only for paths under
`~/.local/share/dice`, and a page drawn by the browser from a JSON
endpoint. Tell users to type the `http://`: without it, browsers try `https://`.

