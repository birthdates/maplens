#include "maplens/analyzer.hpp"
#include "maplens/demangle.hpp"
#include "maplens/json.hpp"
#include "maplens/parser.hpp"

#include <cassert>
#include <iostream>
#include <string>

using namespace maplens;

static void test_demangle_and_classify() {
    assert(demangle_symbol("_Z3fooi") == "foo(int)");
    assert(extract_namespace("audio::dsp::BiquadFilter::process(float)") == "audio");
    assert(extract_namespace("hal_uart_write") == "hal_*");
    assert(extract_template_base("std::vector<int>::push_back(int const&)") == "std::vector<T>");
    assert(extract_template_base("plain_function()") == "");
    assert(classify_section(".text") == "code");
    assert(classify_section(".rodata.str1.1") == "rodata");
    assert(classify_section(".data") == "data");
    assert(classify_section(".bss.heap") == "bss");
    assert(classify_section("__TEXT,__text") == "code");
    assert(classify_section("__DATA,__common") == "bss");
    assert(extract_library_name("libcore.a(engine.o)") == "libcore.a");
    assert(extract_library_name("build/obj/main.o") == "main.o");
    assert(format_bytes(512) == "512 B");
    assert(format_bytes(2048) == "2.0 KiB");
    assert(format_delta(-1024) == "-1.0 KiB");
    assert(format_delta(1024) == "+1.0 KiB");
}

static void test_gnu_ld_parser_and_regions() {
    const std::string map = R"(
Memory Configuration

Name             Origin             Length             Attributes
FLASH            0x08000000         0x00040000         xr
RAM              0x20000000         0x00010000         xrw

Linker script and memory map
.text           0x08000000    0x1000
 .text._ZN3app4initEv
                0x08000100    0x200 build/app.o
 .text._ZNSt6vectorIiE9push_backERKi 0x08000300 0x400 libstd.a(vec.o)
.rodata         0x08001000    0x400
 .rodata.banner 0x08001000    0x100 build/app.o
.bss            0x20000000    0x800
 .bss.rx_buffer 0x20000000    0x800 libhal.a(uart.o)
)";
    auto parsed = parse_map_content(map);
    assert(parsed.format == MapFormat::GnuLd);
    assert(parsed.regions.size() == 2);
    assert(parsed.symbols.size() == 4);

    auto rep = analyze_parsed_map(parsed, "test.map", "Test FW");
    assert(rep.total_symbols == 4);
    assert(rep.total_size == 0x200 + 0x400 + 0x100 + 0x800);
    assert(rep.flash_size == 0x200 + 0x400 + 0x100);
    assert(rep.ram_size == 0x800);
    assert(rep.regions[0].used == 0x200 + 0x400 + 0x100);
    assert(rep.regions[1].used == 0x800);
    assert(!rep.by_library.empty());

    std::string j = report_to_json(rep);
    assert(j.find("\"format\":\"GNU ld\"") != std::string::npos);
    assert(j.find("\"by_library\":[") != std::string::npos);
}

static void test_apple_ld64_parser() {
    const std::string map = R"(
# Path: build/demo
# Arch: arm64
# Object files:
[  0] linker synthesized
[  1] build/main.o
[  2] librender.a(shader.o)
# Sections:
# Address       Size        Segment     Section
0x100001000     0x00002000  __TEXT      __text
0x100004000     0x00000800  __DATA      __bss
# Symbols:
# Address       Size        File  Name
0x100001000     0x00000300  [  1] _main
0x100001300     0x00000500  [  2] __ZN6render6Shader7compileEv
0x100004000     0x00000400  [  2] _g_vertex_pool
)";
    auto parsed = parse_map_content(map);
    assert(parsed.format == MapFormat::AppleLd64);
    assert(parsed.symbols.size() == 3);
    auto rep = analyze_parsed_map(parsed, "demo.map");
    assert(rep.total_size == 0x300 + 0x500 + 0x400);
    assert(rep.by_namespace[0].key == "render" || rep.by_namespace[0].key == "global");
}

static void test_diff_engine() {
    const std::string base = R"(
Linker script and memory map
 .text.a 0x08000100 0x100 app.o
 .text.b 0x08000200 0x200 app.o
)";
    const std::string cand = R"(
Linker script and memory map
 .text.a 0x08000100 0x180 app.o
 .text.c 0x08000300 0x400 app.o
)";
    auto r1 = analyze_content(base, "base.map");
    auto r2 = analyze_content(cand, "cand.map");
    auto d = diff_reports(r1, r2);
    assert(d.added_count == 1);
    assert(d.removed_count == 1);
    assert(d.changed_count == 1);
    assert(d.delta_total == (0x180 + 0x400) - (0x100 + 0x200));
    std::string md = diff_to_markdown(d);
    assert(md.find("Top Regressions") != std::string::npos);
    assert(md.find("Top Savings") != std::string::npos);
}

int main() {
    test_demangle_and_classify();
    test_gnu_ld_parser_and_regions();
    test_apple_ld64_parser();
    test_diff_engine();
    std::cout << "All maplens tests passed!\n";
    return 0;
}
