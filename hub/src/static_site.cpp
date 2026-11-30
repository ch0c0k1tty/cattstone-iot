#include "static_site.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace mitty {

namespace {

const char* mimeFor(const std::string& ext) {
    static const std::map<std::string, const char*> types = {
        {".html", "text/html; charset=utf-8"},
        {".js", "text/javascript; charset=utf-8"},
        {".mjs", "text/javascript; charset=utf-8"},
        {".css", "text/css; charset=utf-8"},
        {".json", "application/json"},
        {".map", "application/json"},
        {".webmanifest", "application/manifest+json"},
        {".svg", "image/svg+xml"},
        {".png", "image/png"},
        {".jpg", "image/jpeg"},
        {".jpeg", "image/jpeg"},
        {".gif", "image/gif"},
        {".webp", "image/webp"},
        {".ico", "image/x-icon"},
        {".woff2", "font/woff2"},
        {".woff", "font/woff"},
        {".ttf", "font/ttf"},
        {".txt", "text/plain; charset=utf-8"},
    };
    auto it = types.find(ext);
    return it == types.end() ? "application/octet-stream" : it->second;
}

HttpResponse textError(int status, const std::string& message) {
    HttpResponse r;
    r.status = status;
    r.contentType = "text/plain; charset=utf-8";
    r.body = message + "\n";
    return r;
}

void addSecurityHeaders(HttpResponse& r) {
    r.headers["Content-Security-Policy"] =
        "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; "
        "img-src 'self' data:; font-src 'self' data:; connect-src 'self'; "
        "object-src 'none'; base-uri 'none'; frame-ancestors 'none'";
    r.headers["X-Frame-Options"] = "DENY";
    r.headers["Referrer-Policy"] = "no-referrer";
}

}  // namespace

StaticSite::StaticSite(const std::string& rootDir) {
    std::error_code ec;
    root_ = fs::canonical(rootDir, ec);
    if (ec || !fs::is_directory(root_)) { error_ = "Dashboard folder not found: " + rootDir; return; }
    if (!fs::is_regular_file(root_ / "index.html")) {
        error_ = "No index.html in " + root_.string() + ". Build the dashboard first (see README).";
    }
}

HttpResponse StaticSite::handle(const HttpRequest& req) const {
    if (req.method != "GET" && req.method != "HEAD") {
        HttpResponse r = textError(405, "Use GET.");
        r.headers["Allow"] = "GET, HEAD";
        return r;
    }

    const std::string& path = req.path;
    if (path.empty() || path[0] != '/' || path.find('\0') != std::string::npos ||
        path.find('\\') != std::string::npos)
        return textError(400, "Bad path.");

    // Split into segments and reject any "." or ".." so requests cannot leave the dashboard folder.
    fs::path relative;
    std::string lastSegment;
    std::stringstream ss(path);
    std::string seg;
    while (std::getline(ss, seg, '/')) {
        if (seg.empty()) continue;
        if (seg == "." || seg == "..") return textError(400, "Bad path.");
        relative /= seg;
        lastSegment = seg;
    }
    if (relative.empty()) relative = "index.html";

    auto load = [&](const fs::path& rel, HttpResponse& out) -> bool {
        std::error_code ec;
        fs::path candidate = fs::weakly_canonical(root_ / rel, ec);
        if (ec) return false;
        // The resolved file (after following any symlinks) must still be inside the root.
        auto mismatch = std::mismatch(root_.begin(), root_.end(), candidate.begin(), candidate.end());
        if (mismatch.first != root_.end()) return false;
        if (!fs::is_regular_file(candidate, ec) || ec) return false;
        uintmax_t size = fs::file_size(candidate, ec);
        if (ec || size > kMaxFileBytes) return false;
        std::ifstream in(candidate, std::ios::binary);
        if (!in) return false;
        std::ostringstream buf;
        buf << in.rdbuf();
        out.status = 200;
        out.body = buf.str();
        std::string ext = candidate.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
        out.contentType = mimeFor(ext);
        return true;
    };

    HttpResponse res;
    bool isIndex = false;
    if (!load(relative, res)) {
        // Paths without a file extension are treated as dashboard routes and get index.html.
        if (lastSegment.find('.') != std::string::npos) return textError(404, "Not found.");
        if (!load("index.html", res)) return textError(404, "Not found.");
        isIndex = true;
    }
    if (relative == fs::path("index.html")) isIndex = true;

    const std::string first = relative.empty() ? "" : relative.begin()->string();
    if (!isIndex && first == "assets") {
        res.headers["Cache-Control"] = "public, max-age=31536000, immutable";  // Vite file names include a hash
    } else {
        res.headers["Cache-Control"] = "no-cache";
    }
    addSecurityHeaders(res);
    return res;
}

}  // namespace mitty
