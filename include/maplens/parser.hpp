#pragma once

#include "maplens/types.hpp"
#include <string>
#include <vector>

namespace maplens {

struct ParsedMap {
    MapFormat format = MapFormat::Unknown;
    std::vector<MemoryRegion> regions;
    std::vector<SymbolEntry> symbols;
    std::vector<SectionSummary> raw_sections;
    std::vector<std::string> warnings;
};

MapFormat detect_format(const std::string& content);
ParsedMap parse_map_content(const std::string& content, MapFormat hint = MapFormat::Unknown);
ParsedMap parse_map_file(const std::string& path, MapFormat hint = MapFormat::Unknown);

} // namespace maplens
