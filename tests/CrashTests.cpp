// [2026-12-06 R56] Test bắt lỗi nặng (CrashHandler): tiến trình con cố ý gây lỗi (truy cập con trỏ null / std::terminate),
// tiến trình cha kiểm tra file crash_*.dmp + crash_*.txt được tạo trong thư mục logs (LOCALAPPDATA tạm của bộ test).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#include "common/CrashHandler.h"
#include "settings/AppPaths.h"

namespace fs = std::filesystem;
static int g_fail = 0, g_run = 0;
#define CHECK(cond) do { ++g_run; if (!(cond)) { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static std::vector<fs::path> CrashFiles(const wchar_t* ext) {
    std::vector<fs::path> v;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(LinxLogDir(), ec)) {
        const std::wstring n = e.path().filename().wstring();
        if (n.rfind(L"crash_", 0) == 0 && e.path().extension() == ext) v.push_back(e.path());
    }
    return v;
}
static void Clean() {
    for (auto& p : CrashFiles(L".dmp")) fs::remove(p);
    for (auto& p : CrashFiles(L".txt")) fs::remove(p);
}
static DWORD RunChild(const wchar_t* mode) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" " + mode;
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return 0xFFFFFFFF;
    WaitForSingleObject(pi.hProcess, 30000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return code;
}

int main(int argc, char** argv) {
    if (argc > 1) {   // tiến trình con: cố ý gây lỗi
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);   // không hiện hộp thoại "đã ngừng hoạt động"
        crash::Install();
        if (std::string(argv[1]) == "av") {
            volatile int* p = nullptr;
            *p = 1;
        }
        if (std::string(argv[1]) == "terminate") std::terminate();
        return 0;
    }

    // 1) truy cập con trỏ null (SEH)
    Clean();
    DWORD code = RunChild(L"av");
    CHECK(code == 0xC0000005);                    // EXCEPTION_ACCESS_VIOLATION
    auto d = CrashFiles(L".dmp"), t = CrashFiles(L".txt");
    CHECK(d.size() == 1 && t.size() == 1);
    if (!d.empty()) CHECK(fs::file_size(d[0]) > 1000);
    if (!t.empty()) CHECK(fs::file_size(t[0]) > 20);

    // 2) std::terminate (ngoại lệ C++ không ai bắt)
    Clean();
    code = RunChild(L"terminate");
    CHECK(code != 0);
    CHECK(CrashFiles(L".txt").size() == 1);
    Clean();

    std::printf("CrashTests: %d checks, %d failed\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
