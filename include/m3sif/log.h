#pragma once

namespace m3 {

enum class LogLevel : int { Error = 0, Warn = 1, Info = 2, Debug = 3 };

// Opens (truncates) the log file. Returns false if it cannot be created.
bool LogInit(const wchar_t* path, LogLevel level);
void LogSetLevel(LogLevel level);
bool LogEnabled(LogLevel level);

#if defined(__GNUC__)
__attribute__((format(gnu_printf, 2, 3)))
#endif
void Logf(LogLevel level, const char* fmt, ...);

}  // namespace m3

#define M3_ERR(...) ::m3::Logf(::m3::LogLevel::Error, __VA_ARGS__)
#define M3_WARN(...) ::m3::Logf(::m3::LogLevel::Warn, __VA_ARGS__)
#define M3_INFO(...) ::m3::Logf(::m3::LogLevel::Info, __VA_ARGS__)
#define M3_DBG(...) ::m3::Logf(::m3::LogLevel::Debug, __VA_ARGS__)
