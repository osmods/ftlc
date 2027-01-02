// The object files of other compilers, .o and .a. Read by the driver (names) and the link (all of it).
#pragma once

namespace Ftl::Ftlx {

// Calls fn(name, body[, header]) for the members of an archive; for its tables of names too if fn takes the header, as
// they are.
template <class F>
void members(StringView d, F&& fn) {
    StringView long_names;
    for (usize at = 8; at + 60 <= d.size();) {
        const StringView head = d.substr(at, 60), name = head.substr(0, 16);
        const usize size = std::strtoull(String(head.substr(48, 10)).c_str(), nullptr, 10);
        const StringView body = d.substr(at + 60, min(size, d.size() - at - 60));
        const bool table = name.starts_with("/ ") || name.starts_with("// ") || name.starts_with("/SYM64/");
        if (name.starts_with("// ")) long_names = body;
        const usize off =
            name[0] == '/' && !table ? std::strtoull(String(name.substr(1)).c_str(), nullptr, 10) : ~usize{0};
        const StringView m = off < long_names.size() ? long_names.substr(off) : name;
        if constexpr (requires { fn(m, body, head); }) fn(m.substr(0, m.find('/')), body, head);
        else if (!table) fn(m.substr(0, m.find('/')), body);
        if (size >= d.size() - at - 60) break;
        at += 60 + size + (size & 1);
    }
}

struct Elf {
    enum : u32 {
        Progbits = 1,
        Symtab = 2,
        Rela = 4,
        Note = 7,
        Nobits = 8,
        Rel = 9,
        InitArray = 14,
        FiniArray = 15,
        PreinitArray = 16,
        Group = 17,
        SymtabShndx = 18
    };
    enum : u64 { Write = 1, Alloc = 2, Exec = 4, Tls = 0x400, Retain = 0x200000, Exclude = 0x80000000 };
    enum : u32 { Undefined = 0, Absolute = 0xfff1, Common = 0xfff2 };
    enum : u8 { Local = 0, Global = 1, Weak = 2, Object = 1, Func = 2, SectionSym = 3, TlsSym = 6, Ifunc = 10 };
    struct Section {
        u32 name, type;
        u64 flags, addr, off, size;
        u32 link, info;
        u64 align, entsize;
    };
    struct Symbol {
        StringView name;
        u8 bind, type, hidden;
        u32 section;
        u64 value, size;
    };
    struct Reloc {
        u64 at;
        u32 type, symbol;
        i64 addend;
    };
    static_assert(sizeof(Section) == 64 && sizeof(Reloc) == 24);

    const String& path;
    StringView d;
    Vec<Section> sections;
    Vec<Symbol> symbols;
    StringView names;

    explicit Elf(const ForeignObject& o) : path(o.path), d(o.bytes) {
        if (d.starts_with("BC\xC0\xDE")) bad("it is LLVM bitcode, without machine code: compile it without -flto");
        if (d.size() < 64
            || !d.starts_with("\x7f"
                              "ELF\x02\x01")
            || get_le<u16>(d, 16) != 1 || get_le<u16>(d, 18) != elf_machine)
            bad(arm64 ? "not an ARM64 ELF object file" : "not an x86-64 ELF object file");
        const u64 table = get_le<u64>(d, 40);
        if (table > d.size() || d.size() - table < 64 || get_le<u16>(d, 58) != 64) bad("damaged section headers");
        Section first;
        std::memcpy(&first, d.data() + table, 64);
        u64 n = get_le<u16>(d, 60), strs = get_le<u16>(d, 62);
        if (!n) n = first.size;
        if (strs == 0xffff) strs = first.link;
        if (n > (d.size() - table) / 64 || strs >= n) bad("damaged section headers");
        sections.resize(n);
        std::memcpy(sections.data(), d.data() + table, n * 64);
        for (const Section& s : sections)
            if (s.type != Nobits && (s.off > d.size() || s.size > d.size() - s.off)) bad("damaged section headers");
        names = bytes(sections[strs]);
        StringView wide;
        for (const Section& s : sections)
            if (s.type == SymtabShndx) wide = bytes(s);
        for (const Section& s : sections) {
            if (s.type != Symtab) continue;
            if (s.link >= n) bad("damaged symbol table");
            const StringView t = bytes(s), text = bytes(sections[s.link]);
            symbols.reserve(t.size() / 24);
            for (usize at = 0; at + 24 <= t.size(); at += 24) {
                u32 section = get_le<u16>(t, at + 6);
                if (section == 0xffff) {
                    if (at / 6 + 4 > wide.size()) bad("damaged symbol table");
                    section = get_le<u32>(wide, at / 6);
                } else if (section >= 0xff00 && section != Absolute && section != Common) {
                    bad("a symbol in a kind of section FTLC doesn't know");
                }
                if (section != Absolute && section != Common && section >= n) bad("damaged symbol table");
                const u8 info = u8(t[at + 4]);
                symbols.push_back({string(text, get_le<u32>(t, at)), u8(info >> 4), u8(info & 15),
                    u8((t[at + 5] & 3) == 1 || (t[at + 5] & 3) == 2), section, get_le<u64>(t, at + 8),
                    get_le<u64>(t, at + 16)});
                if (symbols.back().bind == 10)
                    symbols.back().bind = Weak;  // (STB_GNU_UNIQUE: every file may have it, and one stays)
                if (symbols.back().name == "main" && section && !dyn.shared)
                    symbols.back().name = "_ftlx_main";  // (the program's own main calls it: link_main)
                if (symbols.back().name.contains('#'))
                    symbols.back().name = *new String(object_name(symbols.back().name, '#', '@'));
                if (o.number >= 0 && symbols.back().bind == Local && symbols.back().type == Func)
                    if (String own = object_own_name(symbols.back().name, usize(o.number)); own != symbols.back().name)
                        symbols.back().name = *new String(std::move(own)), symbols.back().bind = Global,
                        symbols.back().hidden = 1;
                if (symbols.back().name == "__gnu_lto_slim")
                    bad("it has no machine code: compile it without -flto or with -ffat-lto-objects");
            }
        }
    }
    [[noreturn]] void bad(const String& why) const { fatal("'%s': %s", path.c_str(), why.c_str()); }
    StringView bytes(const Section& s) const { return s.type == Nobits ? StringView() : d.substr(s.off, s.size); }
    StringView string(StringView table, u64 at) const {
        if (at >= table.size()) {
            if (!at) return {};
            bad("damaged string table");
        }
        const StringView t = table.substr(at);
        const usize end = t.find('\0');
        if (end == StringView::npos) bad("damaged string table");
        return t.substr(0, end);
    }
    StringView name(const Section& s) const { return string(names, s.name); }
    // What ftlc says of a file it made; empty: another compiler's.
    StringView info() const {
        for (const Section& s : sections)
            if (s.flags & Exclude && name(s) == object_info) return bytes(s);
        return {};
    }
};

inline bool is_foreign_object(StringView o) {
    return o.starts_with("BC\xC0\xDE")
        || (o.size() >= 64
            && o.starts_with("\x7f"
                             "ELF")
            && get_le<u16>(o, 16) == 1
            && !o.substr(o.size() - min<usize>(o.size(), 256)).contains(StringView("\0.ftlc.tu\0", 10)));
}

// An archive that only names its files, as large projects make them for themselves.
inline bool read_thin(const String& path, StringView d, Vec<ForeignObject>& to) {
    StringView long_names;
    const String dir = path.substr(0, path.rfind('/') + 1);
    const usize before = to.size();
    for (usize at = 8; at + 60 <= d.size(); at += 60) {
        const StringView name = d.substr(at, 16);
        if (name.starts_with("/ ") || name.starts_with("// ") || name.starts_with("/SYM64/")) {
            const usize size = std::strtoull(String(d.substr(at + 48, 10)).c_str(), nullptr, 10);
            if (size > d.size() - at - 60) fatal("'%s': damaged archive", path.c_str());
            if (name.starts_with("// ")) long_names = d.substr(at + 60, size);
            at += size + (size & 1);
            continue;
        }
        const usize off = name[0] == '/' ? std::strtoull(String(name.substr(1)).c_str(), nullptr, 10) : ~usize{0};
        const StringView m = off < long_names.size() ? long_names.substr(off) : name;
        String file(m.substr(0, m.find(off < long_names.size() ? "/\n" : "/"))), bytes;
        if (!file.starts_with('/')) file = dir + file;
        if (!read_regular_file(file, bytes)) fatal("'%s': cannot read its member '%s'", path.c_str(), file.c_str());
        if (!is_foreign_object(bytes)) {
            if (to.size() == before) return false;
            fatal("'%s' has members made by ftlc and by another compiler: put them in two archives", path.c_str());
        }
        to.push_back({file, *new String(std::move(bytes)), true});
    }
    return to.size() > before;
}

inline bool read_mach_objects(const String& path, StringView whole, Vec<ForeignObject>& to);  // macho_object.h

// Reads a .o file or an archive of another compiler; false: it is none.
inline bool read_foreign(const String& path, Vec<ForeignObject>& to) {
    String data;
    if (!read_regular_file(path, data)) return false;
    if (apple) return read_mach_objects(path, data, to);
    if (data.starts_with("!<thin>\n")) return read_thin(path, data, to);
    const bool archive = data.starts_with("!<arch>\n");
    if (!archive && !is_foreign_object(data)) return false;
    const StringView d = *new String(std::move(data));  // (the objects point into it until the program ends)
    if (!archive) return to.push_back({path, d, false}), true;
    const usize before = to.size();
    bool own = false;
    members(d, [&](StringView name, StringView body) {
        if (is_foreign_object(body)) to.push_back({path + "(" + String(name) + ")", body, true});
        else if (body.starts_with("\x7f" "ELF") || body.starts_with(object_magic)) own = true;
    });
    if (own && to.size() > before)
        fatal("'%s' has members made by ftlc and by another compiler: put them in two archives", path.c_str());
    return to.size() > before;
}

}
