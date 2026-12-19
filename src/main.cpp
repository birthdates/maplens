#include "maplens/analyzer.hpp"
#include "maplens/demangle.hpp"
#include "maplens/json.hpp"
#include "maplens/server.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <string>

namespace {

void print_usage() {
    std::cout << "maplens — Linker Map & Binary Bloat Analyzer\n\n"
              << "Usage:\n"
              << "  maplens analyze <file.map> [--format table|json|markdown] [--top N]\n"
              << "  maplens diff <baseline.map> <candidate.map> [--format table|json|markdown] [--fail-over BYTES]\n"
              << "  maplens serve [--host 127.0.0.1] [--port 8765] [--web web] [--samples samples]\n";
}

void print_report_table(const maplens::AnalysisReport& r, std::size_t top_n) {
    std::cout << "=== maplens Report: " << r.title << " ===\n";
    std::cout << "Format  : " << maplens::format_to_string(r.format) << "\n";
    std::cout << "Total   : " << maplens::format_bytes(r.total_size) << " (" << r.total_symbols << " symbols)\n";
    std::cout << "Flash   : " << maplens::format_bytes(r.flash_size) << "  |  RAM: " << maplens::format_bytes(r.ram_size) << "\n\n";

    std::cout << "Sections:\n";
    for (const auto& s : r.sections) {
        std::cout << "  " << std::left << std::setw(20) << s.name
                  << std::setw(10) << s.category
                  << std::right << std::setw(12) << maplens::format_bytes(s.size)
                  << "  (" << s.symbol_count << " syms)\n";
    }
    std::cout << "\nTop " << std::min(top_n, r.symbols.size()) << " Symbols:\n";
    std::size_t n = std::min(top_n, r.symbols.size());
    for (std::size_t i = 0; i < n; ++i) {
        const auto& sym = r.symbols[i];
        std::string label = sym.demangled;
        if (label.size() > 54) label = label.substr(0, 51) + "...";
        std::cout << "  " << std::right << std::setw(11) << maplens::format_bytes(sym.size)
                  << "  " << std::left << std::setw(16) << sym.section
                  << "  " << label << "\n";
    }
}

void print_diff_table(const maplens::DiffReport& d, std::size_t top_n) {
    std::cout << "=== maplens Diff ===\n";
    std::cout << "Baseline : " << d.baseline_path << " (" << maplens::format_bytes(d.old_total) << ")\n";
    std::cout << "Candidate: " << d.candidate_path << " (" << maplens::format_bytes(d.new_total) << ")\n";
    std::cout << "Delta    : " << maplens::format_delta(d.delta_total)
              << " (" << std::fixed << std::setprecision(2) << d.delta_percent << "%)\n";
    std::cout << "Flash Δ  : " << maplens::format_delta(d.delta_flash)
              << "  |  RAM Δ: " << maplens::format_delta(d.delta_ram) << "\n\n";

    if (!d.top_regressions.empty()) {
        std::cout << "Top Regressions:\n";
        std::size_t n = std::min(top_n, d.top_regressions.size());
        for (std::size_t i = 0; i < n; ++i) {
            const auto& e = d.top_regressions[i];
            std::cout << "  " << std::right << std::setw(11) << maplens::format_delta(e.delta)
                      << "  [" << std::left << std::setw(9) << e.status << "] "
                      << e.demangled << "\n";
        }
    }
    if (!d.top_savings.empty()) {
        std::cout << "\nTop Savings:\n";
        std::size_t n = std::min(top_n, d.top_savings.size());
        for (std::size_t i = 0; i < n; ++i) {
            const auto& e = d.top_savings[i];
            std::cout << "  " << std::right << std::setw(11) << maplens::format_delta(e.delta)
                      << "  [" << std::left << std::setw(9) << e.status << "] "
                      << e.demangled << "\n";
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage();
        return 1;
    }

    std::string cmd = argv[1];
    try {
        if (cmd == "analyze" && argc >= 3) {
            std::string path = argv[2];
            std::string fmt = "table";
            std::size_t top_n = 15;
            for (int i = 3; i < argc; ++i) {
                std::string a = argv[i];
                if (a == "--format" && i + 1 < argc) fmt = argv[++i];
                else if (a == "--top" && i + 1 < argc) top_n = static_cast<std::size_t>(std::stoul(argv[++i]));
            }
            auto rep = maplens::analyze_file(path);
            if (fmt == "json") std::cout << maplens::report_to_json(rep, top_n > 200 ? top_n : 200) << "\n";
            else if (fmt == "markdown") std::cout << maplens::report_to_markdown(rep, top_n) << "\n";
            else print_report_table(rep, top_n);
            return 0;
        }

        if (cmd == "diff" && argc >= 4) {
            std::string base = argv[2];
            std::string cand = argv[3];
            std::string fmt = "table";
            std::size_t top_n = 15;
            int64_t fail_over = -1;
            for (int i = 4; i < argc; ++i) {
                std::string a = argv[i];
                if (a == "--format" && i + 1 < argc) fmt = argv[++i];
                else if (a == "--top" && i + 1 < argc) top_n = static_cast<std::size_t>(std::stoul(argv[++i]));
                else if (a == "--fail-over" && i + 1 < argc) fail_over = std::stoll(argv[++i]);
            }
            auto r1 = maplens::analyze_file(base);
            auto r2 = maplens::analyze_file(cand);
            auto d = maplens::diff_reports(r1, r2);
            if (fmt == "json") std::cout << maplens::diff_to_json(d) << "\n";
            else if (fmt == "markdown") std::cout << maplens::diff_to_markdown(d, top_n) << "\n";
            else print_diff_table(d, top_n);

            if (fail_over >= 0 && d.delta_total > fail_over) {
                std::cerr << "maplens: size regression " << maplens::format_delta(d.delta_total)
                          << " exceeds threshold " << maplens::format_bytes(static_cast<uint64_t>(fail_over)) << "\n";
                return 2;
            }
            return 0;
        }

        if (cmd == "serve") {
            maplens::ServerConfig cfg;
            for (int i = 2; i < argc; ++i) {
                std::string a = argv[i];
                if (a == "--host" && i + 1 < argc) cfg.host = argv[++i];
                else if (a == "--port" && i + 1 < argc) cfg.port = static_cast<uint16_t>(std::stoi(argv[++i]));
                else if (a == "--web" && i + 1 < argc) cfg.web_root = argv[++i];
                else if (a == "--samples" && i + 1 < argc) cfg.samples_dir = argv[++i];
            }
            return maplens::run_http_server(cfg);
        }

        if (cmd == "-h" || cmd == "--help") {
            print_usage();
            return 0;
        }

        print_usage();
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "maplens error: " << e.what() << "\n";
        return 1;
    }
}
