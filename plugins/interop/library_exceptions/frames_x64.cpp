// The frames that lead exceptions over the border (throw.cpp), in x86-64's machine code.
namespace Ftl {
namespace {

// What the frame table says of all of them: the CFA is rbp + 16, rbp at -16, the return address at -8. icall keeps rbx
// at -24 and r12 at -32. (The first two bytes: how the LSDA and addresses are written.)
constexpr u8 frame_step = 1, frame_return = 16, frame_rules[16] = {0, 0, 0x0c, 6, 16, 0x86, 2, 0x90, 1},
             frame_saves[] = {0x83, 3, 0x8c, 4};

// Machine code of pieces of text and calls of functions between them.
void PluginParser::code_text(MachineCode& c, StringView text) {
    String out;
    if (String err = assemble_att(text, out); !err.empty()) fatal(SrcLoc{}, "internal: ftlx asm: {}", err);
    c.bytes += out;
}
void PluginParser::code_call(MachineCode& c, Func* f) {
    use(f);
    c.bytes += '\xE8';
    c.refs.push_back({f, nullptr, 0, u32(c.bytes.size()), 'j'});
    c.bytes.append(4, '\0');
}

// The table that sends every exception to one place: LSDA of a "catch (...)" over the whole function, whose landing is
// 1 behind the start of the code in 'to'.
Var* PluginParser::gnu_lsda(bool saves) {
    Var*& g = ext().lsda_[saves];
    if (g) return g;
    Var* const made = g = new_global(saves ? "__ftlx_lsda_saves" : "__ftlx_lsda", array(long_type, 1));
    made->has_init = made->referenced = true;
    MachineCode c;
    code_text(c, "nop\nmovq %rax, %rdi\npushq %rax\npushq %rax\n");
    code_call(c, gnu_half("__ftlx_landed", true));
    // (an unwinding that isn't an exception, as pthread_cancel's, goes on from here)
    code_text(c,
        "testq %rax, %rax\nje 1f\npopq %rdi\npopq %rdi\ncall *%rax\n1:\n"
            + String(saves ? "leaq -16(%rbp), %rsp\npopq %r12\npopq %rbx\npopq %rbp\nret\n" : "leave\nret\n"));
    Func* land = code_frame(saves ? "__ftlx_land_saves" : "__ftlx_land", void_type, {}, std::move(c), nullptr, saves);
    // LPStart, aligned (0x50): land; types: absolute (0), their end 22 behind; calls: uleb128 (1), 7 bytes: from 0,
    // 0xfffffff long, landing 1, action 1; the action: type 1, no other; the type: 0, catch (...)
    data_words(made, {0x50, land, i64(0xffff'ff00'0701'1600), i64(0x0001'0101'7f), 0});
    return made;
}

// In place of a jump to the function at the last argument: a call from a frame.
Func* PluginParser::gnu_jump(const String& shape, Type* ret, ListRef<Type*> ps, usize stack, const char* reg) {
    const String name = "__ftlx_call<" + shape + ">";
    if (Func* known = ext().fns_[name]) return known;
    MachineCode c;
    String text = "pushq %rbp\nmovq %rsp, %rbp\n";
    if (stack) text += "subq $" + std::to_string((stack + 1) / 2 * 16) + ", %rsp\n";
    for (usize k = 0; k < stack; ++k)
        text += "movq " + std::to_string(16 + 8 * k) + "(%rbp), %r11\nmovq %r11, " + std::to_string(8 * k) + "(%rsp)\n";
    text += reg ? "call *%" + String(reg) : "movq " + std::to_string(16 + 8 * stack) + "(%rbp), %r11\ncall *%r11";
    code_text(c, text + "\nleave\nret\n");
    Func* f = code_frame(name, ret, ps, std::move(c), gnu_lsda(false), false);
    ext().naked_.push_back(f);
    return ext().fns_[name] = f;
}
Func* PluginParser::gnu_icall(const char* text, ListRef<Type*> ps) {
    static constexpr const char* name = "__ftlx_icall";
    if (Func* known = ext().fns_[name]) return known;
    MachineCode c;
    code_text(c, text);
    Func* f = code_frame(name, void_type, ps, std::move(c), gnu_lsda(true), true);
    ext().naked_.push_back(f);
    return ext().fns_[name] = f;
}

// Entered as by a call from outside. (One for each type of result: a jump to it has to return the same.)
Func* PluginParser::gnu_raise_as(Type* result) {
    const String name = "__ftlx_raise<" + type_key(result) + ">";
    if (Func* known = ext().fns_[name]) return known;
    MachineCode c;
    code_text(c, "pushq %rbp\nmovq %rsp, %rbp\nsubq $16, %rsp\nmovq 8(%rbp), %rdi\n");
    code_call(c, gnu_half("__ftlx_left", true));
    code_text(c, "testq %rax, %rax\njne 1f\nleave\nret\n1:\n");
    gnu_raise(c, "-8(%rbp)");
    Func* f = code_frame(name, result, {}, std::move(c), nullptr, false);
    use(f);
    return ext().fns_[name] = f;
}
// rax: the header. at: where it can be kept.
void PluginParser::gnu_raise(MachineCode& c, const char* at) {
    code_text(c, "movq %rax, " + String(at) + "\n");
    code_call(c, gnu_half("__ftlx_raiser", false));
    code_text(c, "movq " + String(at) + ", %rdi\ncall *%rax\nmovq " + String(at) + ", %rdi\n");
    code_call(c, gnu_half("__ftlx_nobody", true));
    code_text(c, "ud2\n");
}

// entry_common with a way out if the function throws.
Func* PluginParser::gnu_entry_common() {
    static constexpr const char* name = "__ftlx_entry_out";
    if (Func* known = ext().fns_[name]) return known;
    MachineCode c;
    code_text(c, String(entry_in) + "movq 8(%rbp), %rdi\n");
    code_call(c, gnu_half("__ftlx_left", true));
    code_text(c, "testq %rax, %rax\njne 9f\n" + String(entry_out) + "9:\n");
    gnu_raise(c, "(%rsp)");
    return ext().fns_[name] = code_frame(name, void_type, {}, std::move(c), nullptr, false);
}

}
}
