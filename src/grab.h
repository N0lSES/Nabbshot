// Taking the picture: every screen at once, and which windows were on it.
#pragma once
#include "base.h"

namespace nabbshot
{
struct Monitor { Box box; float scale = 1; bool main = false, hdr = false; HMONITOR h = nullptr; };
struct Window { Box box; std::wstring title, app; std::vector<Box> parts; HWND h = nullptr; }; // front to back
struct Desk // what the screens showed. Boxes are counted from its top left corner.
{
	Picture image; int x = 0, y = 0; // where that corner is, to Windows
	std::vector<Monitor> monitors; std::vector<Window> windows; int front = -1; // the window in use
	const Monitor& monitorAt (int, int) const;
	const Window* windowAt (int, int) const;
};
Desk grab (bool pointer, bool hdr);
std::vector<Monitor> monitors ();
std::wstring programName (HWND);
} // namespace nabbshot
