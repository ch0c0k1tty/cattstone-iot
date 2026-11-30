#pragma once
// Minimal blocking HTTP/1.1 server (one thread per connection, "Connection: close").
// Enough for a local dashboard API. It does not do TLS: put the hub behind TLS before LAN use.
#include <atomic>
#include <functional>
#include <map>
#include <string>
#include <thread>

namespace mitty {

struct HttpRequest {
    std::string method, path, query, body;
    std::map<std::string, std::string> headers;  // lower-case names
    std::string header(const std::string& lowerName) const {
        auto it = headers.find(lowerName);
        return it == headers.end() ? std::string() : it->second;
    }
};

struct HttpResponse {
    int status = 200;
    std::string body;
    std::string contentType = "application/json";
    std::map<std::string, std::string> headers;  // a Cache-Control entry here replaces the default "no-store"
};

using HttpHandler = std::function<HttpResponse(const HttpRequest&)>;

class HttpServer {
public:
    ~HttpServer() { stop(); }

    // Returns false (with a message in error) if the socket cannot be opened.
    bool start(const std::string& bindAddress, int port, HttpHandler handler, std::string& error);
    void stop();
    int port() const { return port_; }

private:
    void acceptLoop();
    void serve(int fd);

    HttpHandler handler_;
    int listenFd_ = -1;
    int port_ = 0;
    std::atomic<bool> running_{false};
    std::atomic<int> active_{0};
    std::thread acceptThread_;

    static constexpr size_t kMaxHeaderBytes = 16 * 1024;
    static constexpr size_t kMaxBodyBytes = 8 * 1024;
    static constexpr int kMaxConnections = 32;
};

std::string urlDecode(const std::string& s);
std::map<std::string, std::string> parseQuery(const std::string& query);

}  // namespace mitty
