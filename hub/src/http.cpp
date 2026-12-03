#include "http.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstring>

namespace mitty {

std::string urlDecode(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size() &&
        std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
        std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
      out += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else if (s[i] == '+') {
      out += ' ';
    } else {
      out += s[i];
    }
  }
  return out;
}

std::map<std::string, std::string> parseQuery(const std::string& query) {
  std::map<std::string, std::string> out;
  size_t pos = 0;
  while (pos < query.size()) {
    size_t amp = query.find('&', pos);
    std::string pair = query.substr(
        pos, amp == std::string::npos ? std::string::npos : amp - pos);
    size_t eq = pair.find('=');
    if (eq == std::string::npos)
      out[urlDecode(pair)] = "";
    else
      out[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
    if (amp == std::string::npos) break;
    pos = amp + 1;
  }
  return out;
}

static const char* reasonPhrase(int status) {
  switch (status) {
    case 101:
      return "Switching Protocols";
    case 200:
      return "OK";
    case 201:
      return "Created";
    case 202:
      return "Accepted";
    case 204:
      return "No Content";
    case 400:
      return "Bad Request";
    case 401:
      return "Unauthorized";
    case 403:
      return "Forbidden";
    case 404:
      return "Not Found";
    case 405:
      return "Method Not Allowed";
    case 408:
      return "Request Timeout";
    case 409:
      return "Conflict";
    case 413:
      return "Payload Too Large";
    case 415:
      return "Unsupported Media Type";
    case 422:
      return "Unprocessable Entity";
    case 429:
      return "Too Many Requests";
    case 431:
      return "Request Header Fields Too Large";
    case 503:
      return "Service Unavailable";
    default:
      return "Internal Server Error";
  }
}

static bool sendAll(int fd, const std::string& data) {
  size_t sent = 0;
  while (sent < data.size()) {
    ssize_t n =
        ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
    if (n <= 0) return false;
    sent += static_cast<size_t>(n);
  }
  return true;
}

static void writeResponse(int fd, const HttpResponse& r,
                          bool headOnly = false) {
  std::string out = "HTTP/1.1 " + std::to_string(r.status) + " " +
                    reasonPhrase(r.status) + "\r\n";
  out += "Content-Type: " + r.contentType + "\r\n";
  out += "Content-Length: " + std::to_string(r.body.size()) + "\r\n";
  out += "Connection: close\r\n";
  if (!r.headers.count("Cache-Control")) out += "Cache-Control: no-store\r\n";
  out += "X-Content-Type-Options: nosniff\r\n";
  for (const auto& h : r.headers) out += h.first + ": " + h.second + "\r\n";
  out += "\r\n";
  if (!headOnly) out += r.body;
  sendAll(fd, out);
}

static HttpResponse errorResponse(int status, const char* code,
                                  const char* message) {
  HttpResponse r;
  r.status = status;
  r.body = std::string("{\"code\":\"") + code + "\",\"message\":\"" + message +
           "\"}";
  return r;
}

bool HttpServer::start(const std::string& bindAddress, int port,
                       HttpHandler handler, std::string& error) {
  handler_ = std::move(handler);
  listenFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
  if (listenFd_ < 0) {
    error = std::string("socket: ") + std::strerror(errno);
    return false;
  }
  int yes = 1;
  ::setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<uint16_t>(port));
  if (::inet_pton(AF_INET, bindAddress.c_str(), &addr.sin_addr) != 1) {
    error = "invalid bind address: " + bindAddress;
    ::close(listenFd_);
    listenFd_ = -1;
    return false;
  }
  if (::bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 ||
      ::listen(listenFd_, 16) != 0) {
    error = std::string("bind/listen: ") + std::strerror(errno);
    ::close(listenFd_);
    listenFd_ = -1;
    return false;
  }
  socklen_t len = sizeof addr;
  ::getsockname(listenFd_, reinterpret_cast<sockaddr*>(&addr), &len);
  port_ = ntohs(addr.sin_port);

  running_ = true;
  acceptThread_ = std::thread([this] { acceptLoop(); });
  return true;
}

void HttpServer::stop() {
  if (!running_.exchange(false)) return;
  if (listenFd_ >= 0) {
    ::shutdown(listenFd_, SHUT_RDWR);
    ::close(listenFd_);
    listenFd_ = -1;
  }
  if (acceptThread_.joinable()) acceptThread_.join();
  for (int i = 0; i < 100 && active_ > 0; ++i)
    ::usleep(50 * 1000);  // let in-flight requests finish
}

void HttpServer::acceptLoop() {
  while (running_) {
    int fd = ::accept(listenFd_, nullptr, nullptr);
    if (fd < 0) {
      if (!running_) break;
      if (errno == EINTR) continue;
      ::usleep(10 * 1000);
      continue;
    }
    if (active_ >= kMaxConnections) {
      writeResponse(fd, errorResponse(503, "busy",
                                      "The hub is busy. Try again shortly."));
      ::close(fd);
      continue;
    }
    ++active_;
    std::thread([this, fd] {
      serve(fd);
      ::close(fd);
      --active_;
    }).detach();
  }
}

void HttpServer::serve(int fd) {
  timeval tv{5, 0};
  ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

  std::string buf;
  char chunk[2048];
  size_t headerEnd = std::string::npos;
  while (headerEnd == std::string::npos) {
    ssize_t n = ::recv(fd, chunk, sizeof chunk, 0);
    if (n <= 0) {
      if (!buf.empty())
        writeResponse(fd,
                      errorResponse(408, "timeout",
                                    "The request was not completed in time."));
      return;
    }
    buf.append(chunk, static_cast<size_t>(n));
    if (buf.size() > kMaxHeaderBytes) {
      writeResponse(fd, errorResponse(431, "headers_too_large",
                                      "Request headers are too large."));
      return;
    }
    headerEnd = buf.find("\r\n\r\n");
  }

  HttpRequest req;
  std::string head = buf.substr(0, headerEnd);
  size_t lineEnd = head.find("\r\n");
  std::string requestLine = head.substr(0, lineEnd);
  size_t sp1 = requestLine.find(' ');
  size_t sp2 = requestLine.rfind(' ');
  if (sp1 == std::string::npos || sp2 == sp1) {
    writeResponse(fd,
                  errorResponse(400, "bad_request", "Malformed request line."));
    return;
  }
  req.method = requestLine.substr(0, sp1);
  std::string target = requestLine.substr(sp1 + 1, sp2 - sp1 - 1);
  size_t q = target.find('?');
  req.path = urlDecode(target.substr(0, q));
  if (q != std::string::npos) req.query = target.substr(q + 1);

  size_t pos = lineEnd == std::string::npos ? head.size() : lineEnd + 2;
  while (pos < head.size()) {
    size_t e = head.find("\r\n", pos);
    std::string line =
        head.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
    size_t colon = line.find(':');
    if (colon != std::string::npos) {
      std::string name = line.substr(0, colon);
      std::transform(name.begin(), name.end(), name.begin(),
                     [](unsigned char c) { return std::tolower(c); });
      size_t vs = line.find_first_not_of(" \t", colon + 1);
      req.headers[name] = vs == std::string::npos ? "" : line.substr(vs);
    }
    if (e == std::string::npos) break;
    pos = e + 2;
  }

  if (!req.header("transfer-encoding").empty()) {
    writeResponse(fd, errorResponse(400, "bad_request",
                                    "Chunked requests are not supported."));
    return;
  }
  size_t contentLength = 0;
  std::string cl = req.header("content-length");
  if (!cl.empty()) {
    char* end = nullptr;
    unsigned long long v = std::strtoull(cl.c_str(), &end, 10);
    if (end == cl.c_str() || *end != '\0') {
      writeResponse(
          fd, errorResponse(400, "bad_request", "Invalid Content-Length."));
      return;
    }
    if (v > kMaxBodyBytes) {
      writeResponse(fd, errorResponse(413, "body_too_large",
                                      "Request body is too large."));
      return;
    }
    contentLength = static_cast<size_t>(v);
  }
  req.body = buf.substr(headerEnd + 4);
  while (req.body.size() < contentLength) {
    ssize_t n = ::recv(fd, chunk, sizeof chunk, 0);
    if (n <= 0) {
      writeResponse(
          fd, errorResponse(408, "timeout",
                            "The request body was not completed in time."));
      return;
    }
    req.body.append(chunk, static_cast<size_t>(n));
    if (req.body.size() > kMaxBodyBytes) {
      writeResponse(fd, errorResponse(413, "body_too_large",
                                      "Request body is too large."));
      return;
    }
  }
  req.body.resize(contentLength);

  HttpResponse res;
  try {
    res = handler_(req);
  } catch (...) {
    res = errorResponse(500, "internal_error",
                        "Something went wrong on the hub.");
  }
  writeResponse(fd, res, req.method == "HEAD");
}

}  // namespace mitty
