// ftlc-ext: what earlier layers ask the choice of the C library (ftlx/libc), if it isn't built: members of Parser.
    static bool ftlx_assigned() { return false; }
    static bool ftlx_system_variadic(const Func*) { return false; }
    static void ftlx_find_assigned() {}
    static void ftlx_own_check() {}
    static void ftlx_own_memory() {}
    static void ftlx_main_tls() {}
    static bool ftlx_thread_exit() { return false; }
    static bool ftlx_no_main() { return false; }
    static bool ftlx_no_libc() { return false; }
    static bool ftlx_system_entry() { return false; }
    static bool ftlx_system() { return false; }
