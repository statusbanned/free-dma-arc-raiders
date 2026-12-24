// C++20, Windows x64, BasePanel: diagnostic file log and crash handler (no secrets are logged).
#include "diag_log.h"
#include <Windows.h>
#include <DbgHelp.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <string>

namespace diag {
namespace {

constexpr std::uint64_t kMaxLogBytes = 4ULL * 1024ULL * 1024ULL;

std::mutex g_log_mutex;
HANDLE g_log_handle = INVALID_HANDLE_VALUE;
HANDLE g_crash_handle = INVALID_HANDLE_VALUE;
std::wstring g_directory;
std::wstring g_log_path;
std::wstring g_crash_log_path;
std::atomic<bool> g_crash_logged{false};
std::atomic<DWORD> g_last_crash_code{0};
std::atomic<void*> g_last_crash_address{nullptr};

std::wstring path_join(const std::wstring& dir, const wchar_t* name) {
    if (dir.empty()) return name;
    if (dir.back() == L'\\' || dir.back() == L'/') return dir + name;
    return dir + L"\\" + name;
}

void append_raw(HANDLE handle, const char* data, std::size_t size) {
    if (handle == INVALID_HANDLE_VALUE || !data || !size) return;
    DWORD written = 0;
    while (size > 0) {
        const DWORD chunk = static_cast<DWORD>(size > 0x10000 ? 0x10000 : size);
        if (!WriteFile(handle, data, chunk, &written, nullptr) || written == 0) break;
        data += written;
        size -= written;
    }
}

std::size_t format_prefix(char* buffer, std::size_t capacity, const char* level) {
    SYSTEMTIME time{};
    GetLocalTime(&time);
    const int n = std::snprintf(buffer, capacity, "[%04u-%02u-%02u %02u:%02u:%02u.%03u] [pid %lu tid %lu] [%s] ",
        time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond, time.wMilliseconds,
        static_cast<unsigned long>(GetCurrentProcessId()), static_cast<unsigned long>(GetCurrentThreadId()),
        level);
    if (n <= 0) return 0;
    return static_cast<std::size_t>(n) < capacity ? static_cast<std::size_t>(n) : capacity - 1;
}

void log_v(const char* level, const char* format, std::va_list args) {
    std::lock_guard lock(g_log_mutex);
    if (g_log_handle == INVALID_HANDLE_VALUE) return;
    char buffer[2048];
    std::size_t used = format_prefix(buffer, sizeof(buffer), level);
    const int n = std::vsnprintf(buffer + used, sizeof(buffer) - used - 2, format, args);
    if (n > 0) {
        used += static_cast<std::size_t>(n);
        if (used > sizeof(buffer) - 2) used = sizeof(buffer) - 2;
    }
    buffer[used++] = '\r';
    buffer[used++] = '\n';
    append_raw(g_log_handle, buffer, used);
}

void log_crash_line(const char* text) {
    if (g_crash_handle == INVALID_HANDLE_VALUE) return;
    char buffer[1024];
    std::size_t used = format_prefix(buffer, sizeof(buffer), "CRASH");
    const int n = std::snprintf(buffer + used, sizeof(buffer) - used - 2, "%s", text);
    if (n > 0) {
        used += static_cast<std::size_t>(n);
        if (used > sizeof(buffer) - 2) used = sizeof(buffer) - 2;
    }
    buffer[used++] = '\r';
    buffer[used++] = '\n';
    append_raw(g_crash_handle, buffer, used);
}

void describe_address(std::uintptr_t address, char* out, std::size_t out_size) {
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(address), &module) && module) {
        wchar_t path[MAX_PATH]{};
        if (GetModuleFileNameW(module, path, MAX_PATH)) {
            const wchar_t* name = std::wcsrchr(path, L'\\');
            name = name ? name + 1 : path;
            char narrow[MAX_PATH * 2]{};
            WideCharToMultiByte(CP_UTF8, 0, name, -1, narrow, sizeof(narrow), nullptr, nullptr);
            std::snprintf(out, out_size, "%s+0x%llX", narrow,
                static_cast<unsigned long long>(address - reinterpret_cast<std::uintptr_t>(module)));
            return;
        }
    }
    std::snprintf(out, out_size, "0x%llX", static_cast<unsigned long long>(address));
}

void write_minidump(EXCEPTION_POINTERS* exception_info) {
    if (g_directory.empty()) return;
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t name[128]{};
    std::swprintf(name, 128, L"crash_%lu_%04u%02u%02u_%02u%02u%02u.dmp",
        static_cast<unsigned long>(GetCurrentProcessId()), time.wYear, time.wMonth, time.wDay,
        time.wHour, time.wMinute, time.wSecond);
    const std::wstring dump_path = path_join(g_directory, name);
    HANDLE file = CreateFileW(dump_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    HMODULE dbghelp = LoadLibraryW(L"dbghelp.dll");
    bool wrote = false;
    if (dbghelp) {
        using MiniDumpWriteDumpFn = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PVOID, PVOID, PVOID);
        const auto write_dump = reinterpret_cast<MiniDumpWriteDumpFn>(
            GetProcAddress(dbghelp, "MiniDumpWriteDump"));
        if (write_dump) {
            MINIDUMP_EXCEPTION_INFORMATION info{};
            info.ThreadId = GetCurrentThreadId();
            info.ExceptionPointers = exception_info;
            info.ClientPointers = FALSE;
            wrote = write_dump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal,
                exception_info ? &info : nullptr, nullptr, nullptr) != FALSE;
        }
        FreeLibrary(dbghelp);
    }
    CloseHandle(file);
    if (!wrote) DeleteFileW(dump_path.c_str());
}

LONG CALLBACK vectored_exception_handler(EXCEPTION_POINTERS* exception_info) {
    if (!exception_info || !exception_info->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD& record = *exception_info->ExceptionRecord;
    // Skip ordinary C++ throws and debug prints; log fatal/hardware/unhandled codes.
    if (record.ExceptionCode < 0x80000000u || record.ExceptionCode == 0xE06D7363u)
        return EXCEPTION_CONTINUE_SEARCH;
    const void* exception_address = record.ExceptionAddress;
    void* previous_address = g_last_crash_address.exchange(const_cast<void*>(exception_address));
    DWORD previous_code = g_last_crash_code.exchange(record.ExceptionCode);
    if (previous_code == record.ExceptionCode && previous_address == exception_address)
        return EXCEPTION_CONTINUE_SEARCH;
    char address_text[320]{};
    describe_address(reinterpret_cast<std::uintptr_t>(exception_address), address_text, sizeof(address_text));
    char line[800]{};
    std::snprintf(line, sizeof(line),
        "exception code=0x%08lX address=0x%llX (%s) thread=%lu flags=0x%lX info0=0x%llX info1=0x%llX",
        static_cast<unsigned long>(record.ExceptionCode),
        static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(exception_address)),
        address_text, static_cast<unsigned long>(GetCurrentThreadId()),
        static_cast<unsigned long>(record.ExceptionFlags),
        record.NumberParameters > 0 ? static_cast<unsigned long long>(record.ExceptionInformation[0]) : 0ULL,
        record.NumberParameters > 1 ? static_cast<unsigned long long>(record.ExceptionInformation[1]) : 0ULL);
    log_crash_line(line);
    if (exception_info->ContextRecord) {
        const CONTEXT& ctx = *exception_info->ContextRecord;
        std::snprintf(line, sizeof(line), "context rip=0x%llX rsp=0x%llX rbp=0x%llX rax=0x%llX rcx=0x%llX rdx=0x%llX",
            static_cast<unsigned long long>(ctx.Rip), static_cast<unsigned long long>(ctx.Rsp),
            static_cast<unsigned long long>(ctx.Rbp), static_cast<unsigned long long>(ctx.Rax),
            static_cast<unsigned long long>(ctx.Rcx), static_cast<unsigned long long>(ctx.Rdx));
        log_crash_line(line);
    }
    if (!g_crash_logged.exchange(true)) write_minidump(exception_info);
    return EXCEPTION_CONTINUE_SEARCH;
}

LONG WINAPI unhandled_exception_filter(EXCEPTION_POINTERS* exception_info) {
    if (exception_info && exception_info->ExceptionRecord) {
        const EXCEPTION_RECORD& record = *exception_info->ExceptionRecord;
        char address_text[320]{};
        describe_address(reinterpret_cast<std::uintptr_t>(record.ExceptionAddress), address_text,
            sizeof(address_text));
        char line[800]{};
        std::snprintf(line, sizeof(line), "unhandled exception code=0x%08lX address=0x%llX (%s)",
            static_cast<unsigned long>(record.ExceptionCode),
            static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(record.ExceptionAddress)),
            address_text);
        log_crash_line(line);
        if (!g_crash_logged.exchange(true)) write_minidump(exception_info);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

void init(const std::wstring& directory) {
    std::lock_guard lock(g_log_mutex);
    if (g_log_handle != INVALID_HANDLE_VALUE) return;
    g_directory = directory;
    g_log_path = path_join(directory, L"basepanel.log");
    g_crash_log_path = path_join(directory, L"basepanel-crash.log");
    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (GetFileAttributesExW(g_log_path.c_str(), GetFileExInfoStandard, &attributes)) {
        const ULARGE_INTEGER size{{attributes.nFileSizeLow, attributes.nFileSizeHigh}};
        if (size.QuadPart > kMaxLogBytes) {
            const std::wstring old_path = g_log_path + L".old";
            MoveFileExW(g_log_path.c_str(), old_path.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
    }
    g_log_handle = CreateFileW(g_log_path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    g_crash_handle = CreateFileW(g_crash_log_path.c_str(), FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

void shutdown() {
    std::lock_guard lock(g_log_mutex);
    if (g_log_handle != INVALID_HANDLE_VALUE) {
        CloseHandle(g_log_handle);
        g_log_handle = INVALID_HANDLE_VALUE;
    }
    if (g_crash_handle != INVALID_HANDLE_VALUE) {
        CloseHandle(g_crash_handle);
        g_crash_handle = INVALID_HANDLE_VALUE;
    }
}

void info(const char* format, ...) {
    std::va_list args;
    va_start(args, format);
    log_v("INFO", format, args);
    va_end(args);
}

void warn(const char* format, ...) {
    std::va_list args;
    va_start(args, format);
    log_v("WARN", format, args);
    va_end(args);
}

void error(const char* format, ...) {
    std::va_list args;
    va_start(args, format);
    log_v("ERROR", format, args);
    va_end(args);
}

void install_crash_handler() {
    AddVectoredExceptionHandler(1, vectored_exception_handler);
    SetUnhandledExceptionFilter(unhandled_exception_filter);
}

} // namespace diag
