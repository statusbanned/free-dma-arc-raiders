// C++20, Windows x64, BasePanel: MAKCU USB serial (COM) transport.
#include "makcu_serial.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>

namespace base {
namespace {
std::string win32_error(const char* action, DWORD code) {
    char text[128]{};
    std::snprintf(text, sizeof(text), "%s (Win32 %lu)", action, static_cast<unsigned long>(code));
    return text;
}

std::string trim_ascii(std::string text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.erase(text.begin());
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n')) text.pop_back();
    return text;
}

std::string sanitize_reply(const char* data, DWORD bytes) {
    std::string text;
    for (DWORD i = 0; i < bytes && text.size() < 80; ++i) {
        const unsigned char c = static_cast<unsigned char>(data[i]);
        if (c >= 0x20 && c <= 0x7e) text.push_back(static_cast<char>(c));
        else if (c == '\r' || c == '\n') text.push_back(' ');
    }
    return trim_ascii(text);
}

int com_number(const std::string& port) {
    if (port.size() <= 3) return 1 << 30;
    int value = 0;
    for (std::size_t i = 3; i < port.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(port[i]))) return 1 << 30;
        value = value * 10 + (port[i] - '0');
    }
    return value;
}

void close_handle(HANDLE& handle) {
    if (handle != INVALID_HANDLE_VALUE) {
        CloseHandle(handle);
        handle = INVALID_HANDLE_VALUE;
    }
}
}

std::vector<std::string> list_com_ports() {
    std::vector<std::string> ports;
    HKEY key{};
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM", 0, KEY_READ, &key) != ERROR_SUCCESS)
        return ports;
    for (DWORD index = 0;; ++index) {
        wchar_t value_name[256]{};
        DWORD name_length = static_cast<DWORD>(std::size(value_name));
        wchar_t data[256]{};
        DWORD data_size = sizeof(data);
        DWORD value_type = 0;
        const LONG result = RegEnumValueW(key, index, value_name, &name_length, nullptr, &value_type,
            reinterpret_cast<LPBYTE>(data), &data_size);
        if (result == ERROR_NO_MORE_ITEMS) break;
        if (result != ERROR_SUCCESS || value_type != REG_SZ || data_size < sizeof(wchar_t)) continue;
        const DWORD characters = static_cast<DWORD>(data_size / sizeof(wchar_t));
        data[std::min<DWORD>(characters, static_cast<DWORD>(std::size(data) - 1))] = L'\0';
        char ascii[256]{};
        const int length = WideCharToMultiByte(CP_UTF8, 0, data, -1, ascii, sizeof(ascii), nullptr, nullptr);
        if (length <= 1) continue;
        std::string port = trim_ascii(ascii);
        if (port.empty()) continue;
        if (std::find(ports.begin(), ports.end(), port) == ports.end()) ports.push_back(std::move(port));
    }
    RegCloseKey(key);
    std::sort(ports.begin(), ports.end(), [](const std::string& a, const std::string& b) {
        const int na = com_number(a), nb = com_number(b);
        if (na != nb) return na < nb;
        return a < b;
    });
    return ports;
}

MakcuSerial::~MakcuSerial() { disconnect(); }

bool MakcuSerial::connect(const std::string& port, unsigned baud, std::string& error) {
    disconnect();
    error.clear();
    if (port.empty()) { error = "COM port is not selected"; status_ = "Disconnected: no port"; return false; }
    if (baud != 115200u && baud != 4000000u) {
        error = "Unsupported MAKCU baud rate";
        status_ = "Disconnected: bad baud";
        return false;
    }
    std::string path;
    if (port.rfind("\\\\.\\", 0) == 0) path = port;
    else path = "\\\\.\\" + port;
    HANDLE handle = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        error = win32_error("Open COM port failed", GetLastError());
        status_ = "Disconnected: " + error;
        return false;
    }
    auto fail = [&](const char* action, DWORD code) {
        error = win32_error(action, code);
        status_ = "Disconnected: " + error;
        close_handle(handle);
        return false;
    };
    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(handle, &dcb)) return fail("GetCommState failed", GetLastError());
    dcb.BaudRate = baud;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fDsrSensitivity = FALSE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fAbortOnError = FALSE;
    if (!SetCommState(handle, &dcb)) return fail("SetCommState failed", GetLastError());
    SetupComm(handle, 4096, 4096);
    PurgeComm(handle, PURGE_RXCLEAR | PURGE_TXCLEAR);
    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = MAXDWORD;
    timeouts.ReadTotalTimeoutMultiplier = 0;
    timeouts.ReadTotalTimeoutConstant = 250;
    timeouts.WriteTotalTimeoutMultiplier = 0;
    timeouts.WriteTotalTimeoutConstant = 100;
    if (!SetCommTimeouts(handle, &timeouts)) return fail("SetCommTimeouts failed", GetLastError());

    static constexpr char kProbe[] = "km.version()\r\n";
    DWORD written = 0;
    if (!WriteFile(handle, kProbe, static_cast<DWORD>(sizeof(kProbe) - 1), &written, nullptr) ||
        written != sizeof(kProbe) - 1) {
        const DWORD code = GetLastError();
        return fail("MAKCU probe write failed", code ? code : ERROR_OPERATION_ABORTED);
    }
    char reply[256]{};
    DWORD received = 0;
    const BOOL read_ok = ReadFile(handle, reply, static_cast<DWORD>(sizeof(reply) - 1), &received, nullptr);
    if (!read_ok) received = 0;
    PurgeComm(handle, PURGE_RXCLEAR);
    timeouts.ReadTotalTimeoutConstant = 0;
    timeouts.WriteTotalTimeoutConstant = 50;
    SetCommTimeouts(handle, &timeouts);

    handle_ = handle;
    port_ = port;
    baud_ = baud;
    commands_sent_ = 0;
    const std::string reply_text = sanitize_reply(reply, received);
    if (!reply_text.empty() && reply_text.find("MAKCU") != std::string::npos) {
        status_ = "Connected: MAKCU verified (" + port + " @ " + std::to_string(baud) + ")";
    } else if (!reply_text.empty()) {
        status_ = "Connected: " + port + " @ " + std::to_string(baud) + " (reply: " + reply_text + ")";
    } else {
        status_ = "Connected: " + port + " @ " + std::to_string(baud) + " (no reply to km.version)";
    }
    return true;
}

void MakcuSerial::disconnect() {
    close_handle(handle_);
    status_ = "Disconnected";
}

bool MakcuSerial::send_line(std::string_view line, std::string& error) {
    error.clear();
    if (!connected()) {
        error = "MAKCU is not connected";
        return false;
    }
    if (line.empty() || line.size() > 64) {
        error = "Invalid MAKCU command length";
        return false;
    }
    DWORD written = 0;
    if (!WriteFile(handle_, line.data(), static_cast<DWORD>(line.size()), &written, nullptr) ||
        written != line.size()) {
        const DWORD code = GetLastError();
        error = win32_error("MAKCU write failed", code ? code : ERROR_OPERATION_ABORTED);
        close_handle(handle_);
        status_ = "Disconnected: " + error;
        return false;
    }
    ++commands_sent_;
    return true;
}

bool MakcuSerial::move_command(MakcuCommand command, int dx, int dy, std::string& error) {
    return send_line(format_makcu_move(command, dx, dy), error);
}
}
