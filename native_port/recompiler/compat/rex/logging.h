#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string>
#include <string_view>
namespace rex::logging {
inline void Write(std::string_view text) noexcept {
  if(text.empty())return;
  std::string copy(text);
  copy.push_back('\n');
  OutputDebugStringA(copy.c_str());
}
template<class... Args>
inline void Write(std::string_view format,const Args&...) noexcept {
  Write(format);
}
}
#define REXLOG_DEBUG(...) ::rex::logging::Write(__VA_ARGS__)
#define REXLOG_INFO(...) ::rex::logging::Write(__VA_ARGS__)
#define REXLOG_WARN(...) ::rex::logging::Write(__VA_ARGS__)
#define REXLOG_ERROR(...) ::rex::logging::Write(__VA_ARGS__)
