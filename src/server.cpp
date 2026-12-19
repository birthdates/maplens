#include "maplens/server.hpp"
#include "maplens/analyzer.hpp"
#include "maplens/json.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace maplens {

namespace {

std::string mime_type(const std::string& path) {
    if (path.size() >= 5 && path.substr(path.size() - 5) == ".html") return "text/html; charset=utf-8";
    if (path.size() >= 4 && path.substr(path.size() - 4) == ".css")  return "text/css; charset=utf-8";
    if (path.size() >= 3 && path.substr(path.size() - 3) == ".js")   return "application/javascript; charset=utf-8";
    if (path.size() >= 4 && path.substr(path.size() - 4) == ".svg")  return "image/svg+xml";
    if (path.size() >= 4 && path.substr(path.size() - 4) == ".png")  return "image/png";
    if (path.size() >= 5 && path.substr(path.size() - 5) == ".json") return "application/json; charset=utf-8";
    return "application/octet-stream";
}

std::string read_file_bytes(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return "";
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

void send_response(int fd, int status, const std::string& status_text,
                   const std::string& content_type, const std::string& body) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << " " << status_text << "\r\n"
        << "Content-Type: " << content_type << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Access-Control-Allow-Origin: *\r\n"
        << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        << "Access-Control-Allow-Headers: Content-Type\r\n"
        << "Connection: close\r\n\r\n"
        << body;
    std::string resp = oss.str();
    std::size_t sent = 0;
    while (sent < resp.size()) {
        ssize_t n = ::send(fd, resp.data() + sent, resp.size() - sent, 0);
        if (n <= 0) break;
        sent += static_cast<std::size_t>(n);
    }
}

std::string get_query_param(const std::string& query, const std::string& key) {
    std::istringstream iss(query);
    std::string pair;
    while (std::getline(iss, pair, '&')) {
        auto eq = pair.find('=');
        if (eq != std::string::npos && pair.substr(0, eq) == key) {
            return pair.substr(eq + 1);
        }
    }
    return "";
}

bool is_safe_filename(const std::string& name) {
    return !name.empty() && name.find("..") == std::string::npos &&
           name.find('/') == std::string::npos && name.find('\\') == std::string::npos;
}

void handle_client(int fd, const ServerConfig& config) {
    std::string req;
    req.reserve(4096);
    char buf[8192];
    std::size_t content_length = 0;
    std::size_t header_end = std::string::npos;

    while (true) {
        ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        req.append(buf, static_cast<std::size_t>(n));
        if (header_end == std::string::npos) {
            header_end = req.find("\r\n\r\n");
            if (header_end != std::string::npos) {
                std::string headers = req.substr(0, header_end);
                std::string lower = headers;
                std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
                auto cl = lower.find("content-length:");
                if (cl != std::string::npos) {
                    std::size_t start = cl + 15;
                    while (start < lower.size() && (lower[start] == ' ' || lower[start] == '\t')) ++start;
                    content_length = static_cast<std::size_t>(std::strtoull(lower.c_str() + start, nullptr, 10));
                }
            }
        }
        if (header_end != std::string::npos && req.size() >= header_end + 4 + content_length) {
            break;
        }
        if (req.size() > 16 * 1024 * 1024) break;
    }

    if (req.empty()) return;

    std::istringstream first(req);
    std::string method, target;
    first >> method >> target;
    std::string body = (header_end != std::string::npos) ? req.substr(header_end + 4) : "";

    std::string path = target;
    std::string query;
    auto qpos = target.find('?');
    if (qpos != std::string::npos) {
        path = target.substr(0, qpos);
        query = target.substr(qpos + 1);
    }

    if (method == "OPTIONS") {
        send_response(fd, 204, "No Content", "text/plain", "");
        return;
    }

    if (path == "/api/health") {
        send_response(fd, 200, "OK", "application/json", "{\"status\":\"ok\",\"engine\":\"maplens\"}");
        return;
    }

    if (path == "/api/samples" && method == "GET") {
        std::ostringstream oss;
        oss << "[";
        bool first_item = true;
        if (fs::exists(config.samples_dir)) {
            std::vector<fs::path> files;
            for (const auto& entry : fs::directory_iterator(config.samples_dir)) {
                if (entry.is_regular_file() && entry.path().extension() == ".map") {
                    files.push_back(entry.path());
                }
            }
            std::sort(files.begin(), files.end());
            for (const auto& f : files) {
                if (!first_item) oss << ",";
                first_item = false;
                oss << "{\"name\":\"" << json_escape(f.filename().string()) << "\","
                    << "\"bytes\":" << fs::file_size(f) << "}";
            }
        }
        oss << "]";
        send_response(fd, 200, "OK", "application/json", oss.str());
        return;
    }

    if (path == "/api/sample" && method == "GET") {
        std::string name = get_query_param(query, "name");
        if (!is_safe_filename(name)) {
            send_response(fd, 400, "Bad Request", "application/json", "{\"error\":\"Invalid sample name\"}");
            return;
        }
        fs::path full = fs::path(config.samples_dir) / name;
        if (!fs::exists(full)) {
            send_response(fd, 404, "Not Found", "application/json", "{\"error\":\"Sample not found\"}");
            return;
        }
        try {
            auto rep = analyze_file(full.string(), name);
            send_response(fd, 200, "OK", "application/json", report_to_json(rep, 250));
        } catch (const std::exception& e) {
            send_response(fd, 500, "Internal Server Error", "application/json",
                          "{\"error\":\"" + json_escape(e.what()) + "\"}");
        }
        return;
    }

    if (path == "/api/diff" && method == "GET") {
        std::string base = get_query_param(query, "baseline");
        std::string cand = get_query_param(query, "candidate");
        if (!is_safe_filename(base) || !is_safe_filename(cand)) {
            send_response(fd, 400, "Bad Request", "application/json", "{\"error\":\"Invalid sample names\"}");
            return;
        }
        fs::path bpath = fs::path(config.samples_dir) / base;
        fs::path cpath = fs::path(config.samples_dir) / cand;
        if (!fs::exists(bpath) || !fs::exists(cpath)) {
            send_response(fd, 404, "Not Found", "application/json", "{\"error\":\"Sample file missing\"}");
            return;
        }
        try {
            auto r1 = analyze_file(bpath.string(), base);
            auto r2 = analyze_file(cpath.string(), cand);
            auto diff = diff_reports(r1, r2);
            send_response(fd, 200, "OK", "application/json", diff_to_json(diff, 100));
        } catch (const std::exception& e) {
            send_response(fd, 500, "Internal Server Error", "application/json",
                          "{\"error\":\"" + json_escape(e.what()) + "\"}");
        }
        return;
    }

    if (path == "/api/analyze" && method == "POST") {
        std::string name = get_query_param(query, "name");
        if (name.empty()) name = "uploaded.map";
        try {
            auto rep = analyze_content(body, name, name);
            send_response(fd, 200, "OK", "application/json", report_to_json(rep, 300));
        } catch (const std::exception& e) {
            send_response(fd, 400, "Bad Request", "application/json",
                          "{\"error\":\"" + json_escape(e.what()) + "\"}");
        }
        return;
    }

    // Static assets from web_root
    if (path == "/") path = "/index.html";
    if (path.find("..") != std::string::npos) {
        send_response(fd, 403, "Forbidden", "text/plain", "Forbidden");
        return;
    }
    fs::path file_path = fs::path(config.web_root) / path.substr(1);
    if (!fs::exists(file_path) || !fs::is_regular_file(file_path)) {
        send_response(fd, 404, "Not Found", "text/plain", "Not Found");
        return;
    }
    send_response(fd, 200, "OK", mime_type(file_path.string()), read_file_bytes(file_path));
}

} // namespace

int run_http_server(const ServerConfig& config) {
    int srv = ::socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) {
        std::cerr << "maplens: failed to create socket\n";
        return 1;
    }
    int opt = 1;
    ::setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(config.port);
    if (::inet_pton(AF_INET, config.host.c_str(), &addr.sin_addr) <= 0) {
        addr.sin_addr.s_addr = INADDR_LOOPBACK;
    }

    if (::bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        std::cerr << "maplens: failed to bind " << config.host << ":" << config.port << "\n";
        ::close(srv);
        return 1;
    }
    if (::listen(srv, 16) < 0) {
        std::cerr << "maplens: listen failed\n";
        ::close(srv);
        return 1;
    }

    std::cout << "maplens server listening at http://" << config.host << ":" << config.port << "/\n" << std::flush;
    while (true) {
        sockaddr_in caddr{};
        socklen_t clen = sizeof(caddr);
        int cfd = ::accept(srv, reinterpret_cast<sockaddr*>(&caddr), &clen);
        if (cfd < 0) continue;
        handle_client(cfd, config);
        ::close(cfd);
    }
    ::close(srv);
    return 0;
}

} // namespace maplens
