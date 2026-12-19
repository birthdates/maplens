#pragma once

#include "maplens/parser.hpp"
#include "maplens/types.hpp"
#include <string>

namespace maplens {

AnalysisReport analyze_parsed_map(const ParsedMap& parsed, const std::string& source_path, const std::string& title = "");
AnalysisReport analyze_file(const std::string& path, const std::string& title = "");
AnalysisReport analyze_content(const std::string& content, const std::string& source_name = "upload.map", const std::string& title = "");
DiffReport diff_reports(const AnalysisReport& baseline, const AnalysisReport& candidate);

} // namespace maplens
