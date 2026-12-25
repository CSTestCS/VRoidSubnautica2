#pragma once
#include <string>
void logf(const char* fmt, ...) __attribute__((format(gnu_printf, 1, 2)));  // VRoidAvatar.log next to the DLL
std::wstring wide(const std::string& utf8);
std::string utf8(const std::wstring& w);
