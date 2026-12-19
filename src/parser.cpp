#include "maplens/parser.hpp"
#include "maplens/demangle.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace maplens {

namespace {

std::string trim(const std::string& s) {
    std::size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::vector<std::string> split_ws(const std::string& s) {
    std::vector<std::string> out;
    std::istringstream iss(s);
    std::string tok;
    while (iss >> tok) out.push_back(tok);
    return out;
}

bool parse_hex(const std::string& s, uint64_t& val) {
    std::string t = s;
    if (t.rfind("0x", 0) == 0 || t.rfind("0X", 0) == 0) t = t.substr(2);
    if (t.empty()) return false;
    for (unsigned char c : t) {
        if (!std::isxdigit(c)) return false;
    }
    try {
        val = std::stoull(t, nullptr, 16);
        return true;
    } catch (...) {
        return false;
    }
}

void populate_symbol_metadata(SymbolEntry& sym) {
    sym.demangled = demangle_symbol(sym.name);
    sym.ns = extract_namespace(sym.demangled);
    sym.template_base = extract_template_base(sym.demangled);
    sym.is_template = !sym.template_base.empty();
    sym.category = classify_section(sym.section);
    sym.library = extract_library_name(sym.object_file);
}

ParsedMap parse_gnu_ld(const std::string& content) {
    ParsedMap out;
    out.format = MapFormat::GnuLd;

    std::istringstream iss(content);
    std::string line;
    bool in_mem_cfg = false;
    bool in_map = false;
    std::string pending_section;

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string t = trim(line);
        if (t.empty()) continue;

        if (t == "Memory Configuration") {
            in_mem_cfg = true;
            in_map = false;
            continue;
        }
        if (t == "Linker script and memory map") {
            in_mem_cfg = false;
            in_map = true;
            continue;
        }

        if (in_mem_cfg) {
            if (t.rfind("Name", 0) == 0) continue;
            auto toks = split_ws(t);
            if (toks.size() >= 3 && toks[0] != "*default*") {
                uint64_t orig = 0, len = 0;
                if (parse_hex(toks[1], orig) && parse_hex(toks[2], len)) {
                    MemoryRegion r;
                    r.name = toks[0];
                    r.origin = orig;
                    r.length = len;
                    if (toks.size() >= 4) r.attributes = toks[3];
                    out.regions.push_back(std::move(r));
                }
            }
            continue;
        }

        if (!in_map) {
            // Heuristic: allow minimal snippets without header
            if (t.rfind(".text", 0) == 0 || t.rfind(".rodata", 0) == 0 ||
                t.rfind(".data", 0) == 0 || t.rfind(".bss", 0) == 0) {
                in_map = true;
            } else {
                continue;
            }
        }

        // Ignore FILL / LOAD / START GROUP / OUTPUT lines
        if (t.rfind("LOAD ", 0) == 0 || t.rfind("OUTPUT(", 0) == 0 ||
            t.rfind("START GROUP", 0) == 0 || t.rfind("END GROUP", 0) == 0 ||
            t.rfind("*fill*", 0) == 0 || t[0] == '*') {
            pending_section.clear();
            continue;
        }

        auto toks = split_ws(t);
        if (toks.empty()) continue;

        // Continuation line after a long section name on the previous line:
        // " .text._ZN3foo3barEv\n                0x08001234       0x1a0 libfoo.a(bar.o)"
        if (!pending_section.empty() && toks.size() >= 2 && toks[0].rfind("0x", 0) == 0) {
            uint64_t addr = 0, sz = 0;
            if (parse_hex(toks[0], addr) && parse_hex(toks[1], sz) && sz > 0) {
                SymbolEntry sym;
                auto dot = pending_section.find('.', 1);
                if (dot != std::string::npos) {
                    sym.section = pending_section.substr(0, dot);
                    sym.name = pending_section.substr(dot + 1);
                } else {
                    sym.section = pending_section;
                    sym.name = pending_section;
                }
                sym.address = addr;
                sym.size = sz;
                sym.object_file = toks.size() >= 3 ? toks[2] : "unknown";
                populate_symbol_metadata(sym);
                out.symbols.push_back(std::move(sym));
            }
            pending_section.clear();
            continue;
        }

        // Single-line input section entry:
        // " .text.my_func   0x08001000   0x120  build/main.o"
        if (line[0] == ' ' && toks.size() >= 3 && toks[0][0] == '.' && toks[1].rfind("0x", 0) == 0) {
            uint64_t addr = 0, sz = 0;
            if (parse_hex(toks[1], addr) && parse_hex(toks[2], sz) && sz > 0) {
                SymbolEntry sym;
                std::string full = toks[0];
                auto dot = full.find('.', 1);
                if (dot != std::string::npos) {
                    sym.section = full.substr(0, dot);
                    sym.name = full.substr(dot + 1);
                } else {
                    sym.section = full;
                    sym.name = full;
                }
                sym.address = addr;
                sym.size = sz;
                sym.object_file = toks.size() >= 4 ? toks[3] : "unknown";
                populate_symbol_metadata(sym);
                out.symbols.push_back(std::move(sym));
            }
            pending_section.clear();
            continue;
        }

        // Long input section name alone on a line
        if (line[0] == ' ' && toks.size() == 1 && toks[0][0] == '.') {
            pending_section = toks[0];
            continue;
        }

        // Output section summary line:
        // ".text           0x08000000    0x12340"
        if (line[0] != ' ' && toks.size() >= 3 && toks[0][0] == '.' && toks[1].rfind("0x", 0) == 0) {
            uint64_t addr = 0, sz = 0;
            if (parse_hex(toks[1], addr) && parse_hex(toks[2], sz)) {
                SectionSummary ss;
                ss.name = toks[0];
                ss.category = classify_section(ss.name);
                ss.address = addr;
                ss.size = sz;
                out.raw_sections.push_back(std::move(ss));
            }
            pending_section.clear();
            continue;
        }

        pending_section.clear();
    }

    return out;
}

ParsedMap parse_llvm_lld(const std::string& content) {
    ParsedMap out;
    out.format = MapFormat::LlvmLld;

    std::istringstream iss(content);
    std::string line;
    std::string current_section = ".text";
    std::string current_object = "unknown";

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string t = trim(line);
        if (t.empty() || t.rfind("VMA", 0) == 0 || t.rfind("Address", 0) == 0) continue;

        auto toks = split_ws(t);
        if (toks.size() < 4) continue;

        uint64_t vma = 0, lma = 0, sz = 0;
        if (!parse_hex(toks[0], vma) || !parse_hex(toks[1], lma) || !parse_hex(toks[2], sz)) {
            continue;
        }

        // Count leading spaces of the description field (toks[3])
        std::size_t col = line.find(toks[3], line.find(toks[2]) + toks[2].size());
        // Output section lines start at token 3 with a section name like ".text"
        if (toks.size() == 5 && toks[3][0] == '.' && toks[4].find(':') == std::string::npos &&
            toks[3].find('.') == toks[3].rfind('.')) {
            current_section = toks[3];
            SectionSummary ss;
            ss.name = current_section;
            ss.category = classify_section(current_section);
            ss.address = vma;
            ss.size = sz;
            out.raw_sections.push_back(std::move(ss));
            continue;
        }

        // Input object line e.g. "libcore.a(engine.o):(.text)"
        std::string desc = line.substr(col == std::string::npos ? 0 : col);
        desc = trim(desc);
        if (desc.find(":(") != std::string::npos) {
            auto colon = desc.find(":(");
            current_object = desc.substr(0, colon);
            auto close = desc.find(')', colon + 2);
            if (close != std::string::npos) {
                std::string sec = desc.substr(colon + 2, close - (colon + 2));
                auto dot = sec.find('.', 1);
                current_section = dot != std::string::npos ? sec.substr(0, dot) : sec;
            }
            continue;
        }

        if (sz > 0 && desc.rfind("$", 0) != 0) {
            SymbolEntry sym;
            sym.name = desc;
            sym.section = current_section;
            sym.object_file = current_object;
            sym.address = vma;
            sym.size = sz;
            populate_symbol_metadata(sym);
            out.symbols.push_back(std::move(sym));
        }
    }

    return out;
}

ParsedMap parse_apple_ld64(const std::string& content) {
    ParsedMap out;
    out.format = MapFormat::AppleLd64;

    std::istringstream iss(content);
    std::string line;
    std::unordered_map<std::string, std::string> object_files;

    enum class State { Header, Objects, Sections, Symbols };
    State state = State::Header;

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string t = trim(line);
        if (t.empty()) continue;

        if (t.rfind("# Object files:", 0) == 0) { state = State::Objects; continue; }
        if (t.rfind("# Sections:", 0) == 0)     { state = State::Sections; continue; }
        if (t.rfind("# Symbols:", 0) == 0)      { state = State::Symbols; continue; }
        if (t[0] == '#') continue;

        if (state == State::Objects) {
            // "[  1] build/main.o"
            auto rb = t.find(']');
            if (t[0] == '[' && rb != std::string::npos) {
                std::string id = t.substr(0, rb + 1);
                // normalize whitespace inside brackets
                std::string num;
                for (char c : id) if (std::isdigit(static_cast<unsigned char>(c))) num.push_back(c);
                object_files["[" + num + "]"] = trim(t.substr(rb + 1));
            }
            continue;
        }

        if (state == State::Sections) {
            auto toks = split_ws(t);
            if (toks.size() >= 4) {
                uint64_t addr = 0, sz = 0;
                if (parse_hex(toks[0], addr) && parse_hex(toks[1], sz)) {
                    SectionSummary ss;
                    ss.name = toks[2] + "," + toks[3];
                    ss.category = classify_section(ss.name);
                    ss.address = addr;
                    ss.size = sz;
                    out.raw_sections.push_back(std::move(ss));
                }
            }
            continue;
        }

        if (state == State::Symbols) {
            // "0x100003A10  0x00000120  [  1] _main"
            auto toks = split_ws(t);
            if (toks.size() >= 4) {
                uint64_t addr = 0, sz = 0;
                if (!parse_hex(toks[0], addr) || !parse_hex(toks[1], sz) || sz == 0) continue;

                auto lb = t.find('[');
                auto rb = t.find(']', lb == std::string::npos ? 0 : lb);
                if (lb == std::string::npos || rb == std::string::npos) continue;
                std::string num;
                for (std::size_t i = lb; i <= rb; ++i) {
                    if (std::isdigit(static_cast<unsigned char>(t[i]))) num.push_back(t[i]);
                }
                std::string obj_key = "[" + num + "]";
                std::string sym_name = trim(t.substr(rb + 1));
                if (sym_name.empty()) continue;

                SymbolEntry sym;
                sym.name = sym_name;
                sym.address = addr;
                sym.size = sz;
                auto it = object_files.find(obj_key);
                sym.object_file = (it != object_files.end()) ? it->second : obj_key;

                // Match section by address range
                sym.section = "__TEXT,__text";
                for (const auto& s : out.raw_sections) {
                    if (addr >= s.address && addr < s.address + s.size) {
                        sym.section = s.name;
                        break;
                    }
                }
                populate_symbol_metadata(sym);
                out.symbols.push_back(std::move(sym));
            }
        }
    }

    return out;
}

} // namespace

MapFormat detect_format(const std::string& content) {
    if (content.find("# Object files:") != std::string::npos &&
        content.find("# Symbols:") != std::string::npos) {
        return MapFormat::AppleLd64;
    }
    if (content.find("VMA") != std::string::npos &&
        content.find("LMA") != std::string::npos &&
        content.find("Align") != std::string::npos) {
        return MapFormat::LlvmLld;
    }
    if (content.find("Memory Configuration") != std::string::npos ||
        content.find("Linker script and memory map") != std::string::npos ||
        content.find("Archive member included") != std::string::npos) {
        return MapFormat::GnuLd;
    }
    return MapFormat::GnuLd;
}

ParsedMap parse_map_content(const std::string& content, MapFormat hint) {
    MapFormat fmt = (hint == MapFormat::Unknown) ? detect_format(content) : hint;
    switch (fmt) {
        case MapFormat::AppleLd64: return parse_apple_ld64(content);
        case MapFormat::LlvmLld:   return parse_llvm_lld(content);
        case MapFormat::GnuLd:
        default:                   return parse_gnu_ld(content);
    }
}

ParsedMap parse_map_file(const std::string& path, MapFormat hint) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        throw std::runtime_error("Failed to open map file: " + path);
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return parse_map_content(oss.str(), hint);
}

} // namespace maplens
