#pragma once

#include <cstdint>
#include <string>

namespace maplens {

// Demangle a C++ Itanium ABI symbol name using __cxa_demangle when available.
std::string demangle_symbol(const std::string& raw);

// Extract the top-level namespace (or "global" / C prefix) from a demangled symbol.
std::string extract_namespace(const std::string& demangled);

// Detect whether a demangled symbol is a C++ template instantiation and return
// its normalized base name (e.g. "std::vector<T>"). Returns empty if not templated.
std::string extract_template_base(const std::string& demangled);

// Classify a linker section name into: code, rodata, data, bss, debug, other.
std::string classify_section(const std::string& section_name);

// Extract library name from an object specification such as "libfoo.a(bar.o)" or "build/bar.o".
std::string extract_library_name(const std::string& object_file);

// Human-readable byte formatter (e.g. "14.2 KiB", "512 B").
std::string format_bytes(uint64_t bytes);

// Signed human-readable byte delta formatter (e.g. "+4.5 KiB", "-128 B").
std::string format_delta(int64_t delta);

} // namespace maplens
