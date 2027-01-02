// What ARM64's relocations say.
void ForeignLink::jump_through(Target word) {
    const u64 at = text.size();
    static constexpr u32 jump[] = {0x90000010, 0xF9400211, 0x91000210, 0xD61F0220};
    write(jump);  // adrp x16, WORD; ldr x17, [x16, WORD]; add x16, x16, WORD; br x17
    fix({Target::Text, 0, at}, Fix::Page21, word, 0);
    fix({Target::Text, 0, at + 4}, Fix::Low12, word, 0);
    fix({Target::Text, 0, at + 8}, Fix::Low12, word, 0);
}

// A program knows where its thread-locals are: in place of the ABI's sequence for any module ("general dynamic")
//   adrp x0, SLOT; add x0, x0, SLOT; bl __tls_get_addr; nop
// stands then
//   movz x0, OFFSET, lsl 16; movk x0, OFFSET; mrs x1, tpidr_el0; add x0, x1, x0
// ftlc's code has no nop where the call must stay: a thread's first one runs constructors (__ftl_x_tls_block in
// rt/dl.c).
static bool direct_tls(Vec<u8>& code, u64 at, u64 left) {
    static constexpr u32 call[] = {0x90000000, 0x91000000, 0x94000000, 0xD503201F},
                         direct[] = {0xD2A00000, 0xF2800000, 0xD53BD041, 0x8B000020};
    if (left < sizeof call || std::memcmp(&code[at], call, sizeof call)) return false;
    std::memcpy(&code[at], direct, sizeof direct);
    return true;
}

u32 ForeignLink::reloc_bytes(u32 type) { return type == 257 || type == 260 || type == 1029 ? 8 : type == 259 || type == 262 ? 2 : 4; }
void ForeignLink::Use::fill() {
    // The instruction at this place is another now.
    auto becomes = [&](u32 w) { std::memcpy(&l.text[at.at], &w, 4); };
    auto through = [&](i32 g, bool page) { fix(page ? Fix::Page21 : Fix::Low12, {Target::Data, g, 0}, r.addend); };
    static constexpr const char* outside = "a thread-local variable of a library, or in one: compile it with -fPIC";
    const bool code = at.kind == Target::Text;
    if (!code && r.type > 262 && r.type != 314 && r.type != 315 && r.type != 1029) no("in data");
    switch (r.type) {
        case 257: word(); break;                                  // ABS64
        case 258: direct(Fix::Abs32); break;                      // ABS32
        case 260: direct(Fix::Pc64); break;                       // PREL64
        case 261: direct(Fix::Pc32); break;                       // PREL32
        case 314: direct(Fix::Pc32, true); break;                 // PLT32
        case 273: direct(Fix::Imm19); break;                      // LD_PREL_LO19
        case 274: direct(Fix::Adr21); break;                      // ADR_PREL_LO21
        case 275: case 276: direct(Fix::Page21); break;           // ADR_PREL_PG_HI21, _NC
        case 277: case 278: case 284: case 285: case 286: case 299:  // ADD_ABS_LO12_NC, LDST8 to LDST128
            direct(Fix::Low12);
            break;
        case 279: direct(Fix::Imm14, true); break;                // TSTBR14
        case 280: direct(Fix::Imm19, true); break;                // CONDBR19
        case 282: case 283: direct(Fix::Call26, true); break;     // JUMP26, CALL26
        case 311: case 312: through(l.got_of(n, t), r.type == 311); break;  // ADR_GOT_PAGE, LD64_GOT_LO12_NC
        case 315: fix(Fix::Pc32, {Target::Data, l.got_of(n, t), 0}, r.addend); break;  // GOTPCREL32
        case 1029: is_tls(), fix(Fix::DtpOff64); break;           // TLS_DTPREL64
        case 313: {  // LD64_GOTPAGE_LO15: from the start of one table's page
            const i32 g = l.small_got();
            const u32 offset = l.small_got_of(n, t);
            fix(Fix::Low15, {Target::Data, g, offset}, 0);
            break;
        }
        case 513: case 514:                                       // TLSGD_ADR_PAGE21, TLSGD_ADD_LO12_NC
            is_tls();
            if (r.type == 513 && local_exec() && direct_tls(l.text, at.at, left)) {
                made_from = r.at + 4, made_to = r.at + 8;
                fix(Fix::TpHigh16, t, 0), at.at += 4, fix(Fix::TpLow16, t, 0);
                break;
            }
            through(module_pair(), r.type == 513);
            break;
        case 541:
        case 542: through(offset_word(), r.type == 541); break;  // TLSIE_ADR_GOTTPREL_PAGE21, _LD64_..._LO12_NC
        case 545: own_tls(outside), fix(Fix::TpHigh16); break;    // TLSLE_MOVW_TPREL_G1
        case 548: own_tls(outside), fix(Fix::TpLow16); break;     // TLSLE_MOVW_TPREL_G0_NC
        case 549: own_tls(outside), fix(Fix::TpHigh12); break;    // TLSLE_ADD_TPREL_HI12
        case 551: case 553: case 555: case 557: case 559: case 571:  // TLSLE_ADD_TPREL_LO12_NC, LDST8 to LDST128
            own_tls(outside), fix(Fix::TpLow12);
            break;
        // The sequence that gcc and clang have by default ("descriptors"): the offset from the thread's pointer in x0.
        //   adrp x0, D; ldr x1, [x0, D]; add x0, x0, D; blr x1
        case 562: case 563: case 564: case 569:  // TLSDESC_ADR_PAGE21, _LD64_LO12, _ADD_LO12, _CALL
            is_tls();
            if (local_exec()) {
                becomes(r.type == 562 ? 0xD2A00000 : r.type == 563 ? 0xF2800000 : 0xD503201F);  // movz, movk, nop
                if (r.type < 564) fix(r.type == 562 ? Fix::TpHigh16 : Fix::TpLow16, t, 0);
            } else if (r.type != 569) {
                through(l.descriptor(n, t), r.type == 562);
            }
            break;
        default: no("FTLC doesn't know this kind");
    }
}
