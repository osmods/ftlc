// ftlc-ext: what earlier layers ask -stdlib=libstdc++ (ftlx/stdcxx), if it isn't built: members of Parser.
    static bool ftlx_leaves(const Func*) { return false; }
    static bool ftlx_gnu_frame_table() { return false; }
    static Func* ftlx_gnu_entry(Func* f, usize) { return f; }
    static Func* ftlx_gnu_entry_common() { return nullptr; }
