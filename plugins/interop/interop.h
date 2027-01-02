// The modes of the command line, and data shared by the front end, the IR and the ELF writer.
#pragma once
#include "support/common.h"
#include "targets.h"
#include <deque>
#include <functional>
#include <memory>
#include <set>

namespace Ftl {
struct Func;
struct Program;
struct Type;
struct Var;
namespace IR {
struct Function;
}
}

namespace Ftl::Ftlx {

bool same_type(const Type* a, const Type* b);
inline bool tables = false;  // C++ classes, exceptions and names across files
inline bool gnu_std = false;  // -stdlib=libstdc++: g++'s C++ library in place of ftlc's own
inline bool gnu = false;     // -fabi=gnu: the same in the form of g++ and clang
constexpr bool supported = target_is_x64 && target_os_linux;

// How the program is compiled. topics (interop.cpp) turns on what FTLC asks the plugin for it.
inline bool fn_addresses = false;  // a pointer to a function is its address

enum : u8 { ClsNone, ClsInteger, ClsSse, ClsSseUp, ClsX87, ClsMemory };

// What the front end hands to lowering.
struct ProgramExt {
    Vec<Func*> fns;  // by number, from 0
    UnorderedMap<usize, i64> member_slots;  // -fabi=gnu: of a virtual function's number, what a pointer to it holds
    UnorderedMap<const Var*, usize> fn_vars;  // the target of a relocation that is a function's address: interop.h
    UnorderedMap<const Func*, String> imports;  // functions of other files: none without the part above
};

struct ModuleExt {
    Vec<IR::Function*> fns;
    i32 slot0 = 0;
};

}


// which constants name a function. With real function pointers the front end still folds a function's address to
// its number (Parser::func_id), and the type says that it is one: an Int node other than 0 (null) and -1 (never
// evaluated) whose type is a pointer to function is always such a number. A number the program itself turns into such a
// pointer, and an address it turns into something else, stays a Cast (Parser::scalar_cast). In static data an address
// is a relocation to a variable that stands for the function (ProgramExt::fn_vars).

namespace Ftl::Ftlx {
// -fabi=gnu: a pointer to a member function. In memory and between functions that others may call it is g++'s: two
// words {address, or 8 * slot + 1 if virtual; what to add to 'this'}. Inside a function it stays FTLC's one value: the
// first word, and the second from bit 48 on.
inline bool two_words(const Type* t) {
    return gnu && t && t->mem_of && t->kind == TypeKind::Ptr && t->base && t->base->kind == TypeKind::Func;
}
// -fabi=gnu: a pointer to a data member. FTLC's value is the place + 1, 0 is null; g++ has the place and -1. Again only
// memory and calls from outside have g++'s; images of globals get it at the end (finish_classes).
inline bool data_member(const Type* t) { return gnu && t && t->mem_of && t->kind != TypeKind::Ptr; }
inline bool has_data_member(const Type* t) {
    if (t->kind == TypeKind::Array) return t->base && t->count > 0 && has_data_member(t->base);
    if (!t->is_struct()) return data_member(t);
    if (!t->sd || !t->sd->complete || t->sd->is_union) return false;
    for (const BaseSpec& b : t->sd->bases)
        if (has_data_member(b.ty)) return true;
    for (const Field& m : t->sd->fields)
        if (m.ty && m.ty->kind != TypeKind::Ref && has_data_member(m.ty)) return true;
    return false;
}
// f(place) for each of them in a t. One in a union isn't found: which member is alive isn't known.
template <class F> void each_data_member(const Type* t, u64 at, const F& f) {
    if (data_member(t)) return f(at);
    if (t->kind == TypeKind::Array && t->base && t->count > 0) {
        const bool any = has_data_member(t->base);
        for (i64 k = 0; any && k < t->count; ++k) each_data_member(t->base, at + u64(k) * t->base->size, f);
        return;
    }
    if (!t->is_struct() || !t->sd || !t->sd->complete || t->sd->is_union) return;
    for (const BaseSpec& b : t->sd->bases)
        if (!b.is_virtual) each_data_member(b.ty, at + b.offset, f);
    for (const Field& m : t->sd->fields)
        if (!m.variant && !m.in_union && m.ty && m.ty->kind != TypeKind::Ref) each_data_member(m.ty, at + m.offset, f);
}
constexpr i64 first_fn = 16;  // Parser::first_func_id
}
