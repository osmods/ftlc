// The encoding of real .o files, read by the driver (names) and the code generator (all of it).
#pragma once

namespace Ftl::Ftlx {

struct ObjectOut {
    String s = String(object_magic);
    void num(u64 v) {  // 7 bits per byte
        for (; v >= 128; v >>= 7) s += char(v | 128);
        s += char(v);
    }
    void sig(i64 v) { num(u64(v) << 1 ^ u64(v >> 63)); }
    void text(StringView t) { num(t.size()), s += t; }
    void bytes(const Vec<u8>& b) { text({reinterpret_cast<const char*>(b.data()), b.size()}); }
};

inline void (*object_bad)(const String& why) = nullptr;  // set where something else than an error can be done about it
struct ObjectIn {
    StringView s;
    const String& path;
    explicit ObjectIn(const Object& o) : s(StringView(o.bytes).substr(object_magic.size())), path(o.path) {}
    [[noreturn]] void bad(int at = __builtin_LINE()) const {
        if (object_bad) object_bad(path + ": damaged object file (line " + std::to_string(at) + ")");
        fatal("'%s': damaged object file (line %d)", path.c_str(), at);
    }
    u64 num() {
        u64 v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (s.empty()) bad();
            u8 b = u8(s[0]);
            s.remove_prefix(1);
            v |= u64(b & 127) << shift;
            if (b < 128) return v;
        }
        bad();
    }
    i64 sig() {
        u64 v = num();
        return i64(v >> 1) ^ -i64(v & 1);
    }
    usize count() {  // (each thing counted takes a byte at least)
        u64 n = num();
        if (n > s.size()) bad();
        return usize(n);
    }
    StringView text() {
        usize n = count();
        StringView t = s.substr(0, n);
        s.remove_prefix(n);
        return t;
    }
    Vec<u8> bytes() {
        StringView t = text();
        return {t.begin(), t.end()};
    }
};

// Section .ftlc.object of a .o file by ftlc: what its link checks. (Other linkers leave it out.)
constexpr StringView object_info = ".ftlc.object";
struct ObjectHead {
    String version;
    Vec<String> inside;
    u64 isa = 0;
    bool cxx = false, system = false;  // (system: compiled with --libc=system)
    int opt_level = 0;
    void write(ObjectOut& o) const {
        o.text(version), o.num(isa), o.num(cxx | system << 1), o.num(u64(opt_level));
        o.num(inside.size());
        for (const String& n : inside) o.text(n);
    }
    void read(ObjectIn& in) {
        version = in.text(), isa = in.num();
        const u64 kind = in.num();
        cxx = kind & 1, system = kind & 2, opt_level = int(in.num());
        for (usize k = in.count(); k; --k) inside.emplace_back(in.text());
    }
};

// A name only ftlc has ends in @ and its version (form_suffix in classes/tables.cpp). In a .o file # stands for the @,
// which ld reads as a symbol's version.
inline String object_name(StringView n, char from, char to) {
    String r(n);
    if (const usize at = n.rfind(from); at != StringView::npos && n.substr(at + 1).starts_with(ftlc_public_version))
        r[at] = to;
    return r;
}

// Each file has one of these: the link gives them numbers.
inline String object_own_name(StringView name, usize number) {
    const char* n = name == "__ftl_x_std_init" ? "_ftlx_std_" : name == "__ftl_x_tls_init" ? "_ftlx_tls_init_"
                  : name == "__ftl_x_tls_fini" ? "_ftlx_tls_fini_" : name == "_ftlx_init" ? "_ftlx_init_" : nullptr;
    return n ? n + std::to_string(number) : String(name);
}

}
