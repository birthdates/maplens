#include "maplens/json.hpp"
#include "maplens/demangle.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace maplens {

std::string json_escape(const std::string& s) {
    std::ostringstream oss;
    for (unsigned char c : s) {
        switch (c) {
            case '"':  oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b";  break;
            case '\f': oss << "\\f";  break;
            case '\n': oss << "\\n";  break;
            case '\r': oss << "\\r";  break;
            case '\t': oss << "\\t";  break;
            default:
                if (c < 0x20) {
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c) << std::dec;
                } else {
                    oss << static_cast<char>(c);
                }
        }
    }
    return oss.str();
}

namespace {

void write_groups(std::ostringstream& oss, const std::vector<GroupStats>& groups, std::size_t limit) {
    oss << "[";
    std::size_t n = std::min(groups.size(), limit);
    for (std::size_t i = 0; i < n; ++i) {
        const auto& g = groups[i];
        if (i > 0) oss << ",";
        oss << "{\"key\":\"" << json_escape(g.key) << "\","
            << "\"total_size\":" << g.total_size << ","
            << "\"code_size\":" << g.code_size << ","
            << "\"rodata_size\":" << g.rodata_size << ","
            << "\"data_size\":" << g.data_size << ","
            << "\"bss_size\":" << g.bss_size << ","
            << "\"symbol_count\":" << g.symbol_count << ","
            << "\"share_percent\":" << std::fixed << std::setprecision(2) << g.share_percent << "}";
    }
    oss << "]";
}

void write_diff_entries(std::ostringstream& oss, const std::vector<DiffEntry>& entries, std::size_t limit) {
    oss << "[";
    std::size_t n = std::min(entries.size(), limit);
    for (std::size_t i = 0; i < n; ++i) {
        const auto& e = entries[i];
        if (i > 0) oss << ",";
        oss << "{\"name\":\"" << json_escape(e.name) << "\","
            << "\"demangled\":\"" << json_escape(e.demangled) << "\","
            << "\"section\":\"" << json_escape(e.section) << "\","
            << "\"library\":\"" << json_escape(e.library) << "\","
            << "\"status\":\"" << json_escape(e.status) << "\","
            << "\"old_size\":" << e.old_size << ","
            << "\"new_size\":" << e.new_size << ","
            << "\"delta\":" << e.delta << "}";
    }
    oss << "]";
}

} // namespace

std::string report_to_json(const AnalysisReport& r, std::size_t max_symbols) {
    std::ostringstream oss;
    oss << "{";
    oss << "\"title\":\"" << json_escape(r.title) << "\",";
    oss << "\"source_path\":\"" << json_escape(r.source_path) << "\",";
    oss << "\"format\":\"" << json_escape(format_to_string(r.format)) << "\",";
    oss << "\"total_size\":" << r.total_size << ",";
    oss << "\"flash_size\":" << r.flash_size << ",";
    oss << "\"ram_size\":" << r.ram_size << ",";
    oss << "\"total_symbols\":" << r.total_symbols << ",";
    oss << "\"template_symbols\":" << r.template_symbols << ",";

    oss << "\"regions\":[";
    for (std::size_t i = 0; i < r.regions.size(); ++i) {
        const auto& reg = r.regions[i];
        if (i > 0) oss << ",";
        oss << "{\"name\":\"" << json_escape(reg.name) << "\","
            << "\"origin\":" << reg.origin << ","
            << "\"length\":" << reg.length << ","
            << "\"used\":" << reg.used << ","
            << "\"attributes\":\"" << json_escape(reg.attributes) << "\"}";
    }
    oss << "],";

    oss << "\"sections\":[";
    for (std::size_t i = 0; i < r.sections.size(); ++i) {
        const auto& s = r.sections[i];
        if (i > 0) oss << ",";
        oss << "{\"name\":\"" << json_escape(s.name) << "\","
            << "\"category\":\"" << json_escape(s.category) << "\","
            << "\"address\":" << s.address << ","
            << "\"size\":" << s.size << ","
            << "\"symbol_count\":" << s.symbol_count << "}";
    }
    oss << "],";

    oss << "\"by_library\":";
    write_groups(oss, r.by_library, 64);
    oss << ",\"by_object\":";
    write_groups(oss, r.by_object, 64);
    oss << ",\"by_namespace\":";
    write_groups(oss, r.by_namespace, 64);

    oss << ",\"template_bloat\":[";
    std::size_t tn = std::min<std::size_t>(r.template_bloat.size(), 40);
    for (std::size_t i = 0; i < tn; ++i) {
        const auto& tc = r.template_bloat[i];
        if (i > 0) oss << ",";
        oss << "{\"base_name\":\"" << json_escape(tc.base_name) << "\","
            << "\"instance_count\":" << tc.instance_count << ","
            << "\"total_size\":" << tc.total_size << ","
            << "\"largest_instance\":" << tc.largest_instance << ","
            << "\"examples\":[";
        for (std::size_t j = 0; j < tc.examples.size(); ++j) {
            if (j > 0) oss << ",";
            oss << "\"" << json_escape(tc.examples[j]) << "\"";
        }
        oss << "]}";
    }
    oss << "],";

    oss << "\"symbols\":[";
    std::size_t sn = std::min(r.symbols.size(), max_symbols);
    for (std::size_t i = 0; i < sn; ++i) {
        const auto& sym = r.symbols[i];
        if (i > 0) oss << ",";
        oss << "{\"name\":\"" << json_escape(sym.name) << "\","
            << "\"demangled\":\"" << json_escape(sym.demangled) << "\","
            << "\"ns\":\"" << json_escape(sym.ns) << "\","
            << "\"template_base\":\"" << json_escape(sym.template_base) << "\","
            << "\"section\":\"" << json_escape(sym.section) << "\","
            << "\"category\":\"" << json_escape(sym.category) << "\","
            << "\"object_file\":\"" << json_escape(sym.object_file) << "\","
            << "\"library\":\"" << json_escape(sym.library) << "\","
            << "\"address\":" << sym.address << ","
            << "\"size\":" << sym.size << ","
            << "\"is_template\":" << (sym.is_template ? "true" : "false") << "}";
    }
    oss << "],";

    oss << "\"warnings\":[";
    for (std::size_t i = 0; i < r.warnings.size(); ++i) {
        if (i > 0) oss << ",";
        oss << "\"" << json_escape(r.warnings[i]) << "\"";
    }
    oss << "]}";
    return oss.str();
}

std::string diff_to_json(const DiffReport& d, std::size_t max_entries) {
    std::ostringstream oss;
    oss << "{";
    oss << "\"baseline_path\":\"" << json_escape(d.baseline_path) << "\",";
    oss << "\"candidate_path\":\"" << json_escape(d.candidate_path) << "\",";
    oss << "\"old_total\":" << d.old_total << ",";
    oss << "\"new_total\":" << d.new_total << ",";
    oss << "\"delta_total\":" << d.delta_total << ",";
    oss << "\"delta_percent\":" << std::fixed << std::setprecision(2) << d.delta_percent << ",";
    oss << "\"old_flash\":" << d.old_flash << ",";
    oss << "\"new_flash\":" << d.new_flash << ",";
    oss << "\"delta_flash\":" << d.delta_flash << ",";
    oss << "\"old_ram\":" << d.old_ram << ",";
    oss << "\"new_ram\":" << d.new_ram << ",";
    oss << "\"delta_ram\":" << d.delta_ram << ",";
    oss << "\"added_count\":" << d.added_count << ",";
    oss << "\"removed_count\":" << d.removed_count << ",";
    oss << "\"changed_count\":" << d.changed_count << ",";

    oss << "\"sections\":[";
    for (std::size_t i = 0; i < d.sections.size(); ++i) {
        const auto& s = d.sections[i];
        if (i > 0) oss << ",";
        oss << "{\"name\":\"" << json_escape(s.name) << "\","
            << "\"category\":\"" << json_escape(s.category) << "\","
            << "\"old_size\":" << s.old_size << ","
            << "\"new_size\":" << s.new_size << ","
            << "\"delta\":" << s.delta << "}";
    }
    oss << "],";

    oss << "\"top_regressions\":";
    write_diff_entries(oss, d.top_regressions, max_entries);
    oss << ",\"top_savings\":";
    write_diff_entries(oss, d.top_savings, max_entries);
    oss << "}";
    return oss.str();
}

std::string report_to_markdown(const AnalysisReport& r, std::size_t top_n) {
    std::ostringstream oss;
    oss << "## maplens Report: `" << r.title << "`\n\n";
    oss << "- **Format:** " << format_to_string(r.format) << "\n";
    oss << "- **Total Size:** " << format_bytes(r.total_size) << " (" << r.total_symbols << " symbols)\n";
    oss << "- **Flash (code + rodata + data):** " << format_bytes(r.flash_size) << "\n";
    oss << "- **RAM (data + bss):** " << format_bytes(r.ram_size) << "\n\n";

    oss << "### Sections\n\n| Section | Category | Size | Symbols |\n|---|---|---:|---:|\n";
    for (const auto& s : r.sections) {
        oss << "| `" << s.name << "` | " << s.category << " | " << format_bytes(s.size) << " | " << s.symbol_count << " |\n";
    }
    oss << "\n### Top Symbols\n\n| Symbol | Section | Library | Size |\n|---|---|---|---:|\n";
    std::size_t n = std::min(r.symbols.size(), top_n);
    for (std::size_t i = 0; i < n; ++i) {
        const auto& sym = r.symbols[i];
        oss << "| `" << sym.demangled << "` | `" << sym.section << "` | `" << sym.library << "` | " << format_bytes(sym.size) << " |\n";
    }
    return oss.str();
}

std::string diff_to_markdown(const DiffReport& d, std::size_t top_n) {
    std::ostringstream oss;
    oss << "## maplens Size Diff\n\n";
    oss << "| Metric | Baseline | Candidate | Delta |\n|---|---:|---:|---:|\n";
    oss << "| **Total** | " << format_bytes(d.old_total) << " | " << format_bytes(d.new_total) << " | **" << format_delta(d.delta_total) << "** (" << std::fixed << std::setprecision(2) << d.delta_percent << "%) |\n";
    oss << "| Flash | " << format_bytes(d.old_flash) << " | " << format_bytes(d.new_flash) << " | " << format_delta(d.delta_flash) << " |\n";
    oss << "| RAM | " << format_bytes(d.old_ram) << " | " << format_bytes(d.new_ram) << " | " << format_delta(d.delta_ram) << " |\n\n";

    if (!d.top_regressions.empty()) {
        oss << "### Top Regressions\n\n| Status | Symbol | Delta |\n|---|---|---:|\n";
        std::size_t n = std::min(d.top_regressions.size(), top_n);
        for (std::size_t i = 0; i < n; ++i) {
            const auto& e = d.top_regressions[i];
            oss << "| " << e.status << " | `" << e.demangled << "` | " << format_delta(e.delta) << " |\n";
        }
        oss << "\n";
    }
    if (!d.top_savings.empty()) {
        oss << "### Top Savings\n\n| Status | Symbol | Delta |\n|---|---|---:|\n";
        std::size_t n = std::min(d.top_savings.size(), top_n);
        for (std::size_t i = 0; i < n; ++i) {
            const auto& e = d.top_savings[i];
            oss << "| " << e.status << " | `" << e.demangled << "` | " << format_delta(e.delta) << " |\n";
        }
    }
    return oss.str();
}

} // namespace maplens
