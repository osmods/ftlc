#pragma once
// The command line: -freal-function-pointers, function pointers are code addresses.

namespace {

// Takes argv[i] if it is ours.
bool interop_option(Options& o, int, char** argv, int& i) {
    const StringView a = argv[i];
    if (!Ftl::target_os_linux || (a != "-freal-function-pointers" && a != "-fno-real-function-pointers")) return false;
    o.link.fn_addresses = a[2] == 'r';
    return true;
}

// The flags the program is compiled with, those of its .o files too. -fdlopen (FTLC's own way to the system's
// libraries: glibc's loader starts the program, function pointers stay numbers) isn't mixed with ours.
void check_flags(const LinkFlags& l) {
    Ftl::Ftlx::fn_addresses = l.fn_addresses;
    if (l.fn_addresses && !Ftl::Ftlx::supported)
        Ftl::fatal("-freal-function-pointers is supported on x86-64 Linux only");
    if (l.glibc_bridge && l.fn_addresses) Ftl::fatal("-fdlopen can't be used with -freal-function-pointers");
}

}
