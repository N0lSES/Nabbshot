// Your shots and Settings: a window whose pages (ui/) are drawn by the browser part Windows comes with.
#pragma once
#include "store.h"

namespace nabbshot::web
{
struct Host
{
	std::function<void (const json&)> heard;
	std::function<std::vector<uint8_t> (const std::string& id, std::wstring& type)> picture;
	fs::path cache;
	std::vector<std::pair<std::wstring, fs::path>> folders; // names the page can play videos from: https://name/
};
void open (Host, const std::wstring& page); // "shots" or "settings". It's made when opened and gone when closed.
void send (const json&);
bool isOpen ();
HWND window ();
void hide (bool);
void close ();
void pictures (const fs::path& folder, std::function<void (int)> done); // the build's own check: how each page looks
} // namespace nabbshot::web
