// Reading Windows' DLLs: their names.

void read_dll(const String& path) {
    String f;
    if (!Ftl::read_regular_file(path, f)) Ftl::fatal("cannot read '%s'", path.c_str());
    auto bad = [&](const char* why) { Ftl::fatal("'%s': %s", path.c_str(), why); };
    auto word = [&](u64 at) { return at + 4 <= f.size() ? Ftl::get_le<u32>(f, at) : (bad("it ends too early"), 0u); };
    const u64 pe = f.size() >= 64 && f.starts_with("MZ") ? word(60) : 0;
    if (!pe || word(pe) != 0x4550 || (word(pe + 4) & 0xFFFF) != 0x8664 || (word(pe + 24) & 0xFFFF) != 0x20b)
        bad("not a DLL for Windows x64");
    const u32 sections = word(pe + 4) >> 16, table = u32(pe) + 24 + (word(pe + 20) & 0xFFFF);
    auto place = [&](u32 rva) -> u64 {
        for (u32 k = 0; k < sections; ++k) {
            const u64 s = table + 40 * u64{k};
            if (rva >= word(s + 12) && rva - word(s + 12) < word(s + 16)) return rva - word(s + 12) + word(s + 20);
        }
        return bad("damaged export table"), 0;
    };
    Ftl::Ftlx::Library lib;
    lib.path = path, lib.soname = path.substr(path.find_last_of("/\\") + 1);
    if (const u32 rva = word(pe + 24 + 112)) {
        const u64 d = place(rva);
        const u32 n = word(d + 24);
        const u64 names = n ? place(word(d + 32)) : 0;
        for (u32 k = 0; k < n; ++k) lib.defines[String(f.c_str() + place(word(names + 4 * u64{k})))] = "";
    }
    Ftl::Ftlx::dyn.libs.push_back(std::move(lib));
}
