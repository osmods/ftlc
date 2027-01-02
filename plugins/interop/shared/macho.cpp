#pragma once
// macOS: what the loader gets from us (src/os/macos/macho.cpp writes it).
#include "interop/shared/lower.cpp"

namespace Ftl::Backend {
using IR::ext;

[[maybe_unused]] static void mach_plan(const IR::Module& m, Plugin::MachImage& x) {
    u64 frames = ext(m).foreign.frames.size();
    for (i32 g : ext(m).frames) frames += m.globals[g].size - 8;
    x.sections = {{"__thread_vars", x.Data, 0x13}, {"__mod_init_func", x.Constant, 9}, {"__eh_frame", x.Text, 0x6800000b, frames}};
    x.platform = Ftlx::dyn.platform, x.oldest = Ftlx::dyn.oldest, x.sdk = Ftlx::dyn.sdk;
    if (Ftlx::dyn.shared) x.type = Ftlx::dyn.bundle ? x.Bundle : x.Library;
    if (Ftlx::dyn.shared) x.name = Ftlx::dyn.soname, x.version = Ftlx::dyn.version, x.compatible = Ftlx::dyn.compatible;
    for (const Ftlx::Library& l : Ftlx::dyn.libs)
        if (!l.of_the_system && !l.object) x.libraries.push_back({l.soname});
    for (StringView p : split(Ftlx::dyn.runpath, ':'))
        if (!p.empty()) x.run_paths.push_back(String(p));
}

[[maybe_unused]] static u32 mach_section(const IR::Module& m, i32 global) {
    if (auto it = ext(m).foreign.sections.find(global); it != ext(m).foreign.sections.end()) return it->second;
    return any_of(ext(m).descriptors, [&](const auto& s) { return s.second == global; }) ? Ftlx::ThreadVars : 0;
}

// The library a symbol comes from, as its number.
[[maybe_unused]] static int mach_library(StringView symbol, bool own) {
    int k = 0;
    const Ftlx::Library* system = nullptr;
    for (const Ftlx::Library& l : Ftlx::dyn.libs) {
        if (l.object) continue;
        if (l.of_the_system) system = &l;
        else if (l.defines.contains(String(symbol))) return k;
        else ++k;
    }
    if (own) return Plugin::MachImage::Self;
    if (symbol == "_tlv_bootstrap" || (system && system->defines.contains(String(symbol)))) return Plugin::MachImage::System;
    return Ftlx::dyn.shared ? Plugin::MachImage::Any : Plugin::MachImage::System;
}

// The table of PluginParser::gnu_frame_table once more, with distances instead of addresses, as nothing in __TEXT can be
// relocated. The personality routine is found through the word for it in the first one, which the loader fills in.
[[maybe_unused]] static void mach_unwind(const IR::Module& m, Plugin::MachImage& x) {
    enum : u8 { Distance = 0x1c, DistanceOfAddress = 0x9c };
    u64 to = x.sections[Ftlx::FrameTable - 1].at;
    for (i32 g : ext(m).frames) {
        const u64 from = (*x.at)[g], size = m.globals[g].size - 8;  // (without the word that ends it)
        std::memcpy(x.bytes(to), x.bytes(from), size);
        auto distance = [&](u64 k, u64 address) {
            const u64 v = address - (to + 8 * k);
            std::memcpy(x.bytes(to + 8 * k), &v, 8);
        };
        auto word = [&](u64 k) {
            u64 v;
            return std::memcpy(&v, x.bytes(from + 8 * k), 8), v;
        };
        *x.bytes(to + 23) = DistanceOfAddress, *x.bytes(to + 32) = *x.bytes(to + 33) = Distance;
        distance(3, from + 24);
        for (u64 k = 6; 8 * k < size; k += 6) {
            distance(k + 1, word(k + 1));
            if (const u64 lsda = word(k + 4)) distance(k + 4, lsda + 7);  // (gnu_lsda)
        }
        to += size;
    }
    if (const Vec<u8>& more = ext(m).foreign.frames; !more.empty()) std::memcpy(x.bytes(to), more.data(), more.size());
    foreign_fixes(m, {0, x.text, 0, x.tls_start, to, *x.at, nullptr}, x.bytes);
}

[[maybe_unused]] static void mach_fill(const IR::Module& m, Plugin::MachImage& x) {
    using Slot = Ftlx::Slot;
    mach_unwind(m, x);
    const auto& at = *x.at;
    UnorderedSet<String> defined;
    for (const auto& e : ext(m).var_exports) defined.insert(e.first);
    for (const auto& e : ext(m).exports) defined.insert(e.first);
    for (const auto& e : ext(m).foreign.vars) defined.insert(e.name);
    for (const Slot& s : ext(m).slots) {
        if (!(*x.live)[s.global]) continue;
        const u64 place = at[s.global] + s.offset;
        if (s.kind == Slot::TlsOffset) {
            const u64 v = at[s.own] - x.tls_start;
            std::memcpy(x.bytes(place), &v, 8);
        } else if (s.kind == Slot::Address || s.kind == Slot::Jump) {
            const bool own = defined.contains(s.symbol);
            x.binds.push_back({place, "_" + s.symbol, s.addend, mach_library(s.symbol, own), s.optional,
                own ? ext(m).weak.contains(s.symbol)
                    : any_of(Ftlx::dyn.libs, [&](const Ftlx::Library& l) { return l.weak.contains(s.symbol); })});
        } else fatal("internal: a slot of kind %d on macOS", int(s.kind));
        // (a thread-local's first value: written by each thread from the image, which the loader has filled in)
    }
    for (const auto& [name, k] : ext(m).exports)
        if (const IR::Function* f = ext(m).fns[k]; f && f->text_pos >= 0)
            x.exports.push_back({"_" + name, x.text + u64(f->text_pos), false, ext(m).weak.contains(name)});
    for (const auto& [name, g] : ext(m).var_exports) {
        const bool tls = m.globals[g].tls;
        x.exports.push_back({"_" + name, at[tls ? ext(m).descriptors.find(g)->second : g], tls, ext(m).weak.contains(name)});
    }
    for (const auto& v : ext(m).foreign.vars)
        x.exports.push_back({"_" + v.name, at[v.global] + v.at, mach_section(m, v.global) == Ftlx::ThreadVars, ext(m).weak.contains(v.name)});
}
}
