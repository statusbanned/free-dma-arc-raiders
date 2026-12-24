// C++20, Windows x64, BasePanel: diagnostic file log and crash handler (no secrets are logged).
#pragma once
#include <string>

namespace diag {

// Opens <directory>\basepanel.log (rotating if larger than 4 MiB) and
// <directory>\basepanel-crash.log for exception events. Safe to call once at startup.
void init(const std::wstring& directory);
void shutdown();

void info(const char* format, ...);
void warn(const char* format, ...);
void error(const char* format, ...);

// Installs a vectored (first-chance) and an unhandled exception filter that append
// exception details to basepanel-crash.log and try to write a minidump next to it.
void install_crash_handler();

} // namespace diag
