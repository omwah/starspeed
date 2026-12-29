#include "dos16/formats/exe.h"

#include "core/words.h"
#include "dos16/formats/packed.h"

#include <algorithm>
#include <cstring>

namespace starspeed::formats {

using core::byte_vector;
using core::byte_view;
using core::errc;
using core::fail;
using core::peek_u16;

namespace {

bool is_lzexe(byte_view f) {
    return f.size() > 0x20 && f[0] == 'M' && f[1] == 'Z' && std::memcmp(&f[0x1C], "LZ91", 4) == 0;
}

/// LZEXE keeps the real header (IP, CS, SP, SS) at the start of its
/// decompressor, and the original relocations after the decompressor as byte
/// deltas: a zero byte escapes to a word (0 = skip 0xFFF paragraphs, 1 = end).
core::result<exe_image> unpack_lzexe(byte_view file) {
    exe_image img;
    img.lzexe = true;
    const std::size_t header = std::size_t{peek_u16(file, 8)} * 16;
    const std::size_t stub = header + std::size_t{peek_u16(file, 0x16)} * 16;
    if (stub + 8 > file.size())
        return fail(errc::bad_format, core::tr("exe.exe_lzexe_header_truncated"));
    img.ip = peek_u16(file, stub);
    img.cs = peek_u16(file, stub + 2);
    img.sp = peek_u16(file, stub + 4);
    img.ss = peek_u16(file, stub + 6);
    img.header_bytes = header;

    auto module = lzexe_decompress(file.subspan(header, stub - header));
    if (!module)
        return std::unexpected(module.error());
    img.module = std::move(*module);

    std::size_t q = stub + 0x158;
    std::uint32_t seg = 0, off = 0;
    for (;;) {
        if (q >= file.size())
            return fail(errc::bad_format, core::tr("exe.exe_lzexe_relocations_truncated"));
        std::uint32_t step = file[q++];
        if (step == 0) {
            if (q + 2 > file.size())
                return fail(errc::bad_format, core::tr("exe.exe_lzexe_relocations_truncated"));
            step = peek_u16(file, q);
            q += 2;
            if (step == 0) {
                seg += 0xFFF;
                continue;
            }
            if (step == 1)
                break;
        }
        off += step;
        seg += off >> 4;
        off &= 0xF;
        img.relocations.emplace_back(static_cast<std::uint16_t>(seg),
                                     static_cast<std::uint16_t>(off));
    }
    // LZEXE does not keep the original minimum allocation: cover the stack.
    const std::int64_t need =
        std::int64_t{img.ss} * 16 + img.sp - static_cast<std::int64_t>(img.module.size());
    img.min_alloc = static_cast<std::uint16_t>(std::max<std::int64_t>(0, (need + 15) / 16));
    return img;
}

} // namespace

core::result<exe_image> parse_exe(byte_view file) {
    if (file.size() < 0x20 || file[0] != 'M' || file[1] != 'Z') {
        return fail(errc::bad_format, core::tr("exe.exe_not_dos_program"));
    }
    if (is_lzexe(file))
        return unpack_lzexe(file);

    exe_image img;
    const std::size_t header = std::size_t{peek_u16(file, 8)} * 16;
    const std::size_t last = peek_u16(file, 2), pages = peek_u16(file, 4);
    const std::size_t end = pages * 512 - (last ? 512 - last : 0);
    if (end > file.size() || header > end)
        return fail(errc::bad_format, core::tr("exe.exe_bad_header"));
    img.header_bytes = header;
    img.module.assign(file.begin() + static_cast<std::ptrdiff_t>(header),
                      file.begin() + static_cast<std::ptrdiff_t>(end));
    const std::size_t table = peek_u16(file, 0x18);
    const std::size_t count = peek_u16(file, 6);
    if (table + 4 * count > file.size())
        return fail(errc::bad_format, core::tr("exe.exe_relocation_table_truncated"));
    for (std::size_t i = 0; i < count; ++i) {
        img.relocations.emplace_back(peek_u16(file, table + 4 * i + 2),
                                     peek_u16(file, table + 4 * i));
    }
    img.ss = peek_u16(file, 0x0E);
    img.sp = peek_u16(file, 0x10);
    img.ip = peek_u16(file, 0x14);
    img.cs = peek_u16(file, 0x16);
    img.min_alloc = peek_u16(file, 0x0A);
    return img;
}

core::result<std::vector<overlay_record>> read_overlay_table(const exe_image& exe) {
    const std::size_t base = std::size_t{exe.cs} * 16;
    if (base + 0xC2C > exe.module.size())
        return fail(errc::not_found, core::tr("exe.exe_no_overlay_manager"));
    const std::size_t count = peek_u16(exe.module, base + 0xC24);
    if (count > 1024 || base + 0xC2C + 16 * count > exe.module.size()) {
        return fail(errc::bad_format, core::tr("exe.exe_overlay_table_implausible"));
    }
    std::vector<overlay_record> out;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t e = base + 0xC2C + 16 * i;
        out.push_back({peek_u16(exe.module, e), peek_u16(exe.module, e + 4),
                       peek_u16(exe.module, e + 6), peek_u16(exe.module, e + 8),
                       peek_u16(exe.module, e + 10)});
    }
    return out;
}

core::result<byte_view> overlay_code(byte_view ovl_file, const overlay_record& r) {
    const std::size_t at = r.code_offset();
    if (at > ovl_file.size())
        return fail(errc::bad_format, core::tr("exe.ovl_overlay_record_outside_file"));
    // The last record's padding may run past the end of the file.
    return ovl_file.subspan(at, std::min<std::size_t>(r.paragraphs * 16u, ovl_file.size() - at));
}

byte_view program_image::data(std::uint16_t offset, std::size_t length) const {
    const std::size_t at = std::size_t{dgroup} * 16 + offset;
    if (at > bytes.size() || length > bytes.size() - at)
        return {};
    return byte_view(bytes).subspan(at, length);
}

byte_view program_image::far_data(std::uint16_t segment, std::uint16_t offset,
                                  std::size_t length) const {
    const std::size_t at = std::size_t{segment} * 16 + offset;
    if (at > bytes.size() || length > bytes.size() - at)
        return {};
    return byte_view(bytes).subspan(at, length);
}

std::string_view program_image::cstring(std::uint16_t offset) const {
    const std::size_t at = std::size_t{dgroup} * 16 + offset;
    if (at >= bytes.size())
        return {};
    const char* p = reinterpret_cast<const char*>(bytes.data()) + at;
    return std::string_view(p, strnlen(p, bytes.size() - at));
}

core::result<program_image> build_program_image(byte_view file) {
    auto exe = parse_exe(file);
    if (!exe)
        return std::unexpected(exe.error());
    program_image prog;
    prog.bytes = exe->module;
    if (auto table = read_overlay_table(*exe))
        prog.overlays = std::move(*table);

    // Lightspeed's remaining code and DGROUP are a block appended to the EXE
    // after the load module; place it where its segment says it runs.
    const overlay_record* appended = nullptr;
    for (const auto& r : prog.overlays) {
        if (r.flags & overlay_in_exe_tail)
            appended = &r;
    }
    const std::size_t module_end = exe->header_bytes + exe->module.size();
    if (appended) {
        if (exe->lzexe)
            return fail(errc::unsupported, core::tr("exe.exe_appended_block_packed_program"));
        if (module_end > file.size())
            return fail(errc::bad_format, core::tr("exe.exe_appended_block_missing"));
        const std::int64_t start = static_cast<std::int64_t>(module_end) +
                                   std::int64_t{appended->segment} * 16 -
                                   static_cast<std::int64_t>(appended->code_offset());
        if (start < 0)
            return fail(errc::bad_format, core::tr("exe.exe_appended_block_placement_invalid"));
        const std::size_t size = file.size() - module_end;
        if (prog.bytes.size() < static_cast<std::size_t>(start) + size) {
            prog.bytes.resize(static_cast<std::size_t>(start) + size);
        }
        std::copy(file.begin() + static_cast<std::ptrdiff_t>(module_end), file.end(),
                  prog.bytes.begin() + start);
    }

    // The default data segment begins 8 bytes before the C runtime's banner.
    static constexpr std::string_view banner = "MS Run-Time Library";
    const std::string_view all(reinterpret_cast<const char*>(prog.bytes.data()), prog.bytes.size());
    const auto at = all.find(banner);
    if (at == std::string_view::npos || at < 8)
        return fail(errc::not_found, core::tr("exe.exe_no_c_runtime_data"));
    prog.dgroup = static_cast<std::uint16_t>((at - 8) / 16);
    return prog;
}

} // namespace starspeed::formats
