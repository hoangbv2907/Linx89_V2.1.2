// [2026-12-06 R56] Bắt lỗi nặng: xem mô tả trong include/common/CrashHandler.h
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include "common/CrashHandler.h"
#include "settings/AppPaths.h"

#pragma comment(lib, "dbghelp.lib")

namespace {

volatile LONG g_inCrash = 0;
wchar_t g_dir[MAX_PATH] = { 0 };   // tính sẵn lúc Install (trong lúc sập không cấp phát bộ nhớ nếu tránh được)

void WriteCrashFiles(EXCEPTION_POINTERS* ep, const wchar_t* reason) {
    if (InterlockedExchange(&g_inCrash, 1) != 0) return;   // chỉ ghi 1 lần
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t base[MAX_PATH];
    swprintf_s(base, L"%s\\crash_%04u%02u%02u_%02u%02u%02u", g_dir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    wchar_t dmp[MAX_PATH];
    swprintf_s(dmp, L"%s.dmp", base);
    HANDLE f = CreateFileW(dmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei{};
        mei.ThreadId = GetCurrentThreadId();
        mei.ExceptionPointers = ep;
        mei.ClientPointers = FALSE;
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f,
            (MINIDUMP_TYPE)(MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory),
            ep ? &mei : nullptr, nullptr, nullptr);
        CloseHandle(f);
    }

    wchar_t txt[MAX_PATH];
    swprintf_s(txt, L"%s.txt", base);
    FILE* t = nullptr;
    if (_wfopen_s(&t, txt, L"w, ccs=UTF-8") == 0 && t) {
        fwprintf(t, L"Linx Controller bị lỗi nặng và phải tắt.\nLý do: %s\n", reason);
        if (ep && ep->ExceptionRecord) {
            fwprintf(t, L"Mã lỗi: 0x%08X\nĐịa chỉ: %p\n", (unsigned)ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
        }
        fwprintf(t, L"Luồng: %lu\nFile dump: %s\n", GetCurrentThreadId(), dmp);
        fclose(t);
    }
}

LONG WINAPI Filter(EXCEPTION_POINTERS* ep) {
    WriteCrashFiles(ep, L"ngoại lệ không được xử lý (SEH)");
    return EXCEPTION_CONTINUE_SEARCH;   // để Windows kết thúc tiến trình / báo lỗi như bình thường
}

void OnTerminate() {
    WriteCrashFiles(nullptr, L"std::terminate (ngoại lệ C++ không được bắt)");
    std::abort();
}

} // namespace

void crash::Install() {
    const std::wstring dir = LinxLogDir().wstring();
    wcsncpy_s(g_dir, dir.c_str(), _TRUNCATE);
    SetUnhandledExceptionFilter(Filter);
    std::set_terminate(OnTerminate);
}
