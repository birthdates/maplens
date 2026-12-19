#pragma once

#include <cstdint>
#include <string>

namespace maplens {

struct ServerConfig {
    std::string host = "127.0.0.1";
    uint16_t port = 8765;
    std::string web_root = "web";
    std::string samples_dir = "samples";
    std::string default_map;
};

int run_http_server(const ServerConfig& config);

} // namespace maplens
