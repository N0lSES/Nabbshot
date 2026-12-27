#include "store.h"
#include "net.h"
#include <algorithm>
#include <chrono>
#include <cwctype>
#include <set>

namespace nabbshot
{
static std::wstring keyName (UINT v, bool brief)
{
	if (v == VK_SNAPSHOT) return brief ? L"PrtSc" : L"Print Screen";
	if (v >= VK_F1 && v <= VK_F24) return L"F" + std::to_wstring (v - VK_F1 + 1);
	if ((v >= '0' && v <= '9') || (v >= 'A' && v <= 'Z')) return std::wstring (1, (wchar_t)v);
	static const std::pair<UINT, const wchar_t*> N[] = {{VK_INSERT, L"Insert"}, {VK_DELETE, L"Delete"}, {VK_HOME, L"Home"}, {VK_END, L"End"}, {VK_PRIOR, L"Page Up"}, {VK_NEXT, L"Page Down"}, {VK_PAUSE, L"Pause"}, {VK_SCROLL, L"Scroll Lock"}, {VK_SPACE, L"Space"}, {VK_LEFT, L"Left"}, {VK_RIGHT, L"Right"}, {VK_UP, L"Up"}, {VK_DOWN, L"Down"}};
	for (const auto& [k, n] : N) if (k == v) return n;
	if (v >= VK_NUMPAD0 && v <= VK_NUMPAD9) return L"Num " + std::to_wstring (v - VK_NUMPAD0);
	wchar_t t[64] = L""; GetKeyNameTextW ((LONG)(MapVirtualKeyW (v, MAPVK_VK_TO_VSC) << 16), t, 64); return *t ? t : L"Key " + std::to_wstring (v);
}
static std::wstring together (Keys k, const wchar_t* plus, bool brief)
{
	if (!k.vk) return {};
	std::wstring r; for (const auto& [m, n] : {std::pair {MOD_WIN, L"Win"}, {MOD_CONTROL, L"Ctrl"}, {MOD_ALT, L"Alt"}, {MOD_SHIFT, L"Shift"}}) if (k.mod & (UINT)m) r += std::wstring (n) + plus;
	return r + keyName (k.vk, brief);
}
std::wstring keysName (Keys k) { return k.vk ? together (k, L" + ", false) : L"Not set"; }
std::wstring keysShort (Keys k) { return together (k, L" ", true); }

bool goodStep (const std::string& s) { return std::find (std::begin (STEPS), std::end (STEPS), s) != std::end (STEPS) || (s.rfind ("group:", 0) == 0 && s.size () > 6 && s.size () < 200); }
static bool readKeys (const json& q, Keys& k) { if (!q.is_array () || q.size () != 2 || !q[0].is_number_unsigned () || !q[1].is_number_unsigned ()) return false; const auto v = q[0].get<uint64_t> (), m = q[1].get<uint64_t> (); if (v >= 256 || m >= 16) return false; k = {(UINT)v, (UINT)m}; return true; }
static std::vector<uint32_t> readColours (const json& j, size_t most) { std::vector<uint32_t> v; for (const auto& c : j) if (c.is_number_unsigned () && c.get<uint64_t> () <= 0xFFFFFF && v.size () < most) v.push_back (c.get<uint32_t> ()); return v; }
json Settings::toJson () const
{
	json k = json::object (); for (int i = 0; i < KEYS; i++) k[ACTIONS[i]] = {keys[i].vk, keys[i].mod};
	json b = json::array (); for (const auto& x : buttons) b.push_back ({{"name", utf8 (x.name)}, {"keys", {x.keys.vk, x.keys.mod}}, {"what", x.what}});
	json l = json::array (); for (const auto& x : looks) l.push_back (x.toJson ());
	return {{"keys", k}, {"copy", copy}, {"keepCopies", keepCopies}, {"preview", preview}, {"sound", sound}, {"magnifier", magnifier}, {"pointer", pointer}, {"hdr", hdr}, {"startup", startup}, {"welcomed", welcomed}, {"kind", (int)kind}, {"folder", utf8 (folder)}, {"name", utf8 (name)}, {"colour", colour}, {"sizes", sizes}, {"brush", brush}, {"speed", speed}, {"follow", follow}, {"font", utf8 (font)}, {"bold", bold}, {"slant", slant}, {"shape", shape}, {"sticker", utf8 (sticker)}, {"stickers", [&] { json v = json::array (); for (const auto& x : stickers) v.push_back (utf8 (x)); return v; } ()}, {"own", own}, {"words", words}, {"drop", drop.toJson ()}, {"looks", l}, {"taken", taken}, {"format", format}, {"translate", translate}, {"language", language}, {"buttons", b}, {"groups", groups}, {"record", {{"pc", record.pc}, {"mic", record.mic}, {"clicks", record.clicks}, {"keys", record.keys}, {"zoom", record.zoom}, {"fps", record.fps}}}, {"fit", fit}, {"gif", gif}, {"last", {last.x, last.y, last.w, last.h}}};
}
void Settings::fromJson (const json& j)
{
	if (!j.is_object ()) return;
	const auto flag = [&] (const char* n, bool& b) { if (const auto i = j.find (n); i != j.end () && i->is_boolean ()) b = i->get<bool> (); };
	const auto num = [&] (const char* n, int lo, int hi, int& v) { if (const auto i = j.find (n); i != j.end () && i->is_number_integer ()) { const auto x = i->get<int64_t> (); if (x >= lo && x <= hi) v = (int)x; } };
	const auto text = [&] (const char* n, std::wstring& s) { if (const auto i = j.find (n); i != j.end () && i->is_string ()) s = wide (i->get<std::string> ()); };
	flag ("copy", copy); flag ("keepCopies", keepCopies); flag ("preview", preview); flag ("sound", sound); flag ("magnifier", magnifier); flag ("pointer", pointer); flag ("hdr", hdr); flag ("startup", startup); flag ("welcomed", welcomed); flag ("words", words); if (const auto i = j.find ("drop"); i != j.end ()) drop.fromJson (*i); if (const auto i = j.find ("looks"); i != j.end () && i->is_array ()) { looks.clear (); for (const auto& x : *i) if (looks.size () < 6) { looks.emplace_back (); looks.back ().fromJson (x); } }
	int k = (int)kind; num ("kind", 0, 2, k); kind = (Kind)k; num ("colour", 0, 0xFFFFFF, colour); num ("brush", 0, (int)Brush::count - 1, brush); num ("shape", 0, (int)Cut::count - 1, shape); flag ("speed", speed); flag ("follow", follow); flag ("bold", bold); flag ("slant", slant); text ("font", font); text ("sticker", sticker); if (font.size () > 80) font.clear (); if (const auto i = j.find ("sizes"); i != j.end () && i->is_array ()) for (size_t n = 0; n < i->size () && n < sizes.size (); n++) if ((*i)[n].is_number ()) { const auto& z = rangeOf ((Sized)n); sizes[n] = std::clamp ((*i)[n].get<float> (), z.least, z.most); } if (const auto i = j.find ("stickers"); i != j.end () && i->is_array ()) { stickers.clear (); for (const auto& x : *i) if (x.is_string () && stickers.size () < 29) stickers.push_back (wide (x.get<std::string> ())); } text ("folder", folder); text ("name", name);
	if (!folder.empty () && !fs::path (folder).is_absolute ()) folder.clear ();
	if (const auto i = j.find ("last"); i != j.end () && i->is_array () && i->size () == 4) { bool ok = true; int v[4] {}; for (int n = 0; n < 4; n++) if ((*i)[(size_t)n].is_number_integer ()) v[n] = (*i)[(size_t)n].get<int> (); else ok = false; if (ok) last = {v[0], v[1], v[2], v[3]}; }
	if (const auto i = j.find ("own"); i != j.end () && i->is_array ()) own = readColours (*i, 4);
	if (const auto i = j.find ("taken"); i != j.end () && i->is_array ()) taken = readColours (*i, 12);
	num ("format", 0, 2, format); num ("fit", 0, 5000, fit); flag ("gif", gif); if (const auto i = j.find ("record"); i != j.end () && i->is_object ()) { const auto f = [&] (const char* n, bool& b) { if (const auto q = i->find (n); q != i->end () && q->is_boolean ()) b = q->get<bool> (); }; f ("pc", record.pc); f ("mic", record.mic); f ("clicks", record.clicks); f ("keys", record.keys); f ("zoom", record.zoom); if (const auto q = i->find ("fps"); q != i->end () && *q == 30) record.fps = 30; } flag ("translate", translate); if (const auto i = j.find ("language"); i != j.end () && i->is_string ()) for (const auto& [code, name_] : LANGUAGES) if (*i == code) language = code;
	if (const auto i = j.find ("groups"); i != j.end () && i->is_array ()) { groups.clear (); for (const auto& g : *i) if (g.is_string () && !g.get<std::string> ().empty () && groups.size () < 100) groups.push_back (g.get<std::string> ()); }
	if (const auto i = j.find ("buttons"); i != j.end () && i->is_array ()) { buttons.clear (); for (const auto& b : *i) if (b.is_object () && buttons.size () < 6) { Steps x; if (const auto n = b.find ("name"); n != b.end () && n->is_string ()) x.name = wide (n->get<std::string> ()); if (const auto n = b.find ("keys"); n != b.end ()) readKeys (*n, x.keys); if (const auto n = b.find ("what"); n != b.end () && n->is_array ()) for (const auto& w : *n) if (w.is_string () && goodStep (w.get<std::string> ()) && x.what.size () < 12) x.what.push_back (w.get<std::string> ()); buttons.push_back (std::move (x)); } }
	if (const auto i = j.find ("keys"); i != j.end () && i->is_object ()) for (int n = 0; n < KEYS; n++) if (const auto q = i->find (ACTIONS[n]); q != i->end ()) readKeys (*q, keys[n]);
}

std::wstring fileName (const std::wstring& pattern, const std::wstring& app, const std::wstring& title, const SYSTEMTIME& t, int w, int h)
{
	wchar_t d[16], c[16]; swprintf (d, 16, L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay); swprintf (c, 16, L"%02d.%02d.%02d", t.wHour, t.wMinute, t.wSecond);
	const std::pair<const wchar_t*, std::wstring> put[] = {{L"{app}", app.empty () ? L"Screen" : app}, {L"{title}", title.empty () ? app.empty () ? L"Screen" : app : title}, {L"{date}", d}, {L"{time}", c}, {L"{width}", std::to_wstring (w)}, {L"{height}", std::to_wstring (h)}};
	std::wstring r; for (size_t i = 0; i < pattern.size ();) { bool hit = false; for (const auto& [k, v] : put) if (pattern.compare (i, wcslen (k), k) == 0) { r += v; i += wcslen (k); hit = true; break; } if (!hit) r += pattern[i++]; }
	for (auto& x : r) if (x < 32 || wcschr (L"<>:\"/\\|?*", x)) x = L' ';
	std::wstring o; for (const wchar_t x : r) if (x != L' ' || (!o.empty () && o.back () != L' ')) o += x;
	if (o.size () > 120) o.resize (120);
	if (!o.empty () && o.back () >= 0xD800 && o.back () < 0xDC00) o.pop_back (); // (not half a letter)
	while (!o.empty () && (o.back () == L' ' || o.back () == L'.')) o.pop_back ();
	static const std::set<std::wstring> no {L"CON", L"PRN", L"AUX", L"NUL", L"COM1", L"COM2", L"COM3", L"COM4", L"LPT1", L"LPT2", L"LPT3"}; std::wstring up = o; for (auto& x : up) x = (wchar_t)towupper (x);
	return o.empty () || no.count (up) ? L"Shot " + std::wstring (d) + L" " + c : o;
}

static json load (const fs::path& p) { const auto d = readFile (p); return json::parse (d.begin (), d.end (), nullptr, false); }
static void put (const fs::path& p, const json& j) { const auto s = j.dump (1, '\t', false, json::error_handler_t::replace); writeFile (p, {s.begin (), s.end ()}); }
Store::Store (fs::path d, fs::path h) : data (std::move (d)), home (std::move (h))
{
	if (const auto j = load (data / L"settings.json"); !j.is_discarded ()) set.fromJson (j);
	if (const auto w = load (data / L"words.json"); w.is_object ()) for (const auto& [id, t] : w.items ()) if (t.is_string ()) said[id] = wide (t.get<std::string> ());
	const auto j = load (data / L"shots.json"); if (!j.is_array ()) return;
	for (const auto& e : j) try { Entry x {e.at ("id"), e.value ("title", ""), e.value ("app", ""), e.value ("kind", ""), e.at ("at"), e.value ("w", 0), e.value ("h", 0), wide (e.at ("file").get<std::string> ()), e.value ("until", (int64_t)0)}; x.star = e.value ("star", false); x.length = e.value ("length", 0.0); if (const auto g = e.find ("groups"); g != e.end () && g->is_array ()) for (const auto& n : *g) if (n.is_string ()) x.groups.push_back (n); if (!x.id.empty () && !x.file.empty ()) list.push_back (std::move (x)); } catch (const json::exception&) { /* a line that makes no sense is left out */ }
}
void Store::keep () const { put (data / L"settings.json", set.toJson ()); }
void Store::keepWords () const { json j = json::object (); for (const auto& [id, t] : said) j[id] = utf8 (t); put (data / L"words.json", j); }
static std::wstring lower (std::wstring t) { if (!t.empty ()) CharLowerBuffW (t.data (), (DWORD)t.size ()); return t; }
void Store::learn (const std::string& id, const std::wstring& t) { if (!find (id)) return; std::wstring w = lower (t); for (auto& c : w) if (c < 32) c = L' '; if (w.size () > 6000) w.resize (6000); said[id] = w; std::erase_if (said, [this] (const auto& x) { return !find (x.first); }); keepWords (); }
void Store::forget () { said.clear (); keepWords (); }
std::vector<std::string> Store::saying (const std::wstring& word) const { std::vector<std::string> v; const std::wstring w = lower (word); if (w.empty ()) return v; for (const auto& [id, t] : said) if (t.find (w) != std::wstring::npos) v.push_back (id); return v; }
void Store::keepList () const { json j = json::array (); for (const auto& e : list) j.push_back ({{"id", e.id}, {"title", e.title}, {"app", e.app}, {"kind", e.kind}, {"at", e.at}, {"w", e.w}, {"h", e.h}, {"file", utf8 (e.file)}}); for (size_t i = 0; i < list.size (); i++) { if (list[i].until) j[i]["until"] = list[i].until; if (list[i].star) j[i]["star"] = true; if (list[i].length > 0) j[i]["length"] = list[i].length; if (!list[i].groups.empty ()) j[i]["groups"] = list[i].groups; } put (data / L"shots.json", j); }
const wchar_t* const Store::TEMP = L"Temp Copies";
int64_t Store::clock () { return std::chrono::duration_cast<std::chrono::seconds> (std::chrono::system_clock::now ().time_since_epoch ()).count (); }
std::wstring Store::freeName (const std::wstring& name, const wchar_t* end, const std::wstring& in) const
{
	std::error_code no; const auto taken = [&] (const std::wstring& n) { if (fs::exists (folder () / n, no)) return true; for (const auto& e : list) if (_wcsicmp (e.file.c_str (), n.c_str ()) == 0) return true; return false; };
	std::wstring f = in + name + end; for (int i = 2; taken (f); i++) f = in + name + L" (" + std::to_wstring (i) + L")" + end;
	return f;
}
Entry Store::add (const std::wstring& app, const std::wstring& title, const std::string& kind, int w, int h, bool temporary)
{
	SYSTEMTIME t; GetLocalTime (&t); const auto now = std::chrono::system_clock::now ().time_since_epoch (); const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds> (now).count ();
	Entry e {std::to_string (ms) + "-" + std::to_string (++made), utf8 (title), utf8 (app), kind, ms / 1000, w, h, freeName (fileName (set.name, app, title, t, w, h), ending (set.kind), temporary ? std::wstring (TEMP) + L"\\" : L""), temporary ? ms / 1000 + HALF_HOUR : 0};
	list.insert (list.begin (), e); keepList (); return e;
}
Entry Store::settle (const std::string& id)
{
	const Entry* had = find (id); if (!had) return {}; Entry e = *had; if (!e.until) return e;
	const fs::path f = e.file; e.file = freeName (f.stem ().wstring (), f.extension ().c_str (), L""); e.until = 0; change (e); return e;
}
void Store::stay (const std::string& id) { if (const Entry* had = find (id); had && had->until) { Entry e = *had; e.until = clock () + HALF_HOUR; change (e); } }
void Store::hold (Entry e) { if (e.id.empty ()) e.id = std::to_string (clock ()) + "-r" + std::to_string (++made); if (!e.at) e.at = clock (); list.insert (list.begin (), std::move (e)); keepList (); }
Entry Store::addClip (Entry e, const fs::path& in, const wchar_t* end)
{
	SYSTEMTIME t; GetLocalTime (&t); e.id = std::to_string (clock ()) + "-v" + std::to_string (++made); e.at = clock (); const std::wstring name = fileName (set.name, wide (e.app), wide (e.title), t, e.w, e.h); std::error_code no; e.file = (in / (name + end)).wstring (); const auto taken = [&] { if (fs::exists (e.file, no)) return true; for (const auto& x : list) if (_wcsicmp (x.file.c_str (), e.file.c_str ()) == 0) return true; return false; };
	for (int i = 2; taken (); i++) e.file = (in / (name + L" (" + std::to_wstring (i) + L")" + end)).wstring (); return e;
}
bool Store::expire (int64_t now)
{
	std::vector<std::string> gone; std::error_code no;
	for (const auto& e : list) if (e.until && !writing.count (e.id) && (e.until <= now || e.until > now + (isDraft (e) ? HALF_HOUR * 50 : HALF_HOUR * 2))) // (or the clock was changed)
	{
		if (isDraft (e)) { const fs::path d = fs::path (e.file).parent_path (); for (const auto* n : {L"video.mp4", L"pc.wav", L"mic.wav"}) fs::remove (d / n, no); fs::remove (d, no); if (!fs::exists (e.file, no)) gone.push_back (e.id); continue; }
		const fs::path f = at (e); if (f.parent_path ().filename () != TEMP) continue; // only ever what Nabbshot put there itself
		if (fs::remove (f, no) || !fs::exists (f, no)) gone.push_back (e.id);
	}
	std::erase_if (list, [&] (const Entry& e) { return std::find (gone.begin (), gone.end (), e.id) != gone.end (); }); if (!gone.empty ()) keepList ();
	return !gone.empty ();
}
bool Store::group (const std::string& n)
{
	if (n.empty () || n.size () > 120 || set.groups.size () >= 100 || n.find_first_not_of (' ') == std::string::npos) return false; const auto w = lower (wide (n)); for (const auto& g : set.groups) if (lower (wide (g)) == w) return false;
	set.groups.push_back (n); keep (); return true;
}
bool Store::regroup (const std::string& n, const std::string& to)
{
	const auto i = std::find (set.groups.begin (), set.groups.end (), n); if (i == set.groups.end ()) return false;
	if (to.empty ()) set.groups.erase (i); else { const auto w = lower (wide (to)); if (to.size () > 120 || to.find_first_not_of (' ') == std::string::npos) return false; for (const auto& g : set.groups) if (g != n && lower (wide (g)) == w) return false; *i = to; }
	for (auto& e : list) if (e.in (n)) { std::erase (e.groups, n); if (!to.empty ()) e.groups.push_back (to); }
	for (auto& b : set.buttons) for (size_t k = 0; k < b.what.size (); k++) if (b.what[k] == "group:" + n) { if (to.empty ()) b.what.erase (b.what.begin () + (ptrdiff_t)k--); else b.what[k] = "group:" + to; }
	keep (); keepList (); return true;
}
void Store::place (const std::string& id, const std::string& n, bool on) { for (auto& e : list) if (e.id == id) { std::erase (e.groups, n); if (on) e.groups.push_back (n); } keepList (); }
void Store::change (const Entry& e) { for (auto& x : list) if (x.id == e.id) x = e; keepList (); }
const Entry* Store::find (const std::string& id) const { for (const auto& e : list) if (e.id == id) return &e; return nullptr; }
void Store::drop (const std::string& id, bool note) { std::erase_if (list, [&] (const Entry& e) { return e.id == id; }); if (said.erase (id)) keepWords (); if (note) keepList (); }
void Store::look ()
{
	std::error_code no; std::set<std::wstring> here; const auto low = [] (std::wstring s) { return lower (std::move (s)); };
	if (!fs::exists (folder (), no)) return; // (perhaps a drive that isn't plugged in)
	const size_t before = list.size (); std::erase_if (list, [&] (const Entry& e) { return !writing.count (e.id) && !fs::exists (at (e), no); }); bool changed = list.size () != before;
	for (const auto& e : list) here.insert (low (e.file));
	for (fs::directory_iterator i (folder (), no), end; i != end; i.increment (no))
	{
		if (no) break;
		const auto n = i->path ().filename ().wstring (), x = low (i->path ().extension ().wstring ()); if (here.count (low (n)) || !i->is_regular_file (no) || (x != L".webp" && x != L".png" && x != L".jpg" && x != L".jpeg")) continue;
		WIN32_FILE_ATTRIBUTE_DATA a; if (!GetFileAttributesExW (i->path ().c_str (), GetFileExInfoStandard, &a)) continue;
		const int64_t at = ((int64_t)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime) / 10000000 - 11644473600;
		list.push_back ({"f" + std::to_string (at) + "-" + std::to_string (std::hash<std::wstring> {} (n)), utf8 (i->path ().stem ().wstring ()), "", "", at, 0, 0, n}); changed = true;
	}
	std::stable_sort (list.begin (), list.end (), [] (const Entry& a, const Entry& b) { return a.at > b.at; });
	if (changed) keepList ();
}
} // namespace nabbshot
