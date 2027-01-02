#pragma once
// Windows' unwind tables, from what FTLC notes of each function's frame (FuncDebug::cfi): so an exception, longjmp and a
// debugger get through our functions. A function has an entry for each part of its code that has the same frame. Each describes
// a frame that stands already (no prologue), so it also fits a function that makes its frame late.

namespace Ftl::Backend {
namespace {
// The registers of r, at r's distances from the frame's beginning (the address behind the return address), as UNWIND_INFO.
// xmm_at: where from rsp on xmm6 to xmm15 are, if they are.
Vec<u8> unwind_info(const FuncDebug& d, const CfiRow& r, u32 xmm_at = 0) {
    static constexpr u8 numbers[] = {0, 2, 1, 3, 6, 7, 5, 4};  // (DWARF's to Windows')
    enum : u8 { Push = 0, AllocLarge = 1, AllocSmall = 2, SetFrame = 3, Save = 4, SaveXmm = 8 };
    constexpr u8 dw_rbp = 6;
    Vec<u16> codes;
    auto code = [&](u8 op, u32 info) { codes.push_back(u16((op | info << 4) << 8)); };
    const bool by_rbp = r.cfa_reg == dw_rbp;
    // What is above rsp (or what stands for it: a multiple of 16 below rbp) up to the return address.
    i32 lowest = 0;
    for (usize k = 0; k < r.saved; ++k) lowest = min(lowest, i32(d.saves[k].second));
    const i32 below = by_rbp ? (-lowest - 16 + 15) / 16 * 16 : 0, size = by_rbp ? below + 16 : r.cfa_off;
    for (usize k = by_rbp; k < r.saved; ++k) {
        const u8 reg = d.saves[k].first;
        code(Save, reg < 8 ? numbers[reg] : reg), codes.push_back(u16((size + d.saves[k].second) / 8));
    }
    for (u32 k = 0; xmm_at && k < 10; ++k) code(SaveXmm, 6 + k), codes.push_back(u16(xmm_at / 16 + k));
    if (by_rbp) code(SetFrame, 0);
    const u32 room = u32(by_rbp ? below : size - 8);
    if (room > 524280) code(AllocLarge, 1), codes.push_back(u16(room)), codes.push_back(u16(room >> 16));
    else if (room > 128) code(AllocLarge, 0), codes.push_back(u16(room / 8));
    else if (room) code(AllocSmall, room / 8 - 1);
    if (by_rbp) code(Push, 5);
    Vec<u8> info = {1, 0, u8(codes.size()), u8(by_rbp ? 5 | below / 16 << 4 : 0)};
    if (codes.size() % 2) codes.push_back(0);
    for (const u16 c : codes) info.push_back(u8(c)), info.push_back(u8(c >> 8));
    return info;
}

// Calls add(begin, end, info) for each part of the code that has a frame.
void each_frame(const Vec<FuncDebug>& functions, auto add) {
    for (const FuncDebug& f : functions) {
        if (!f.func || f.end <= f.start) continue;
        FuncDebug d;
        d.cfi = f.cfi, d.saves = f.saves;
        u32 xmm_at = 0;
        // (function_pointers/windows.cpp: their own asm)
        if (f.func->name == "__ftlx_icall") d.cfi = {{f.start, 16, 6, 3}}, d.saves = {{6, -16}, {3, -24}, {12, -32}};
        if (f.func->name == "__ftlx_entry") d.cfi = {{f.start, 448, 7, 3}}, d.saves = {{6, -16}, {5, 256 - 448}, {4, 264 - 448}}, xmm_at = 272;
        for (usize k = 0; k < d.cfi.size(); ++k) {
            const u32 end = k + 1 < d.cfi.size() ? d.cfi[k + 1].at : f.end;
            if (const CfiRow& r = d.cfi[k]; end > r.at && (r.cfa_reg != 7 || r.cfa_off != 8)) add(r.at, end, unwind_info(d, r, xmm_at));
        }
    }
}
}
}
