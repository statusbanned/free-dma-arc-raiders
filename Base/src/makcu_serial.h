// C++20, Windows x64, BasePanel: MAKCU USB serial (COM) transport.
#pragma once
#include <Windows.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "makcu_protocol.h"

namespace base {
// Enumerates COM ports currently listed by Windows (HKLM\HARDWARE\DEVICEMAP\SERIALCOMM),
// sorted by COM number.
std::vector<std::string> list_com_ports();

class MakcuSerial {
public:
    MakcuSerial() = default;
    ~MakcuSerial();
    MakcuSerial(const MakcuSerial&) = delete;
    MakcuSerial& operator=(const MakcuSerial&) = delete;

    // Opens \\.\<port> with 8N1 and no flow control, probes km.version() and keeps the
    // handle open. Only one process may own the COM port at a time.
    bool connect(const std::string& port, unsigned baud, std::string& error);
    void disconnect();
    bool connected() const { return handle_ != INVALID_HANDLE_VALUE; }
    const std::string& status() const { return status_; }
    const std::string& port() const { return port_; }
    unsigned baud() const { return baud_; }
    // Sends a complete CRLF-terminated command. On write failure the port is closed
    // so the caller cannot keep issuing moves to a dead device.
    bool send_line(std::string_view line, std::string& error);
    bool move_command(MakcuCommand command, int dx, int dy, std::string& error);
    std::uint64_t commands_sent() const { return commands_sent_; }

private:
    HANDLE handle_{INVALID_HANDLE_VALUE};
    std::string port_;
    unsigned baud_{};
    std::string status_{"Disconnected"};
    std::uint64_t commands_sent_{};
};
}
