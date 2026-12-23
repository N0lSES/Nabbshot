// What's kept: settings, and the list of shots.
#pragma once
#include "base.h"
#include "image.h"
#include <nlohmann/json.hpp>
#include <set>

namespace nabbshot
{
using json = nlohmann::json;
struct Keys { UINT vk = 0, mod = 0; bool operator== (const Keys&) const = default; };
std::wstring keysName (Keys); // "Ctrl + Print Screen"
std::wstring keysShort (Keys); // "Ctrl PrtSc"
inline const char* const ACTIONS[] = {"area", "window", "screen", "again", "timer", "pin", "shots"};

struct Settings
{
	Keys keys[7] = {{VK_SNAPSHOT, 0}, {VK_SNAPSHOT, MOD_ALT}, {VK_SNAPSHOT, MOD_SHIFT}, {VK_SNAPSHOT, MOD_CONTROL}, {}, {}, {}};
	bool copy = true, save = true, preview = true, sound = false, magnifier = true, pointer = false, hdr = true, startup = true, welcomed = false;
	Kind kind = Kind::small; std::wstring folder, name = L"{app} {date} {time}";
	int tool = 3, colour = 0xFF2A1F, size = 1; Box last;
	json toJson () const; void fromJson (const json&);
};
struct Entry { std::string id, title, app, kind; int64_t at = 0; int w = 0, h = 0; std::wstring file; }; // file: its name in the folder; at: seconds since 1970
std::wstring fileName (const std::wstring& pattern, const std::wstring& app, const std::wstring& title, const SYSTEMTIME&, int w, int h);

class Store
{
public:
	Store (fs::path data, fs::path pictures);
	Settings set;
	fs::path folder () const { return set.folder.empty () ? home : fs::path (set.folder); }
	fs::path at (const Entry& e) const { return fs::path (e.file).is_absolute () ? fs::path (e.file) : folder () / e.file; }
	void keep () const; // the settings
	// Where a new shot will go, and that it's there. The picture itself is written by the caller.
	Entry add (const std::wstring& app, const std::wstring& title, const std::string& kind, int w, int h);
	void change (const Entry&);
	const Entry* find (const std::string& id) const;
	void drop (const std::string& id, bool keepNote = true);
	void look (); // what's really in the folder: shots moved in or away by hand
	const std::vector<Entry>& all () const { return list; } // newest first
	static const wchar_t* ending (Kind k) { return k == Kind::small ? L".webp" : k == Kind::png ? L".png" : L".jpg"; }
	const fs::path data; std::set<std::string> writing; // (those whose files are on their way)
private:
	fs::path home; std::vector<Entry> list; int made = 0;
	void keepList () const;
};
} // namespace nabbshot
