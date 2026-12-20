#include "CrashLog.h"

#include <atomic>
#include <csignal>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
#else
  #include <ctime>
  #include <fcntl.h>
  #include <unistd.h>
#endif

namespace CrashLog {

namespace {
constexpr size_t kMaxPathLen = 512;
constexpr size_t kMaxZoneLen = 64;
constexpr size_t kReportBufLen = 512;

char g_logPath[kMaxPathLen] = "saves/kronosfall_crash.log";
char g_zone[kMaxZoneLen] = "unknown";
std::atomic<int> g_phase{0};
std::atomic<uint32_t> g_seed{0};
std::atomic<bool> g_installed{false};

void safeCopy(char* dst, size_t cap, const char* src) {
    if (cap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0;
    while (i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

void appendChar(char* buf, size_t& pos, size_t cap, char c) {
    if (pos + 1 < cap) {
        buf[pos++] = c;
        buf[pos] = '\0';
    }
}

void appendStr(char* buf, size_t& pos, size_t cap, const char* s) {
    if (!s) s = "";
    for (size_t i = 0; s[i] != '\0' && pos + 1 < cap; ++i) {
        buf[pos++] = s[i];
    }
    if (cap > 0) buf[pos] = '\0';
}

void appendUInt(char* buf, size_t& pos, size_t cap, uint64_t value) {
    char tmp[24];
    size_t n = 0;
    do {
        tmp[n++] = static_cast<char>('0' + (value % 10u));
        value /= 10u;
    } while (value != 0u && n < sizeof(tmp));
    while (n > 0) {
        appendChar(buf, pos, cap, tmp[--n]);
    }
}

void appendInt(char* buf, size_t& pos, size_t cap, int64_t value) {
    if (value < 0) {
        appendChar(buf, pos, cap, '-');
        // Avoid signed overflow on INT64_MIN
        const uint64_t mag = static_cast<uint64_t>(-(value + 1)) + 1u;
        appendUInt(buf, pos, cap, mag);
    } else {
        appendUInt(buf, pos, cap, static_cast<uint64_t>(value));
    }
}

void appendHex(char* buf, size_t& pos, size_t cap, uint64_t value) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    char tmp[16];
    size_t n = 0;
    do {
        tmp[n++] = kHex[value & 0xFu];
        value >>= 4;
    } while (value != 0u && n < sizeof(tmp));
    appendStr(buf, pos, cap, "0x");
    while (n > 0) {
        appendChar(buf, pos, cap, tmp[--n]);
    }
}

size_t buildReportBuffer(
    char* buf,
    size_t cap,
    const char* reason,
    uint64_t code,
    const char* zone,
    int phase,
    uint32_t seed,
    bool includeTimestamp,
    const char* tsLabel,
    uint64_t tsValue
) {
    if (cap == 0) return 0;
    size_t pos = 0;
    buf[0] = '\0';

    appendStr(buf, pos, cap, "KRONOSFALL 1.0 CRASH REPORT\n");
    if (includeTimestamp && tsLabel) {
        appendStr(buf, pos, cap, tsLabel);
        appendChar(buf, pos, cap, '=');
        appendUInt(buf, pos, cap, tsValue);
        appendChar(buf, pos, cap, '\n');
    }
    appendStr(buf, pos, cap, "reason=");
    appendStr(buf, pos, cap, (reason && reason[0] != '\0') ? reason : "unknown");
    appendChar(buf, pos, cap, '\n');

    appendStr(buf, pos, cap, "code=");
    appendUInt(buf, pos, cap, code);
    appendStr(buf, pos, cap, " (");
    appendHex(buf, pos, cap, code);
    appendStr(buf, pos, cap, ")\n");

    appendStr(buf, pos, cap, "zone=");
    appendStr(buf, pos, cap, (zone && zone[0] != '\0') ? zone : "unknown");
    appendChar(buf, pos, cap, '\n');

    appendStr(buf, pos, cap, "phase=");
    appendInt(buf, pos, cap, static_cast<int64_t>(phase));
    appendChar(buf, pos, cap, '\n');

    appendStr(buf, pos, cap, "seed=");
    appendUInt(buf, pos, cap, static_cast<uint64_t>(seed));
    appendChar(buf, pos, cap, '\n');

    return pos;
}

void writeCrashFile(const char* reason, uint64_t code) {
    char report[kReportBufLen];

#ifdef _WIN32
    const char* tsLabel = "tick_ms";
    const uint64_t tsValue = static_cast<uint64_t>(GetTickCount64());
#else
    const char* tsLabel = "unix_time";
    uint64_t tsValue = 0;
    struct timespec ts {};
    if (clock_gettime(CLOCK_REALTIME, &ts) == 0 && ts.tv_sec >= 0) {
        tsValue = static_cast<uint64_t>(ts.tv_sec);
    }
#endif

    const size_t len = buildReportBuffer(
        report,
        sizeof(report),
        reason,
        code,
        g_zone,
        g_phase.load(std::memory_order_relaxed),
        g_seed.load(std::memory_order_relaxed),
        true,
        tsLabel,
        tsValue
    );

    if (len == 0 || g_logPath[0] == '\0') return;

#ifdef _WIN32
    HANDLE hFile = CreateFileA(
        g_logPath,
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (hFile != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(hFile, report, static_cast<DWORD>(len), &written, nullptr);
        static constexpr char kSep[] = "---\n";
        WriteFile(hFile, kSep, static_cast<DWORD>(sizeof(kSep) - 1), &written, nullptr);
        CloseHandle(hFile);
    }
#else
    const int fd = ::open(g_logPath, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        ssize_t ignored = ::write(fd, report, len);
        static constexpr char kSep[] = "---\n";
        ignored = ::write(fd, kSep, sizeof(kSep) - 1);
        (void)ignored;
        ::close(fd);
    }
#endif
}

const char* signalReason(int sig) {
    switch (sig) {
        case SIGSEGV: return "SIGSEGV";
        case SIGABRT: return "SIGABRT";
        case SIGFPE:  return "SIGFPE";
        case SIGILL:  return "SIGILL";
        default:      return "SIGNAL";
    }
}

void handleSignal(int sig) {
    writeCrashFile(signalReason(sig), static_cast<uint64_t>(sig));
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

#ifdef _WIN32
LONG WINAPI handleUnhandledException(EXCEPTION_POINTERS* info) {
    const uint64_t code = (info && info->ExceptionRecord)
        ? static_cast<uint64_t>(info->ExceptionRecord->ExceptionCode)
        : 0u;
    writeCrashFile("SEH", code);
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

} // namespace

void install(const char* logPath) {
    const char* target = (logPath && logPath[0] != '\0')
        ? logPath
        : "saves/kronosfall_crash.log";
    safeCopy(g_logPath, sizeof(g_logPath), target);

    std::error_code ec;
    const std::filesystem::path p(g_logPath);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }

    std::signal(SIGSEGV, handleSignal);
    std::signal(SIGABRT, handleSignal);
    std::signal(SIGFPE,  handleSignal);
    std::signal(SIGILL,  handleSignal);

#ifdef _WIN32
    SetUnhandledExceptionFilter(handleUnhandledException);
#endif

    g_installed.store(true, std::memory_order_release);
}

void setContext(const char* zone, int phase, uint32_t seed) {
    safeCopy(g_zone, sizeof(g_zone), (zone && zone[0] != '\0') ? zone : "unknown");
    g_phase.store(phase, std::memory_order_relaxed);
    g_seed.store(seed, std::memory_order_relaxed);
}

std::string formatReport(const char* reason, uint64_t code, const char* zone, int phase, uint32_t seed) {
    char report[kReportBufLen];
    const size_t len = buildReportBuffer(
        report,
        sizeof(report),
        reason,
        code,
        zone,
        phase,
        seed,
        false,
        nullptr,
        0u
    );
    return std::string(report, len);
}

} // namespace CrashLog
