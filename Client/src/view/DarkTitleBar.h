#pragma once

// Ciemny pasek tytułu okna (Windows 10 20H1+ / Windows 11).
// Na starszych systemach wywołanie po prostu nic nie zmienia.

#include <QWidget>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

inline void set_dark_title_bar(QWidget* widget)
{
#ifdef _WIN32
	if (widget == nullptr)
		return;
	BOOL dark = TRUE;
	HWND hwnd = (HWND)widget->winId();
	// 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (nowsze Windowsy), 19 = to samo w starszych wersjach Windows 10
	if (FAILED(DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark))))
		DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
#else
	(void)widget;
#endif
}
