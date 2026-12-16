// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
#include <windows.h>
namespace desktop {
constexpr UINT outputChanged = WM_APP + 10, transportKey = WM_APP + 11;
enum Key { Play, Pause, Next, Previous };
bool connect(HWND window);
void update(const std::wstring &title, const std::wstring &artist,
            bool playing);
void disconnect();
} // namespace desktop
