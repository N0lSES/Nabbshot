// What's kept: settings, and the list of shots.
#pragma once
#include "base.h"
#include "image.h"
#include "backdrop.h"
#include "record.h"
#include "ink.h"
#include <array>
#include <nlohmann/json.hpp>
#include <map>
#include <set>

namespace nabbshot
{
using json = nlohmann::json;
struct Keys { UINT vk = 0, mod = 0; bool operator== (const Keys&) const = default; };
std::wstring keysName (Keys); // "Ctrl + Print Screen"
std::wstring keysShort (Keys); // "Ctrl PrtSc"
inline const char* const ACTIONS[] = {"area", "window", "screen", "again", "timer", "pin", "shots", "text", "scroll", "colour", "record"};
inline constexpr int KEYS = 11;

struct Steps // a button of your own: what it does, one thing after the other
{
	std::wstring name; Keys keys; std::vector<std::string> what; // from STEPS. "group:Name" puts it in that collection
};
inline const char* const STEPS[] = {"area", "window", "screen", "again", "draw", "hide", "backdrop", "text", "copy", "save", "pin", "friend", "nabbit"}; // the first four take the picture
inline bool takes (const std::string& s) { return std::find (STEPS, STEPS + 4, s) != STEPS + 4; }
bool goodStep (const std::string&);

struct Settings
{
	Keys keys[KEYS] = {{VK_SNAPSHOT, 0}, {VK_SNAPSHOT, MOD_ALT}, {VK_SNAPSHOT, MOD_SHIFT}, {VK_SNAPSHOT, MOD_CONTROL}, {}, {}, {}, {}, {}, {}, {}};
	bool copy = true, keepCopies = false, preview = true, sound = false, magnifier = true, pointer = false, hdr = true, startup = true, welcomed = false, words = true;
	Kind kind = Kind::webp; std::wstring folder, name = L"{app} {date} {time}";
	int colour = 0xFF2A1F, brush = 0, shape = 0; std::array<float, (size_t)Sized::count> sizes {4, 24, 24, 20, 90, 62, 28, 96}; bool speed = false, follow = true, bold = true, slant = false; std::wstring font, sticker = L"*tick"; std::vector<std::wstring> stickers; std::vector<uint32_t> own; Box last; Backdrop drop; std::vector<Backdrop> looks; std::vector<uint32_t> taken; int format = 0; bool translate = false; std::string language = "en"; std::vector<Steps> buttons; std::vector<std::string> groups; Recording record; int fit = 10; bool gif = false;
	json toJson () const; void fromJson (const json&);
};
struct Entry { std::string id, title, app, kind; int64_t at = 0; int w = 0, h = 0; std::wstring file; int64_t until = 0; bool star = false; std::vector<std::string> groups; double length = 0; bool clip () const { return length > 0; } bool in (const std::string& g) const { return std::find (groups.begin (), groups.end (), g) != groups.end (); } }; // file: its name in the folder; at: seconds since 1970; until: a temporary copy, and when it goes (0: kept)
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
	Entry add (const std::wstring& app, const std::wstring& title, const std::string& kind, int w, int h, bool temporary = false);
	Entry settle (const std::string& id); // a temporary copy that's to be kept: the same, with its place among the others
	void stay (const std::string& id); // half an hour from now
	bool expire (int64_t now); // temporary copies whose time is up are deleted. True if there were any
	bool waiting () const { for (const auto& e : list) if (e.until) return true; return false; }
	static constexpr int64_t HALF_HOUR = 1800; static const wchar_t* const TEMP; static int64_t clock ();
	void change (const Entry&);
	Entry addClip (Entry, const fs::path& folder, const wchar_t* ending); // a video: where it'll go in that folder, an address of its own
	void hold (Entry); // one whose file is there already
	bool isDraft (const Entry& e) const { return e.clip () && fs::path (e.file).parent_path ().parent_path () == drafts; } fs::path drafts; // recordings that haven't been saved yet, each in a folder of its own
	bool group (const std::string& name); // a new collection. False if it can't be called that
	bool regroup (const std::string& name, const std::string& to); // called something else, or gone (its shots stay)
	void place (const std::string& id, const std::string& name, bool in_);
	const Entry* find (const std::string& id) const;
	void drop (const std::string& id, bool keepNote = true);
	void look (); // what's really in the folder: shots moved in or away by hand
	const std::vector<Entry>& all () const { return list; } // newest first
	static const wchar_t* ending (Kind k) { return k == Kind::webp ? L".webp" : k == Kind::png ? L".png" : L".jpg"; }
	// The words in each kept shot, so it can be found by them
	void learn (const std::string& id, const std::wstring& words); bool known (const std::string& id) const { return said.count (id) != 0; } std::vector<std::string> saying (const std::wstring& word) const; void forget ();
	const fs::path data; std::set<std::string> writing; // (those whose files are on their way)
private:
	fs::path home; std::vector<Entry> list; int made = 0;
	std::map<std::string, std::wstring> said; void keepWords () const;
	void keepList () const; std::wstring freeName (const std::wstring& name, const wchar_t* end, const std::wstring& in) const;
};
} // namespace nabbshot
