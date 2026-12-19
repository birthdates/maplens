#pragma once

#include "maplens/types.hpp"
#include <string>

namespace maplens {

std::string json_escape(const std::string& s);
std::string report_to_json(const AnalysisReport& report, std::size_t max_symbols = 200);
std::string diff_to_json(const DiffReport& diff, std::size_t max_entries = 100);
std::string report_to_markdown(const AnalysisReport& report, std::size_t top_n = 12);
std::string diff_to_markdown(const DiffReport& diff, std::size_t top_n = 15);

} // namespace maplens
