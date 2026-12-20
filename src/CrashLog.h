#pragma once
// -----------------------------------------------------------------------------
// Lightweight crash logger (pure C++17, zero raylib dependency).
// Installs signal handlers (and Win32 unhandled exception filter) to write a
// compact, heap-free diagnostic report to disk.
// -----------------------------------------------------------------------------
#include <cstdint>
#include <string>

namespace CrashLog {
    void install(const char* logPath = "saves/kronosfall_crash.log");
    void setContext(const char* zone, int phase, uint32_t seed);
    std::string formatReport(const char* reason, uint64_t code, const char* zone, int phase, uint32_t seed);
}
