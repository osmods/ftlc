#if defined(__ftl_windows__)
// Windows: what a DLL needs before its code can run, and its thread-locals.
// FTLC's code keeps short-lived values in the thread's TLS slots 46 to 63 (src/arch/x64/codegen.cpp, teb_slot). Its programs
// reserve them at their start (__ftl_host_slots). Here it is done once for all files by FTLC in the process, DLLs and a program
// linked with some: a mutex named after the process says that it was done. 0: another file uses one of them, and the program
// ends or the DLL isn't loaded.
void* __k32_CreateMutexA(void*, int, const char*);
int __ftl_x_slots(void) {
  static const char digits[] = "0123456789abcdef";
  char name[] = "Local\\ftlc-slots-00000000";
  unsigned id = __k32_GetCurrentProcessId();
  for (int k = 0; k < 8; k++) name[sizeof name - 2 - (unsigned long)k] = digits[id >> 4 * k & 15];
  unsigned slot[64];
  unsigned long held = 0;
  int n = 0;
  while (n < 64 && (slot[n] = __k32_TlsAlloc()) < 64) held |= 1UL << slot[n++];
  if (n < 64 && slot[n] != ~0u) __k32_TlsFree(slot[n]);
  for (int k = 0; k < n; k++)
    if (slot[k] < 46) __k32_TlsFree(slot[k]);
  void* made = __k32_CreateMutexA(0, 0, name);
  int before = __k32_GetLastError() == 183;  // ERROR_ALREADY_EXISTS
  if (held >> 46 == (1UL << 18) - 1 || (before && !(held >> 46))) return made != 0;
  for (int k = 0; k < n; k++)
    if (slot[k] >= 46) __k32_TlsFree(slot[k]);
  if (made) __k32_CloseHandle(made);
  return 0;
}
int __ftl_x_dll_enter(int why) { return why != 1 || __ftl_x_slots(); }
void __ftl_x_unit_enter(void) { if (!__ftl_x_slots()) __k32_ExitProcess(134); }  // (.obj files: before all constructors)
// The TLS directory (shared/pe.cpp fills it in): where the first values begin and end, where the loader writes the module's
// number, no functions, no zeros behind the values and the alignment; then that number.
long __ftl_x_tls_directory[6] = {1, 1, 1, 0, 0, 0};
void* __ftl_x_thread_local(long* at) {
  char** modules;
  __asm__("movq %%gs:0x58, %0" : "=r"(modules));
  return modules[(unsigned)((volatile long*)__ftl_x_tls_directory)[5]] + at[1];
}
#endif
