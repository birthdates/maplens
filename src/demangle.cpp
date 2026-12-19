#include "maplens/demangle.hpp"
#include "maplens/types.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iomanip>
#include <sstream>

#if defined(__GNUC__) || defined(__clang__)
#include <cxxabi.h>
#define MAPLENS_HAS_CXA_DEMANGLE 1
#endif

namespace maplens {

std::string format_to_string(MapFormat fmt) {
    switch (fmt) {
        case MapFormat::GnuLd:     return "GNU ld";
        case MapFormat::LlvmLld:   return "LLVM lld";
        case MapFormat::AppleLd64: return "Apple ld64";
        default:                   return "Unknown";
    }
}

std::string demangle_symbol(const std::string& raw) {
    if (raw.empty()) return "";
    // Strip leading Mach-O underscore if it precedes an Itanium mangled name.
    std::string candidate = raw;
    if (candidate.size() > 3 && candidate[0] == '_' && candidate[1] == '_' && candidate[2] == 'Z') {
        candidate = candidate.substr(1);
    }

#ifdef MAPLENS_HAS_CXA_DEMANGLE
    if (candidate.rfind("_Z", 0) == 0) {
        int status = 0;
        char* out = abi::__cxa_demangle(candidate.c_str(), nullptr, nullptr, &status);
        if (status == 0 && out != nullptr) {
            std::string result(out);
            std::free(out);
            return result;
        }
        if (out != nullptr) std::free(out);
    }
#endif
    // Strip leading single underscore on Apple C symbols for readability
    if (raw.size() > 1 && raw[0] == '_' && std::isalpha(static_cast<unsigned char>(raw[1]))) {
        return raw.substr(1);
    }
    return raw;
}

std::string extract_namespace(const std::string& demangled) {
    if (demangled.empty()) return "global";
    // Trim return type prefix if present (heuristic: take token containing :: before '(')
    auto paren = demangled.find('(');
    std::string head = paren == std::string::npos ? demangled : demangled.substr(0, paren);
    auto last_space = head.rfind(' ');
    if (last_space != std::string::npos) {
        // Make sure we aren't inside angle brackets
        int depth = 0;
        std::size_t split = std::string::npos;
        for (std::size_t i = 0; i < head.size(); ++i) {
            if (head[i] == '<') ++depth;
            else if (head[i] == '>') --depth;
            else if (head[i] == ' ' && depth == 0) split = i;
        }
        if (split != std::string::npos && split + 1 < head.size()) {
            head = head.substr(split + 1);
        }
    }
    // Find first "::" outside angle brackets
    int depth = 0;
    for (std::size_t i = 0; i + 1 < head.size(); ++i) {
        if (head[i] == '<') ++depth;
        else if (head[i] == '>') --depth;
        else if (depth == 0 && head[i] == ':' && head[i + 1] == ':') {
            std::string ns = head.substr(0, i);
            // Strip any leading template/reference chars
            while (!ns.empty() && (ns[0] == '*' || ns[0] == '&')) ns.erase(ns.begin());
            if (!ns.empty() && ns != "non-virtual" && ns != "typeinfo" && ns != "vtable") {
                return ns;
            }
        }
    }
    // Group common C prefixes like "hal_" or "lwip_"
    auto us = head.find('_');
    if (us != std::string::npos && us >= 2 && us <= 10) {
        std::string prefix = head.substr(0, us);
        bool all_lower = std::all_of(prefix.begin(), prefix.end(), [](unsigned char c) {
            return std::islower(c) || std::isdigit(c);
        });
        if (all_lower) return prefix + "_*";
    }
    return "global";
}

std::string extract_template_base(const std::string& demangled) {
    auto lt = demangled.find('<');
    if (lt == std::string::npos) return "";
    // Ignore operators like operator<, operator<<, operator<=
    if (lt >= 8 && demangled.substr(lt - 8, 8) == "operator") return "";
    auto paren = demangled.find('(');
    if (paren != std::string::npos && lt > paren) return "";

    std::string prefix = demangled.substr(0, lt);
    // Trim leading return type if any
    int depth = 0;
    std::size_t split = std::string::npos;
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        if (prefix[i] == ' ' && depth == 0) split = i;
    }
    if (split != std::string::npos && split + 1 < prefix.size()) {
        prefix = prefix.substr(split + 1);
    }
    if (prefix.size() < 2) return "";
    return prefix + "<T>";
}

std::string classify_section(const std::string& s) {
    std::string low = s;
    std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (low.find("debug") != std::string::npos || low.find("dwarf") != std::string::npos ||
        low.find(".comment") != std::string::npos || low.find(".stab") != std::string::npos) {
        return "debug";
    }
    if (low.find(".bss") != std::string::npos || low.find("__bss") != std::string::npos ||
        low.find("__common") != std::string::npos || low.find(".noinit") != std::string::npos ||
        low.find("sbss") != std::string::npos || low.find("tbss") != std::string::npos) {
        return "bss";
    }
    if (low.find(".rodata") != std::string::npos || low.find("__const") != std::string::npos ||
        low.find("__cstring") != std::string::npos || low.find(".rdata") != std::string::npos ||
        low.find("eh_frame") != std::string::npos || low.find(".strtab") != std::string::npos) {
        return "rodata";
    }
    if (low.find(".text") != std::string::npos || low.find("__text") != std::string::npos ||
        low.find(".init") != std::string::npos || low.find(".fini") != std::string::npos ||
        low.find(".plt") != std::string::npos || low.find(".stubs") != std::string::npos ||
        low.find(".isr_vector") != std::string::npos) {
        return "code";
    }
    if (low.find(".data") != std::string::npos || low.find("__data") != std::string::npos ||
        low.find(".got") != std::string::npos || low.find(".tdata") != std::string::npos ||
        low.find("sdata") != std::string::npos || low.find("objc_") != std::string::npos) {
        return "data";
    }
    return "other";
}

std::string extract_library_name(const std::string& object_file) {
    if (object_file.empty()) return "unknown";
    auto paren = object_file.find('(');
    std::string lib = (paren != std::string::npos) ? object_file.substr(0, paren) : object_file;
    auto slash = lib.find_last_of("/\\");
    if (slash != std::string::npos) lib = lib.substr(slash + 1);
    return lib.empty() ? "unknown" : lib;
}

std::string format_bytes(uint64_t bytes) {
    std::ostringstream oss;
    if (bytes < 1024) {
        oss << bytes << " B";
    } else if (bytes < 1024ULL * 1024ULL) {
        oss << std::fixed << std::setprecision(1) << (static_cast<double>(bytes) / 1024.0) << " KiB";
    } else {
        oss << std::fixed << std::setprecision(2) << (static_cast<double>(bytes) / (1024.0 * 1024.0)) << " MiB";
    }
    return oss.str();
}

std::string format_delta(int64_t delta) {
    if (delta == 0) return "0 B";
    uint64_t mag = static_cast<uint64_t>(delta < 0 ? -delta : delta);
    return (delta > 0 ? "+" : "-") + format_bytes(mag);
}

} // namespace maplens
