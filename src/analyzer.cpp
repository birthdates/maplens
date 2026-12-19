#include "maplens/analyzer.hpp"
#include "maplens/demangle.hpp"

#include <algorithm>
#include <map>
#include <unordered_map>

namespace maplens {

namespace {

void add_to_group(std::unordered_map<std::string, GroupStats>& map,
                  const std::string& key,
                  const SymbolEntry& sym) {
    auto& g = map[key];
    if (g.key.empty()) g.key = key;
    g.total_size += sym.size;
    g.symbol_count += 1;
    if (sym.category == "code")        g.code_size += sym.size;
    else if (sym.category == "rodata") g.rodata_size += sym.size;
    else if (sym.category == "data")   g.data_size += sym.size;
    else if (sym.category == "bss")    g.bss_size += sym.size;
}

std::vector<GroupStats> finalize_groups(const std::unordered_map<std::string, GroupStats>& map,
                                        uint64_t total_size) {
    std::vector<GroupStats> out;
    out.reserve(map.size());
    for (const auto& [k, v] : map) {
        GroupStats copy = v;
        copy.share_percent = total_size > 0
            ? (static_cast<double>(copy.total_size) * 100.0) / static_cast<double>(total_size)
            : 0.0;
        out.push_back(std::move(copy));
    }
    std::sort(out.begin(), out.end(), [](const GroupStats& a, const GroupStats& b) {
        return a.total_size > b.total_size;
    });
    return out;
}

} // namespace

AnalysisReport analyze_parsed_map(const ParsedMap& parsed,
                                    const std::string& source_path,
                                    const std::string& title) {
    AnalysisReport r;
    r.source_path = source_path;
    r.title = title.empty() ? source_path : title;
    r.format = parsed.format;
    r.regions = parsed.regions;
    r.warnings = parsed.warnings;
    r.symbols = parsed.symbols;

    std::unordered_map<std::string, SectionSummary> sec_map;
    std::unordered_map<std::string, GroupStats> lib_map;
    std::unordered_map<std::string, GroupStats> obj_map;
    std::unordered_map<std::string, GroupStats> ns_map;
    std::unordered_map<std::string, TemplateCluster> tpl_map;

    for (const auto& sym : r.symbols) {
        if (sym.category == "debug") continue;
        r.total_size += sym.size;
        r.total_symbols += 1;

        if (sym.category == "code" || sym.category == "rodata" || sym.category == "data") {
            r.flash_size += sym.size;
        }
        if (sym.category == "data" || sym.category == "bss") {
            r.ram_size += sym.size;
        }

        auto& sec = sec_map[sym.section];
        if (sec.name.empty()) {
            sec.name = sym.section;
            sec.category = sym.category;
            sec.address = sym.address;
        } else if (sym.address < sec.address && sym.address != 0) {
            sec.address = sym.address;
        }
        sec.size += sym.size;
        sec.symbol_count += 1;

        add_to_group(lib_map, sym.library, sym);
        add_to_group(obj_map, sym.object_file, sym);
        add_to_group(ns_map, sym.ns, sym);

        if (sym.is_template && !sym.template_base.empty()) {
            r.template_symbols += 1;
            auto& tc = tpl_map[sym.template_base];
            if (tc.base_name.empty()) tc.base_name = sym.template_base;
            tc.instance_count += 1;
            tc.total_size += sym.size;
            if (sym.size > tc.largest_instance) tc.largest_instance = sym.size;
            if (tc.examples.size() < 4) tc.examples.push_back(sym.demangled);
        }
    }

    // Populate region usage from symbols when memory regions are present
    for (auto& reg : r.regions) {
        uint64_t used = 0;
        for (const auto& sym : r.symbols) {
            if (sym.category == "debug") continue;
            if (sym.address >= reg.origin && sym.address < reg.origin + reg.length) {
                used += sym.size;
            }
        }
        reg.used = used;
    }

    for (auto& [k, v] : sec_map) r.sections.push_back(std::move(v));
    std::sort(r.sections.begin(), r.sections.end(), [](const SectionSummary& a, const SectionSummary& b) {
        return a.size > b.size;
    });

    r.by_library = finalize_groups(lib_map, r.total_size);
    r.by_object = finalize_groups(obj_map, r.total_size);
    r.by_namespace = finalize_groups(ns_map, r.total_size);

    for (auto& [k, v] : tpl_map) {
        if (v.instance_count >= 1) r.template_bloat.push_back(std::move(v));
    }
    std::sort(r.template_bloat.begin(), r.template_bloat.end(), [](const TemplateCluster& a, const TemplateCluster& b) {
        return a.total_size > b.total_size;
    });

    std::sort(r.symbols.begin(), r.symbols.end(), [](const SymbolEntry& a, const SymbolEntry& b) {
        return a.size > b.size;
    });

    if (r.symbols.empty()) {
        r.warnings.push_back("No sized symbols were extracted from this map file.");
    }

    return r;
}

AnalysisReport analyze_file(const std::string& path, const std::string& title) {
    ParsedMap parsed = parse_map_file(path);
    return analyze_parsed_map(parsed, path, title);
}

AnalysisReport analyze_content(const std::string& content,
                               const std::string& source_name,
                               const std::string& title) {
    ParsedMap parsed = parse_map_content(content);
    return analyze_parsed_map(parsed, source_name, title);
}

DiffReport diff_reports(const AnalysisReport& baseline, const AnalysisReport& candidate) {
    DiffReport d;
    d.baseline_path = baseline.source_path;
    d.candidate_path = candidate.source_path;
    d.old_total = baseline.total_size;
    d.new_total = candidate.total_size;
    d.delta_total = static_cast<int64_t>(candidate.total_size) - static_cast<int64_t>(baseline.total_size);
    d.delta_percent = baseline.total_size > 0
        ? (static_cast<double>(d.delta_total) * 100.0) / static_cast<double>(baseline.total_size)
        : 0.0;
    d.old_flash = baseline.flash_size;
    d.new_flash = candidate.flash_size;
    d.delta_flash = static_cast<int64_t>(candidate.flash_size) - static_cast<int64_t>(baseline.flash_size);
    d.old_ram = baseline.ram_size;
    d.new_ram = candidate.ram_size;
    d.delta_ram = static_cast<int64_t>(candidate.ram_size) - static_cast<int64_t>(baseline.ram_size);

    // Section diffs
    std::map<std::string, SectionDiff> sec_diffs;
    for (const auto& s : baseline.sections) {
        auto& sd = sec_diffs[s.name];
        sd.name = s.name;
        sd.category = s.category;
        sd.old_size += s.size;
    }
    for (const auto& s : candidate.sections) {
        auto& sd = sec_diffs[s.name];
        sd.name = s.name;
        if (sd.category.empty()) sd.category = s.category;
        sd.new_size += s.size;
    }
    for (auto& [k, sd] : sec_diffs) {
        sd.delta = static_cast<int64_t>(sd.new_size) - static_cast<int64_t>(sd.old_size);
        d.sections.push_back(std::move(sd));
    }
    std::sort(d.sections.begin(), d.sections.end(), [](const SectionDiff& a, const SectionDiff& b) {
        return std::abs(a.delta) > std::abs(b.delta);
    });

    // Symbol diffs keyed by raw name + section
    auto key_of = [](const SymbolEntry& s) { return s.section + "\n" + s.name; };
    std::unordered_map<std::string, const SymbolEntry*> old_map;
    std::unordered_map<std::string, const SymbolEntry*> new_map;
    for (const auto& s : baseline.symbols) {
        if (s.category == "debug") continue;
        old_map[key_of(s)] = &s;
    }
    for (const auto& s : candidate.symbols) {
        if (s.category == "debug") continue;
        new_map[key_of(s)] = &s;
    }

    std::vector<DiffEntry> pos, neg;
    for (const auto& [k, ns] : new_map) {
        auto it = old_map.find(k);
        if (it == old_map.end()) {
            ++d.added_count;
            DiffEntry e{ns->name, ns->demangled, ns->section, ns->library, "added", 0, ns->size, static_cast<int64_t>(ns->size)};
            pos.push_back(std::move(e));
        } else {
            const auto* os = it->second;
            if (ns->size != os->size) {
                ++d.changed_count;
                int64_t delta = static_cast<int64_t>(ns->size) - static_cast<int64_t>(os->size);
                DiffEntry e{ns->name, ns->demangled, ns->section, ns->library, delta > 0 ? "increased" : "decreased", os->size, ns->size, delta};
                if (delta > 0) pos.push_back(std::move(e));
                else neg.push_back(std::move(e));
            }
        }
    }
    for (const auto& [k, os] : old_map) {
        if (new_map.find(k) == new_map.end()) {
            ++d.removed_count;
            DiffEntry e{os->name, os->demangled, os->section, os->library, "removed", os->size, 0, -static_cast<int64_t>(os->size)};
            neg.push_back(std::move(e));
        }
    }

    std::sort(pos.begin(), pos.end(), [](const DiffEntry& a, const DiffEntry& b) { return a.delta > b.delta; });
    std::sort(neg.begin(), neg.end(), [](const DiffEntry& a, const DiffEntry& b) { return a.delta < b.delta; });

    d.top_regressions = std::move(pos);
    d.top_savings = std::move(neg);
    return d;
}

} // namespace maplens
