#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace maplens {

enum class MapFormat {
    Unknown,
    GnuLd,
    LlvmLld,
    AppleLd64
};

std::string format_to_string(MapFormat fmt);

struct MemoryRegion {
    std::string name;
    uint64_t origin = 0;
    uint64_t length = 0;
    uint64_t used = 0;
    std::string attributes;
};

struct SectionSummary {
    std::string name;
    std::string category; // code, rodata, data, bss, debug, other
    uint64_t address = 0;
    uint64_t size = 0;
    std::size_t symbol_count = 0;
};

struct SymbolEntry {
    std::string name;           // raw mangled name
    std::string demangled;      // human-readable signature
    std::string ns;             // top-level namespace or "global"
    std::string template_base;  // stripped template base if templated
    std::string section;        // e.g. .text, .rodata, __TEXT,__text
    std::string category;       // code, rodata, data, bss, debug, other
    std::string object_file;    // e.g. libcore.a(engine.o)
    std::string library;        // e.g. libcore.a
    uint64_t address = 0;
    uint64_t size = 0;
    bool is_template = false;
};

struct GroupStats {
    std::string key;
    uint64_t total_size = 0;
    uint64_t code_size = 0;
    uint64_t rodata_size = 0;
    uint64_t data_size = 0;
    uint64_t bss_size = 0;
    std::size_t symbol_count = 0;
    double share_percent = 0.0;
};

struct TemplateCluster {
    std::string base_name;
    std::size_t instance_count = 0;
    uint64_t total_size = 0;
    uint64_t largest_instance = 0;
    std::vector<std::string> examples;
};

struct AnalysisReport {
    std::string title;
    std::string source_path;
    MapFormat format = MapFormat::Unknown;
    uint64_t total_size = 0;
    uint64_t flash_size = 0; // code + rodata + data
    uint64_t ram_size = 0;   // data + bss
    std::size_t total_symbols = 0;
    std::size_t template_symbols = 0;
    std::vector<MemoryRegion> regions;
    std::vector<SectionSummary> sections;
    std::vector<GroupStats> by_library;
    std::vector<GroupStats> by_object;
    std::vector<GroupStats> by_namespace;
    std::vector<TemplateCluster> template_bloat;
    std::vector<SymbolEntry> symbols; // sorted descending by size
    std::vector<std::string> warnings;
};

struct DiffEntry {
    std::string name;
    std::string demangled;
    std::string section;
    std::string library;
    std::string status; // added, removed, increased, decreased
    uint64_t old_size = 0;
    uint64_t new_size = 0;
    int64_t delta = 0;
};

struct SectionDiff {
    std::string name;
    std::string category;
    uint64_t old_size = 0;
    uint64_t new_size = 0;
    int64_t delta = 0;
};

struct DiffReport {
    std::string baseline_path;
    std::string candidate_path;
    uint64_t old_total = 0;
    uint64_t new_total = 0;
    int64_t delta_total = 0;
    double delta_percent = 0.0;
    uint64_t old_flash = 0;
    uint64_t new_flash = 0;
    int64_t delta_flash = 0;
    uint64_t old_ram = 0;
    uint64_t new_ram = 0;
    int64_t delta_ram = 0;
    std::size_t added_count = 0;
    std::size_t removed_count = 0;
    std::size_t changed_count = 0;
    std::vector<SectionDiff> sections;
    std::vector<DiffEntry> top_regressions;
    std::vector<DiffEntry> top_savings;
};

} // namespace maplens
