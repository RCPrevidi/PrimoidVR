#ifndef METROID_PRIME_PORT_PORT_LOG_H
#define METROID_PRIME_PORT_PORT_LOG_H
#include <atomic>
#include <cstdarg>
#include <cstdio>

#if defined(__ANDROID__)
#include <android/log.h>

#include "port_log_file.h"
#endif

namespace PortLog {

inline std::atomic< bool > gEnabled{true};
inline void SetEnabled(bool enabled) { gEnabled.store(enabled, std::memory_order_relaxed); }
inline bool Enabled() { return gEnabled.load(std::memory_order_relaxed); }

inline void WriteV(const char* format, va_list arguments) {
  if (!Enabled())
    return;
  char buffer[2048];
  const int written = std::vsnprintf(buffer, sizeof(buffer), format, arguments);
  if (written <= 0)
    return;
#if defined(__ANDROID__)
  __android_log_write(ANDROID_LOG_INFO, "metroidprime", buffer);
  PortLogFile::Write("metroidprime", buffer);
#else
  std::fputs(buffer, stderr);
#endif
}

inline void Write(const char* format, ...) {
  if (!Enabled())
    return;
  va_list arguments;
  va_start(arguments, format);
  WriteV(format, arguments);
  va_end(arguments);
}

}

#endif
