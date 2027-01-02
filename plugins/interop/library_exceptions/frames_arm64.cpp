// The frames that lead exceptions over the border (throw.cpp), in ARM64's machine code.
namespace Ftl {
namespace {

// All of them have Arm::frame: 32 bytes with x29, x30, x19 and a free word; the stack before the call, the CFA, is
// x29 + 32. (The first two bytes: how the LSDA and addresses are written.)
constexpr u8 frame_step = 1, frame_return = 30, frame_saves[] = {0},
             frame_rules[16] = {0, 0, 0x0c, 29, 32, 0x9d, 4, 0x9e, 3, 0x93, 2};
constexpr u32 free_word = 24;  // from x29

void code_words(String& bytes, const Vec<u32>& code) {
    bytes.append(reinterpret_cast<const char*>(code.data()), code.size() * 4);
}
void PluginParser::code_call(MachineCode& c, Func* f) {
    use(f);
    c.refs.push_back({f, nullptr, 0, u32(c.bytes.size()), 'j'});
    code_words(c.bytes, {Arm::call_of});
}

// The table that sends every exception to one place: LSDA of a "catch (...)" over the whole function, whose landing is
// 4 behind the start of the code in 'to'.
Var* PluginParser::gnu_lsda() {
    using namespace Arm;
    Var*& g = ext().lsda_[0];
    if (g) return g;
    Var* const made = g = new_global("__ftlx_lsda", array(long_type, 1));
    made->has_init = made->referenced = true;
    MachineCode c;
    code_words(c.bytes, {A64::nop(), store_one(0, FP, free_word)});
    code_call(c, gnu_half("__ftlx_landed", true));
    // (an unwinding that isn't an exception, as pthread_cancel's, goes on from here)
    code_words(c.bytes, {A64::cbz(1, 0, 16), mov_reg(1, 16, 0), load_one(0, FP, free_word), Arm::call(16)});
    code_words(c.bytes, leave());
    Func* land = code_frame("__ftlx_land", void_type, {}, std::move(c), nullptr, false);
    // LPStart, aligned (0x50; libc++abi doesn't read that: for it the table begins 7 bytes later, with 0, an address): land; types: absolute (0), their end 22 behind; calls: uleb128 (1), 7 bytes: from 0,
    // 0xfffffff long, landing 4, action 1; the action: type 1, no other; the type: 0, catch (...)
    data_words(made, {Ftlx::apple ? 0 : 0x50, land, i64(0xffff'ff00'0701'1600), i64(0x0001'0104'7f), 0});
    return made;
}

// In place of a jump to the function at the last argument, number 'ints' of the whole numbers: a call from a frame.
Func* PluginParser::gnu_jump(const String& shape, Type* ret, ListRef<Type*> ps, usize stack, u32 ints) {
    using namespace Arm;
    const String name = "__ftlx_call<" + shape + ">";
    if (Func* known = ext().fns_[name]) return known;
    MachineCode c;
    Vec<u32> code = enter();
    if (stack) code.push_back(sub_imm(1, SP, SP, u32(stack + 1) / 2 * 16));
    for (u32 k = 0; k < stack; ++k)
        code.push_back(load_one(16, FP, frame + 8 * k)), code.push_back(store_one(16, SP, 8 * k));
    if (ints >= 8) code.push_back(load_one(16, FP, frame + 8 * u32(stack)));
    code.push_back(Arm::call(ints < 8 ? ints : 16));
    code_words(c.bytes, code), code_words(c.bytes, leave());
    Func* f = code_frame(name, ret, ps, std::move(c), gnu_lsda(), false);
    ext().naked_.push_back(f);
    return ext().fns_[name] = f;
}
Func* PluginParser::gnu_icall(const Vec<u32>& code, ListRef<Type*> ps) {
    static constexpr const char* name = "__ftlx_icall";
    if (Func* known = ext().fns_[name]) return known;
    MachineCode c;
    code_words(c.bytes, code);
    Func* f = code_frame(name, void_type, ps, std::move(c), gnu_lsda(), false);
    ext().naked_.push_back(f);
    return ext().fns_[name] = f;
}

// Entered as by a call from outside. (One for each type of result: a jump to it has to return the same.)
Func* PluginParser::gnu_raise_as(Type* result) {
    using namespace Arm;
    const String name = "__ftlx_raise<" + type_key(result) + ">";
    if (Func* known = ext().fns_[name]) return known;
    MachineCode c;
    code_words(c.bytes, enter());
    gnu_left(c, leave());
    Func* f = code_frame(name, result, {}, std::move(c), nullptr, false);
    use(f);
    return ext().fns_[name] = f;
}
// If the function left no exception: 'otherwise'; else the exception goes on in the function that called this one.
void PluginParser::gnu_left(MachineCode& c, const Vec<u32>& otherwise) {
    using namespace Arm;
    code_words(c.bytes, {load_one(0, FP, 8)});
    code_call(c, gnu_half("__ftlx_left", true));
    code_words(c.bytes, {A64::cbnz(1, 0, 4 * i32(otherwise.size() + 1))});
    code_words(c.bytes, otherwise);
    code_words(c.bytes, {store_one(0, FP, free_word)});
    code_call(c, gnu_half("__ftlx_raiser", false));
    code_words(c.bytes, {mov_reg(1, 16, 0), load_one(0, FP, free_word), Arm::call(16), load_one(0, FP, free_word)});
    code_call(c, gnu_half("__ftlx_nobody", true));
    code_words(c.bytes, {A64::brk0()});
}
// entry_common with a way out if the function throws.
Func* PluginParser::gnu_entry_common() {
    static constexpr const char* name = "__ftlx_entry_out";
    if (Func* known = ext().fns_[name]) return known;
    MachineCode c;
    code_words(c.bytes, Arm::enter_with_block());
    gnu_left(c, Arm::leave_with_block());
    return ext().fns_[name] = code_frame(name, void_type, {}, std::move(c), nullptr, false);
}

}
}
