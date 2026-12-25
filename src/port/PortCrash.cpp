#include <port/PortCrash.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// A crash prints where it happened. The offsets fit the .map file of the program.

namespace {

void PrintAddress(const void* pAddress) {
    PVOID pBase = NULL;
    char path[MAX_PATH] = "";
    RtlPcToFileHeader(const_cast<PVOID>(pAddress), &pBase);
    if (pBase != NULL) {
        GetModuleFileNameA(static_cast<HMODULE>(pBase), path, sizeof(path));
    }
    const char* pName = std::strrchr(path, '\\');
    std::fprintf(stderr, "  %s+0x%llx\n", pName != NULL ? pName + 1 : "?",
                 static_cast<unsigned long long>(
                     static_cast<const char*>(pAddress) -
                     static_cast<const char*>(pBase)));
}

void PrintStack() {
    PVOID stack[48];
    const int count = CaptureStackBackTrace(0, 48, stack, NULL);
    std::fprintf(stderr, "Stack:\n");
    for (int i = 0; i < count; i++) {
        PrintAddress(stack[i]);
    }
}

LONG WINAPI OnCrash(EXCEPTION_POINTERS* pInfo) {
    const EXCEPTION_RECORD& rRecord = *pInfo->ExceptionRecord;
    std::fprintf(stderr, "Crash: exception %08lx", rRecord.ExceptionCode);
    if (rRecord.ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        std::fprintf(
            stderr, ", %s %p", rRecord.ExceptionInformation[0] ? "write" : "read",
            reinterpret_cast<void*>(rRecord.ExceptionInformation[1]));
    }
    std::fprintf(stderr, "\n");
    PrintAddress(rRecord.ExceptionAddress);

    PrintStack();
    std::fflush(NULL);
    TerminateProcess(GetCurrentProcess(), rRecord.ExceptionCode);
    return EXCEPTION_EXECUTE_HANDLER;
}

// std::abort, which the port uses for errors that it finds itself
void OnAbort(int) {
    PrintStack();
    std::fflush(NULL);
    TerminateProcess(GetCurrentProcess(), 3);
}

} // namespace

void PortCrashInitialize() {
    SetUnhandledExceptionFilter(OnCrash);
    std::signal(SIGABRT, OnAbort);
}
