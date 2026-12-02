#pragma once
//
// Логирование сервера: один printf-подобный помощник на весь проект.
//
#include <cstdarg>
#include <cstdio>

namespace gmp {

/// Пишет строку в консоль сервера. Потокобезопасность обеспечивает stdout.
inline void Log(const char* format, ...) {
    va_list args;
    va_start(args, format);
    std::vprintf(format, args);
    std::printf("\n");
    std::fflush(stdout);
    va_end(args);
}

}  // namespace gmp
