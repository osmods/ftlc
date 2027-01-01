// What x86-64's relocations say.
void ForeignLink::jump_through(Target word) {
    const u64 at = text.size();
    text.insert(text.end(), {0xFF, 0x25, 0, 0, 0, 0});
    fix({Target::Text, 0, at + 2}, Fix::Pc32, word, -4);
}

// A program knows where its thread-locals are: in place of the ABI's sequence for any module ("general dynamic", 16
// bytes)
//   66 48 8d 3d REL32  data16 lea SLOT(%rip), %rdi;  66 66 48 e8 REL32  data16 data16 rex.W call __tls_get_addr
// stands then, as with other linkers ("local exec"),
//   64 48 8b 04 25 0  mov %fs:0, %rax;  48 8d 80 OFFSET32  lea OFFSET(%rax), %rax
// ftlc's code has other bytes where the call must stay: a thread's first one runs constructors (__ftl_x_tls_block
// in rt/dl.c).
static bool direct_tls(Vec<u8>& code, u64 at, u64 left) {
    static constexpr u8 lea[] = {0x66, 0x48, 0x8D, 0x3D}, call[] = {0x66, 0x66, 0x48, 0xE8};
    static constexpr u8 direct[] = {0x64, 0x48, 0x8B, 0x04, 0x25, 0, 0, 0, 0, 0x48, 0x8D, 0x80};
    if (at < 4 || left < 12 || std::memcmp(&code[at - 4], lea, 4) || std::memcmp(&code[at + 4], call, 4)) return false;
    std::memcpy(&code[at - 4], direct, sizeof direct);
    return true;
}

u32 ForeignLink::reloc_bytes(u32 type) {
    return type == 1 || type == 17 || type == 18 || type == 24 ? 8 : type >= 12 && type <= 15 ? 1 : 4;
}
void ForeignLink::Use::fill() {
    auto far = [&](i32 g) { fix(Fix::Pc32, {Target::Data, g, 0}, r.addend); };  // it has the distance to a word
    switch (r.type) {
        case 1: word(); break;                                   // 64
        case 2: direct(Fix::Pc32); break;                        // PC32
        case 4: direct(Fix::Pc32, true); break;                  // PLT32
        case 24: direct(Fix::Pc64); break;                       // PC64
        case 10: direct(Fix::Abs32); break;                      // 32
        case 11: direct(Fix::Abs32S); break;                     // 32S
        case 9: case 41: case 42: far(l.got_of(n, t)); break;    // GOTPCREL, GOTPCRELX, REX_GOTPCRELX
        case 19:                                                 // TLSGD
            is_tls();
            if (local_exec() && direct_tls(l.text, at.at, left)) {
                at.at += 8, made_from = made_to = r.at + 8;
                fix(Fix::TpOff32, t, 0);
                break;
            }
            far(module_pair());
            break;
        case 20:                                                 // TLSLD
            if (l.own_pair < 0) l.own_pair = l.words(".got.tls", 2), l.own_module(l.own_pair, l.any_tls());
            far(l.own_pair);
            break;
        case 21: is_tls(), fix(Fix::DtpOff32); break;            // DTPOFF32
        case 17: is_tls(), fix(Fix::DtpOff64); break;            // DTPOFF64
        case 22: far(offset_word()); break;                      // GOTTPOFF
        case 23:                                                 // TPOFF32
            own_tls("a thread-local variable of a library, or in one: compile it with -fPIC");
            fix(Fix::TpOff32);
            break;
        default: no("FTLC doesn't know this kind");
    }
}
