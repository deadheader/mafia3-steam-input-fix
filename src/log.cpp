#include "m3sif/log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>

namespace m3 {
namespace {

constexpr unsigned kMaxLines = 8000;  // hard cap so a bug can never fill the disk

HANDLE g_file = INVALID_HANDLE_VALUE;
SRWLOCK g_lock = SRWLOCK_INIT;
LogLevel g_level = LogLevel::Info;
ULONGLONG g_start = 0;
unsigned g_lines = 0;

void WriteRaw(const char* text, int len) {
    DWORD written = 0;
    WriteFile(g_file, text, static_cast<DWORD>(len), &written, nullptr);
}

}  // namespace

bool LogInit(const wchar_t* path, LogLevel level) {
    g_level = level;
    g_start = GetTickCount64();
    g_file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
    return g_file != INVALID_HANDLE_VALUE;
}

void LogSetLevel(LogLevel level) { g_level = level; }

bool LogEnabled(LogLevel level) {
    return g_file != INVALID_HANDLE_VALUE && static_cast<int>(level) <= static_cast<int>(g_level);
}

void Logf(LogLevel level, const char* fmt, ...) {
    if (!LogEnabled(level)) return;
    char buf[1024];
    const double t = static_cast<double>(GetTickCount64() - g_start) / 1000.0;
    static const char kTags[] = {'E', 'W', 'I', 'D'};
    int n = snprintf(buf, sizeof(buf), "[%9.3f] %c ", t, kTags[static_cast<int>(level) & 3]);
    va_list ap;
    va_start(ap, fmt);
    int m = vsnprintf(buf + n, sizeof(buf) - static_cast<size_t>(n) - 2, fmt, ap);
    va_end(ap);
    if (m < 0) m = 0;
    n += m;
    if (n > static_cast<int>(sizeof(buf)) - 2) n = static_cast<int>(sizeof(buf)) - 2;
    buf[n++] = '\r';
    buf[n++] = '\n';

    AcquireSRWLockExclusive(&g_lock);
    if (g_lines < kMaxLines) {
        WriteRaw(buf, n);
        if (++g_lines == kMaxLines) {
            static const char kEnd[] = "-- log line limit reached, logging stopped --\r\n";
            WriteRaw(kEnd, sizeof(kEnd) - 1);
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
}

}  // namespace m3
