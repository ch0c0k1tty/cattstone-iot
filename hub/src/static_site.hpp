#pragma once
// Serves the built dashboard (the Vite "dist" folder) from the hub.
// Files are public. Only the API requires a token.
#include <filesystem>
#include <string>

#include "http.hpp"

namespace mitty {

class StaticSite {
public:
    // rootDir must contain index.html. Check ok() before use.
    explicit StaticSite(const std::string& rootDir);

    bool ok() const { return error_.empty(); }
    const std::string& error() const { return error_; }

    HttpResponse handle(const HttpRequest& request) const;

private:
    std::filesystem::path root_;
    std::string error_;

    static constexpr uintmax_t kMaxFileBytes = 8 * 1024 * 1024;
};

}  // namespace mitty
