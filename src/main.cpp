// Nabbshot: sits by the clock and waits for its shortcuts. Everything stays on this computer.
#include "bar.h"
#include "corner.h"
#include "grab.h"
#include "overlay.h"
#include "scroll.h"
#include "store.h"
#include "net.h"
#include "nabbit.h"
#include "web.h"
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <condition_variable>
#include <deque>
#include <map>
#include <set>
#include <mutex>
#include <thread>

using namespace nabbshot;
enum : UINT { TRAY = WM_APP + 1, REAP, SAVED, OPEN, WORDS, WORDS2, STEP, HIDE, TEXT_, MADE };
enum : UINT_PTR { BIN = 1, SOON, TEMP, ROLL, PART };

static fs::path special (REFKNOWNFOLDERID id) { PWSTR p = nullptr; fs::path r; if (SUCCEEDED (SHGetKnownFolderPath (id, 0, nullptr, &p))) r = p; CoTaskMemFree (p); return r; }

class Saver // writes pictures while you get on with things, one after the other
{
public:
	struct Job { Picture image; fs::path to; Kind kind; std::string id; fs::path from; }; // no image: the file at from is moved. Both: what was at from isn't needed any more
	explicit Saver (std::function<void (std::string, bool)> d) : done (std::move (d)), worker ([this] { run (); }) {}
	~Saver () { { std::lock_guard l (lock); stop = true; } wake.notify_all (); worker.join (); }
	void add (Job j) { { std::lock_guard l (lock); jobs.push_back (std::move (j)); } wake.notify_all (); }
private:
	void run ()
	{
		CoInitializeEx (nullptr, COINIT_MULTITHREADED);
		for (;;)
		{
			Job j; { std::unique_lock l (lock); wake.wait (l, [this] { return stop || !jobs.empty (); }); if (jobs.empty ()) break; j = std::move (jobs.front ()); jobs.pop_front (); }
			bool ok; if (j.image) { const auto d = encode (*j.image, j.kind); ok = !d.empty () && writeFile (j.to, d); std::error_code no; if (ok && !j.from.empty () && j.from != j.to) fs::remove (j.from, no); } else ok = MoveFileExW (j.from.c_str (), j.to.c_str (), MOVEFILE_COPY_ALLOWED) != 0;
			done (j.id, ok);
		}
		CoUninitialize ();
	}
	std::function<void (std::string, bool)> done; std::mutex lock; std::condition_variable wake; std::deque<Job> jobs; bool stop = false; std::thread worker;
};

class App
{
public:
	App (HINSTANCE me, fs::path data, fs::path pictures, fs::path cachePath, fs::path movies) : store (std::move (data), std::move (pictures)), videos (std::move (movies)), cache (std::move (cachePath))
	{
		store.drafts = cache / L"Recordings";
		WNDCLASSEXW c {}; c.cbSize = sizeof c; c.lpfnWndProc = proc; c.hInstance = me; c.lpszClassName = L"NabbitNabbshot"; RegisterClassExW (&c);
		hwnd = CreateWindowExW (0, c.lpszClassName, L"Nabbshot", 0, 0, 0, 0, 0, nullptr, nullptr, me, this); // (never shown)
		look.own = store.set.own; look.drop = store.set.drop; look.looks = store.set.looks; look.c = (uint32_t)store.set.colour; std::copy (store.set.sizes.begin (), store.set.sizes.end (), look.sizes); look.brush = (Brush)store.set.brush; look.cut = (Cut)store.set.shape; look.speed = store.set.speed; look.follow = store.set.follow; look.bold = store.set.bold; look.slant = store.set.slant; look.font = store.set.font; look.sticker = store.set.sticker; look.stickers = store.set.stickers; look.taken = store.set.taken; look.format = store.set.format;
		saver = std::make_unique<Saver> ([h = hwnd] (std::string id, bool ok) { PostMessageW (h, SAVED, ok, (LPARAM) new std::string (std::move (id))); });
	}
	~App () { job.reset (); empty (); saver.reset (); Reader::stop (); }
	HWND hwnd = nullptr; Store store; bool testing = false;

	void testClip (const fs::path& d) { Entry e; e.id = "r1"; e.kind = "Video"; e.app = "Nabbit"; e.title = "Charts"; e.w = 1000; e.h = 682; e.length = 4; e.file = (d / L"video.mp4").wstring (); e.until = Store::clock () + Store::HALF_HOUR * 48; thumb (e.id, frameAt (e.file, 1)); store.hold (e); }
	void start (bool quiet)
	{
		listen (true); tray (NIM_ADD); clean (); store.expire (Store::clock ()); { std::error_code no; for (fs::directory_iterator i (thumbs (), no), end; !no && i != end; i.increment (no)) if (i->path ().extension () == L".jpg" && !store.find (utf8 (i->path ().stem ().wstring ()))) { std::error_code x; fs::remove (i->path (), x); } } SetTimer (hwnd, TEMP, 20000, nullptr);
		if (!store.set.welcomed) { welcome (); quiet = false; }
		startWithWindows ();
		if (!quiet) pages (L"shots");
	}
	void pages (const wchar_t* p)
	{
		web::Host h; h.cache = cache; h.folders = {{L"recordings.nabbit", store.drafts}, {L"videos.nabbit", videos}}; h.heard = [this] (const json& j) { heard (j); };
		h.picture = [this] (const std::string& id, std::wstring& type) { const Entry* e = store.find (id); if (!e) return std::vector<uint8_t> (); if (e->clip ()) { type = L"image/jpeg"; return readFile (thumbs () / (wide (id) + L".jpg")); } const auto x = store.at (*e).extension ().wstring (); type = x == L".webp" ? L"image/webp" : x == L".png" ? L"image/png" : L"image/jpeg"; return readFile (store.at (*e)); };
		web::open (h, p);
	}

private:
	Look look; fs::path cache; std::unique_ptr<Saver> saver; NOTIFYICONDATAW icon {}; UINT taskbar = RegisterWindowMessageW (L"TaskbarCreated");
	std::vector<std::unique_ptr<Surface>> windows; Overlay* overlay = nullptr; Preview* preview = nullptr; Count* count = nullptr; bool webHidden = false, hearing = false, failed[KEYS] {}, failed2[6] {};
	Nabbit nabbit; DWORD nabbitAt = 0;
	Shot now; Picture nowImage; // the newest shot, while its preview is up
	std::vector<std::string> bin; // about to go to the Recycle Bin

	template <class T> T* own (std::unique_ptr<T> w) { T* p = w.get (); windows.push_back (std::move (w)); return p; }
	void gone () { PostMessageW (hwnd, REAP, 0, 0); }

	// ---------- Shortcuts and the clock ----------
	void listen (bool on)
	{
		for (int i = 0; i < 6; i++) { UnregisterHotKey (hwnd, 100 + i); const Keys k = i < (int)store.set.buttons.size () ? store.set.buttons[(size_t)i].keys : Keys {}; failed2[i] = on && k.vk && !RegisterHotKey (hwnd, 100 + i, k.mod | MOD_NOREPEAT, k.vk); }
		for (int i = 0; i < KEYS; i++) { UnregisterHotKey (hwnd, i + 1); const Keys k = store.set.keys[i]; failed[i] = on && k.vk && !RegisterHotKey (hwnd, i + 1, k.mod | MOD_NOREPEAT, k.vk); if (on && k == Keys {VK_SNAPSHOT, 0} && !testing && snipping ()) failed[i] = true; } // (Windows would open its own instead)
	}
	void tray (DWORD what)
	{
		if (testing) return;
		icon.cbSize = sizeof icon; icon.hWnd = hwnd; icon.uID = 1; icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP; icon.uCallbackMessage = TRAY;
		if (!icon.hIcon) icon.hIcon = (HICON)LoadImageW (GetModuleHandleW (nullptr), MAKEINTRESOURCEW (1), IMAGE_ICON, GetSystemMetrics (SM_CXSMICON), GetSystemMetrics (SM_CYSMICON), 0);
		wcscpy (icon.szTip, L"Nabbshot"); Shell_NotifyIconW (what, &icon);
	}
	void tell (const std::wstring& title, const std::wstring& text) { if (testing) return; auto n = icon; n.uFlags = NIF_INFO; wcsncpy (n.szInfoTitle, title.c_str (), 63); wcsncpy (n.szInfo, text.c_str (), 255); n.dwInfoFlags = NIIF_USER; Shell_NotifyIconW (NIM_MODIFY, &n); }
	void menu ()
	{
		const auto k = [this] (int i) { return keysShort (store.set.keys[i]); }; std::vector<Menu::Row> r {{L"Choose an area", k (0), [this] { soon (0); }, 1}, {L"This window", k (1), [this] { soon (1); }}, {L"Whole screen", k (2), [this] { soon (2); }}, {L"Copy text", k (7), [this] { soon (7); }}};
		if (store.set.last.w > 0) r.push_back ({L"Same area again", k (3), [this] { soon (3); }});
		r.push_back ({L"Record", k (10), [this] { soon (10); }}); r.push_back ({L"Scrolling capture", k (8), [this] { soon (8); }}); r.push_back ({L"Take a colour", k (9), [this] { soon (9); }});
		r.push_back ({L"In 3 seconds", k (4), [this] { timer (); }}); for (size_t i = 0; i < store.set.buttons.size (); i++) { const auto& b = store.set.buttons[i]; r.push_back ({b.name.empty () ? L"Your button" : b.name, keysShort (b.keys), [this, i] { soon (100 + (int)i); }, i ? 0 : 2}); }
		r.push_back ({L"Your shots", k (6), [this] { pages (L"shots"); }, 2}); r.push_back ({L"Settings", L"", [this] { pages (L"settings"); }}); r.push_back ({L"Quit", L"", [this] { DestroyWindow (hwnd); }, 3});
		auto m = std::make_unique<Menu> (r); auto* p = own (std::move (m)); p->show (); gone ();
	}
	int next = 0;
	void soon (int what) { next = what; SetTimer (hwnd, SOON, 180, nullptr); } // (once the menu is off the screen)
	bool snipping () const // Windows 11 gives Print Screen to its own Snipping Tool unless told otherwise
	{
		DWORD v = 0, n = sizeof v; if (RegGetValueW (HKEY_CURRENT_USER, L"Control Panel\\Keyboard", L"PrintScreenKeyForSnippingEnabled", RRF_RT_REG_DWORD, nullptr, &v, &n) == ERROR_SUCCESS) return v != 0;
		OSVERSIONINFOW o {}; o.dwOSVersionInfoSize = sizeof o; using F = LONG (WINAPI*) (OSVERSIONINFOW*); if (const auto f = (F)(void*)GetProcAddress (GetModuleHandleW (L"ntdll.dll"), "RtlGetVersion")) f (&o);
		return o.dwBuildNumber >= 22621;
	}
	void takePrintScreen ()
	{
		const DWORD no = 0; RegSetKeyValueW (HKEY_CURRENT_USER, L"Control Panel\\Keyboard", L"PrintScreenKeyForSnippingEnabled", REG_DWORD, &no, sizeof no);
		SendNotifyMessageW (HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"Control Panel\\Keyboard"); listen (true);
	}
	void welcome ()
	{
		TASKDIALOGCONFIG t {}; t.cbSize = sizeof t; t.hInstance = GetModuleHandleW (nullptr); t.dwFlags = TDF_USE_COMMAND_LINKS | TDF_VERIFICATION_FLAG_CHECKED | TDF_ALLOW_DIALOG_CANCELLATION; t.pszWindowTitle = L"Nabbshot"; t.pszMainIcon = MAKEINTRESOURCEW (1);
		t.pszMainInstruction = L"Take shots with Print Screen?"; t.pszContent = L"Nabbshot sits by the clock. Print Screen lets you choose an area, and everything you take stays on this computer.";
		const TASKDIALOG_BUTTON b[] = {{101, L"Use Print Screen\nWindows' own Snipping Tool stops opening with it. You can still open that yourself."}, {102, L"Use Alt + Shift + S\nPrint Screen stays as it is."}};
		t.pButtons = b; t.cButtons = 2; t.pszVerificationText = L"Start Nabbshot with Windows"; int got = 0; BOOL ticked = TRUE;
		if (testing || FAILED (TaskDialogIndirect (&t, &got, nullptr, &ticked)) || (got != 101 && got != 102)) { got = 0; }
		if (got == 101) { if (snipping ()) takePrintScreen (); }
		else if (got == 102) { store.set.keys[0] = {'S', MOD_ALT | MOD_SHIFT}; listen (true); }
		if (got) { store.set.startup = ticked != FALSE; store.set.welcomed = true; store.keep (); } else store.set.startup = false; // (closed without answering: asked again next time)
	}
	void startWithWindows () const
	{
		if (testing) return;
		const wchar_t* const key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
		if (!store.set.startup) { RegDeleteKeyValueW (HKEY_CURRENT_USER, key, L"Nabbshot"); return; }
		wchar_t me[2048]; GetModuleFileNameW (nullptr, me, 2048); const std::wstring v = L"\"" + std::wstring (me) + L"\" --quiet"; RegSetKeyValueW (HKEY_CURRENT_USER, key, L"Nabbshot", REG_SZ, v.c_str (), (DWORD)((v.size () + 1) * 2));
	}

	// ---------- Taking a shot ----------
	void take (int what)
	{
		if (scroller) { scroller->finish (); return; } // (again: that's enough of it)
		if (overlay) { if (what == 0 || (what == 10 && overlay->recording ())) overlay->close (); return; } // (pressed again: never mind)
		if (bar) { if (what == 10) bar->press (); else if (bar->rolling () && what != 4 && what != 6) { if (what == 0 || what >= 7) choose (what == 7 ? For::text : what == 9 ? For::colour : For::shot, overlayOut ()); else { Shot s = straight (what > 3 ? 2 : what); Image i = crop (*s.desk.image, s.area); deliver (std::move (s), std::move (i), Then::copy, true); } } return; } // (shots can still be taken while it records)
		if (run) return;
		if (what >= 100) { start (what - 100); return; }
		if (what == 4) { timer (); return; }
		if (what == 5) { if (nowImage) pin (nowImage, now); else for (const auto& e : store.all ()) if (!e.clip ()) { pinEntry (e); break; } return; }
		if (what == 6) { pages (L"shots"); return; }
		if (what == 0 || what >= 7 || (what == 3 && store.set.last.w < 1)) { choose (what == 7 ? For::text : what == 8 ? For::scroll : what == 9 ? For::colour : what == 10 ? For::record : For::shot, overlayOut ()); return; }
		Shot s = straight (what); Image i = crop (*s.desk.image, s.area); if (look.drop.always) i = onto (i, s);
		deliver (std::move (s), std::move (i), Then::copy, true);
	}
	static Box lastIn (const Desk& d, Box l) { if (l.w > 0) { l.x -= d.x; l.y -= d.y; l = l.cut ({0, 0, d.image->w, d.image->h}); } return l; }
	bool choose (For f, Overlay::Out o, std::wstring hint = {})
	{
		Desk d = grab (store.set.pointer && f != For::colour, store.set.hdr); const Box last = lastIn (d, store.set.last);
		auto w = std::make_unique<Overlay> (look = remembered (), std::move (o)); overlay = own (std::move (w)); if (overlay->choose (std::move (d), last, f, std::move (hint))) return true;
		overlay = nullptr; back (); return false;
	}
	Shot straight (int what) // with nothing to choose: 1 the window in front, 2 the screen, 3 the last area
	{
		Desk d = grab (store.set.pointer, store.set.hdr); POINT p; GetCursorPos (&p); p.x -= d.x; p.y -= d.y; const Box last = lastIn (d, store.set.last); if (what == 3 && last.w < 1) what = 2;
		Shot s; s.kind = what == 1 ? L"Window" : what == 2 ? L"Screen" : L"Area"; s.area = d.monitorAt (p.x, p.y).box;
		const Window* w = what == 1 && d.front >= 0 ? &d.windows[(size_t)d.front] : nullptr; if (what == 3) { s.area = last; w = d.windowAt (last.x + last.w / 2, last.y + last.h / 2); } else if (w) s.area = w->box; else if (what == 1) s.kind = L"Screen";
		if (w) { s.title = w->title; s.app = w->app; }
		s.desk = std::move (d); return s;
	}
	Image onto (const Image& i, const Shot& s) // its backdrop
	{
		Beside x; const auto get = [] (const std::wstring& f, bool clear) { Picture p; if (!f.empty ()) { p = std::make_shared<const Image> (decode (readFile (f), clear)); if (!*p) p = {}; } return p; };
		if (look.drop.fill == Backdrop::own) x.picture = get (look.drop.picture, false);
		x.logo = get (look.drop.logo, true); if (look.drop.two) x.second = earlier ("");
		return onBackdrop (i, look.drop, x, look.drop.size == Backdrop::typed || s.desk.monitors.empty () ? 1 : s.desk.monitorAt (s.area.x + s.area.w / 2, s.area.y + s.area.h / 2).scale);
	}

	// ---------- A long page, joined while it's scrolled ----------
	Scroller* scroller = nullptr; Shot rolling;
	void roll ()
	{
		KillTimer (hwnd, ROLL); if (scroller || overlay || bar) return; Shot s = std::move (rolling); rolling = {}; if (record) { record = false; film (std::move (s)); return; } const Box a {s.area.x + s.desk.x, s.area.y + s.desk.y, s.area.w, s.area.h}; store.set.last = a; store.keep ();
		Scroller::Out o; o.closed = [this] { scroller = nullptr; if (!overlay) back (); gone (); };
		o.done = [this, app = s.app, title = s.title] (Image i) { scroller = nullptr; auto p = std::make_shared<const Image> (std::move (i)); Shot x; x.kind = L"Long"; x.app = app; x.title = title; x.desk.image = p; x.area = {0, 0, p->w, p->h}; save (x, p, false); state (); edit (std::move (x)); }; // (it's there for half an hour whatever happens next)
		scroller = own (std::make_unique<Scroller> (a, o)); if (!scroller->show ()) { scroller = nullptr; back (); }
	}

	// ---------- Nabbit ----------
	static constexpr double MOST = 10; // MB a friend can get
	std::map<std::string, std::vector<std::string>> after; // shots on their way to the disk → what Nabbit's to do with them then
	void toNabbit (const std::string& id, const std::string& what)
	{
		const Entry* e = store.find (id); if (!e) return; if (store.writing.count (id)) { after[id].push_back (what); return; }
		const Nabbit n = Nabbit::find (); fs::path f = store.at (*e); std::error_code no; const auto sorry = [this] (const wchar_t* t) { if (web::isOpen ()) web::send ({{"t", "sorry"}, {"text", utf8 (t)}}); else tell (L"Nabbit", t); };
		if (!n) { sorry (L"Nabbit isn't on this PC."); return; } if (what == "friend" && !n.does ("friend")) { sorry (L"Sending to friends needs a newer Nabbit. Update it, open it once, and try again."); return; }
		if (what == "friend" && !e->clip () && (double)fs::file_size (f, no) > MOST * 1e6) { const auto p = load (*e); if (!p) return; f = temporary () / (f.stem ().wstring () + L".jpg"); if (!writeFile (f, encode (*p, Kind::jpg))) return; } // (Discord wouldn't take it as it is)
		if (!n.ask (what == "friend" ? L"--nabbit-friend=send" : e->clip () ? L"--nabbit-open=trim" : L"--nabbit-open=convert", f)) sorry (L"Nabbit couldn't be opened.");
	}

	// ---------- Recording ----------
	Bar* bar = nullptr; bool record = false; fs::path videos; // where finished ones go
	void film (Shot s)
	{
		const Box a {s.area.x + s.desk.x, s.area.y + s.desk.y, s.area.w, s.area.h}; HWND follow = nullptr; if (s.kind == L"Window") if (const Window* w = s.desk.windowAt (s.area.x + s.area.w / 2, s.area.y + s.area.h / 2)) follow = w->h;
		Bar::Out o; o.closed = [this] { bar = nullptr; store.keep (); if (!overlay) back (); gone (); }; o.sorry = [this] (std::wstring t) { tell (L"It wasn't recorded", t); };
		o.done = [this, app = s.app, title = s.title] (Taken t)
		{
			Entry e; e.title = utf8 (title); e.app = utf8 (app); e.kind = "Video"; e.w = t.w; e.h = t.h; e.length = t.length; e.file = t.video.wstring (); e.id = t.video.parent_path ().filename ().string (); e.until = Store::clock () + Store::HALF_HOUR * 48; thumb (e.id, t.look); store.hold (e); if (!t.problem.empty ()) tell (L"The recording stopped", t.problem); webHidden = false; web::hide (false); opened = e.id; pages (L"clip"); state (); showClip ();
		};
		bar = own (std::make_unique<Bar> (a, follow, store.set.record, look.c, store.set.keys[10].vk && !failed[10] ? keysName (store.set.keys[10]) : L"", store.drafts / (L"r" + std::to_wstring (Store::clock ())), o)); if (!bar->show ()) { bar = nullptr; back (); }
	}
	fs::path thumbs () const { return cache / L"Looks"; }
	void thumb (const std::string& id, const Image& i) const { if (!i) return; std::error_code no; fs::create_directories (thumbs (), no); const int w = std::min (i.w, 960); writeFile (thumbs () / (wide (id) + L".jpg"), encode (solid (w == i.w ? i : resized (i, w, std::max (1, i.h * w / i.w)), 0x151515), Kind::jpg)); }
	std::string address (const fs::path& p) const // for the page
	{
		std::string a = draftsHold (p) ? "https://recordings.nabbit" : "https://videos.nabbit"; for (const auto& x : p.lexically_relative (draftsHold (p) ? store.drafts : videos)) a += "/" + escaped (utf8 (x.wstring ())); return a;
	}
	bool draftsHold (const fs::path& p) const { return p.wstring ().rfind (store.drafts.wstring () + L"\\", 0) == 0; }
	std::string opened; // the recording on the trim page
	void showClip ()
	{
		const Entry* e = store.find (opened); if (!e || !e->clip () || !web::isOpen ()) return; const fs::path f = store.at (*e), d = f.parent_path (); std::error_code no; const bool draft = store.isDraft (*e), gif = e->kind == "GIF";
		const auto url = [&] (const fs::path& p) { return fs::exists (p, no) && fs::file_size (p, no) > 44 ? json (address (p)) : json (); };
		web::send ({{"t", "clip"}, {"id", e->id}, {"url", url (f)}, {"pc", draft ? url (d / L"pc.wav") : json ()}, {"mic", draft ? url (d / L"mic.wav") : json ()}, {"draft", draft}, {"gif", gif}, {"length", e->length}, {"w", e->w}, {"h", e->h}, {"size", (int64_t)fs::file_size (f, no)}, {"title", e->title}, {"app", e->app}, {"at", e->at}, {"fit", store.set.fit}, {"asGif", store.set.gif}});
	}
	// Making the finished one, somewhere else, while the page shows how far it is
	struct Job { Make make; Entry entry; std::string then; std::atomic<float> part {0}; std::atomic<bool> stop {false}; bool ok = false; std::wstring problem; Image look; std::thread thread; ~Job () { stop = true; if (thread.joinable ()) thread.join (); } }; std::unique_ptr<Job> job;
	void makeClip (const Entry& from, const json& j)
	{
		if (job) return; job = std::make_unique<Job> (); Job& k = *job; const auto num = [&] (const char* n, double d) { const auto i = j.find (n); return i != j.end () && i->is_number () ? i->get<double> () : d; }; const auto yes = [&] (const char* n) { const auto i = j.find (n); return i != j.end () && i->is_boolean () && i->get<bool> (); };
		k.then = "save"; for (const char* t : {"copy", "friend", "nabbit"}) if (j.value ("then", json ()) == t) k.then = t; Make& m = k.make; m.from = store.at (from); const fs::path d = m.from.parent_path (); std::error_code no; if (store.isDraft (from)) { for (auto [p, n] : {std::pair {&m.pc, L"pc.wav"}, {&m.mic, L"mic.wav"}}) if (fs::exists (d / n, no)) *p = d / n; }
		m.a = num ("a", 0); m.b = num ("b", 0); m.gif = yes ("gif"); m.apart = yes ("apart"); m.most = std::clamp (num ("fit", 0), 0.0, 5000.0); m.pcLoud = (float)std::clamp (num ("pc", 1), 0.0, 2.0); m.micLoud = (float)std::clamp (num ("mic", 1), 0.0, 2.0); m.set = yes ("set"); m.drop = store.set.drop; m.drop.two = m.drop.always = false;
		if (m.set) { const auto get = [] (const std::wstring& f, bool clear) { Picture p; if (!f.empty ()) { p = std::make_shared<const Image> (decode (readFile (f), clear)); if (!*p) p = {}; } return p; }; if (m.drop.fill == Backdrop::own) m.beside.picture = get (m.drop.picture, false); m.beside.logo = get (m.drop.logo, true); }
		if (k.then == "friend" && (m.most <= 0 || m.most > MOST)) m.most = MOST; else if (k.then == "nabbit") { m.a = m.b = m.most = 0; m.gif = m.set = false; } // (all of it, as it was recorded)
		else { store.set.fit = (int)m.most; store.set.gif = m.gif; store.keep (); }
		Entry e; e.title = from.title; e.app = from.app; e.kind = m.gif ? "GIF" : "Video"; e.w = from.w; e.h = from.h; e.length = std::max (0.05, (m.b > 0 ? m.b : from.length) - m.a); const bool passing = k.then == "copy" || k.then == "friend"; if (passing) e.until = Store::clock () + Store::HALF_HOUR; else { e.star = from.star; e.groups = from.groups; }
		k.entry = store.addClip (e, passing ? videos / Store::TEMP : videos, m.gif ? L".gif" : L".mp4"); m.to = k.entry.file; fs::create_directories (m.to.parent_path (), no);
		k.thread = std::thread ([&k, h = hwnd] { CoInitializeEx (nullptr, COINIT_MULTITHREADED); k.ok = make (k.make, k.part, k.stop, k.problem); if (k.ok) { k.look = k.make.gif ? decode (readFile (k.make.to)) : frameAt (k.make.to, 0); if (!k.make.gif) { const auto c = clipInfo (k.make.to); if (c) { k.entry.w = c.w; k.entry.h = c.h; k.entry.length = c.length; } } else { k.entry.w = k.look.w; k.entry.h = k.look.h; } } CoUninitialize (); PostMessageW (h, MADE, 0, 0); }); SetTimer (hwnd, PART, 200, nullptr);
	}
	void made ()
	{
		KillTimer (hwnd, PART); if (!job) return; const auto k = std::move (job); if (k->thread.joinable ()) k->thread.join (); std::error_code no; if (!k->ok) { fs::remove (k->make.to, no); web::send ({{"t", "made"}, {"ok", false}, {"text", utf8 (k->stop ? L"" : k->problem)}}); return; }
		thumb (k->entry.id, k->look); store.hold (k->entry); const bool copied = k->then == "copy" && copyFile (k->make.to); const double mb = (double)fs::file_size (k->make.to, no) / 1e6; wchar_t t[80]; swprintf (t, 80, mb < 10 ? L"%.1f MB" : L"%.0f MB", mb);
		web::send ({{"t", "made"}, {"ok", true}, {"id", k->entry.id}, {"text", utf8 (k->then == "copy" ? copied ? std::wstring (L"Copied, ") + t + L". Paste it anywhere." : L"Another program is using the clipboard. Try again." : k->then == "friend" ? L"Pick who it's for in Nabbit." : std::wstring (L"Saved, ") + t)}}); state (); if (k->then == "friend" || k->then == "nabbit") toNabbit (k->entry.id, k->then);
	}
	bool copyFile (const fs::path& f) // as if it was copied in its folder
	{
		const std::wstring p = f.wstring () + std::wstring (2, L'\0'); const HGLOBAL g = GlobalAlloc (GMEM_MOVEABLE, sizeof (DROPFILES) + p.size () * 2); if (!g) return false; auto* d = (DROPFILES*)GlobalLock (g); *d = {}; d->pFiles = sizeof (DROPFILES); d->fWide = TRUE; memcpy (d + 1, p.data (), p.size () * 2); GlobalUnlock (g);
		for (int i = 0; i < 8; i++) { if (OpenClipboard (hwnd)) { EmptyClipboard (); const bool ok = SetClipboardData (CF_HDROP, g) != nullptr; CloseClipboard (); if (!ok) GlobalFree (g); return ok; } Sleep (30); } GlobalFree (g); return false;
	}

	// ---------- Your own buttons ----------
	struct Run { Steps b; size_t at = 0; Shot s; Image i; bool went = false, kept = false, copied = false, saved = false, pinned = false; std::wstring said; };
	std::unique_ptr<Run> run;
	void start (int n)
	{
		if (n < 0 || n >= (int)store.set.buttons.size ()) return;
		run = std::make_unique<Run> (); run->b = store.set.buttons[(size_t)n]; look = remembered (); auto& w = run->b.what; if (w.empty () || !takes (w[0])) w.insert (w.begin (), "area"); if (w.size () == 1) w.push_back ("copy"); step ();
	}
	void alone () { Run& r = *run; r.s.desk.image = std::make_shared<const Image> (r.i); r.s.area = {0, 0, r.i.w, r.i.h}; r.s.ink.clear (); r.s.desk.monitors.clear (); } // only the picture from here on
	Overlay::Out runOut () { auto o = overlayOut (); o.closed = [this, was = o.closed] { was (); if (!run) return; if (run->went) { run->went = false; PostMessageW (hwnd, STEP, 0, 0); } else run.reset (); }; return o; } // (closed without finishing: the rest is left)
	void step ()
	{
		while (run && run->at < run->b.what.size ())
		{
			Run& r = *run; const std::string w = r.b.what[r.at++]; const auto pic = [&] { return std::make_shared<const Image> (r.i); };
			if (w == "area") { auto o = runOut (); o.part = [this] (Shot s) { run->s = std::move (s); run->i = crop (*run->s.desk.image, run->s.area); run->went = true; }; if (!choose (For::part, std::move (o), (r.b.name.empty () ? L"Your button" : r.b.name) + L": drag a box, or click a window")) run.reset (); return; }
			if (takes (w)) { r.s = straight (w == "window" ? 1 : w == "screen" ? 2 : 3); r.i = crop (*r.s.desk.image, r.s.area); }
			else if (w == "draw")
			{
				auto o = runOut (); o.done = [this] (Shot s, Image i, Then) { run->s = std::move (s); run->i = std::move (i); run->went = true; }; auto n = std::make_unique<Overlay> (look = remembered (), std::move (o)); overlay = own (std::move (n)); if (!overlay->change (r.s)) { overlay = nullptr; run.reset (); } return;
			}
			else if (w == "hide" || w == "text")
			{
				Reader::get ().ask ({pic (), {0, 0, r.i.w, r.i.h}, true, w == "text", [h = hwnd, m = w == "hide" ? HIDE : TEXT_] (Reading q) { auto* p = new Reading (std::move (q)); if (!PostMessageW (h, m, 0, (LPARAM)p)) delete p; }}); return;
			}
			else if (w == "backdrop") { r.i = onto (r.i, r.s); alone (); }
			else if (w == "copy") r.copied = copy (pic ());
			else if (w == "save") { save (r.s, pic (), true); r.saved = true; }
			else if (w == "friend" || w == "nabbit") { if (r.s.id.empty ()) save (r.s, pic (), false); r.kept = true; toNabbit (r.s.id, w); }
			else if (w == "pin") { pin (pic (), r.s); r.pinned = true; }
			else if (w.rfind ("group:", 0) == 0) { const std::string g = w.substr (6); if (std::find (store.set.groups.begin (), store.set.groups.end (), g) == store.set.groups.end ()) continue; if (!r.saved) { save (r.s, pic (), true); r.saved = true; } store.place (r.s.id, g, true); }
		}
		if (!run) return;
		const auto r = std::move (run); auto p = std::make_shared<const Image> (std::move (r->i)); if (!r->s.desk.monitors.empty ()) { store.set.last = {r->s.area.x + r->s.desk.x, r->s.area.y + r->s.desk.y, r->s.area.w, r->s.area.h}; store.keep (); }
		if (!r->saved && !r->kept) save (r->s, p, false);
		if (store.set.sound) MessageBeep (MB_OK);
		state (); const bool only = !r->said.empty () && !r->copied && !r->saved; if (only) { closePreview (); auto n = std::make_unique<Note> (L"Text copied", r->said); own (std::move (n))->show (); return; }
		present (std::move (r->s), p, r->copied && r->saved ? L"Copied and saved" : r->copied ? L"Copied" : r->saved ? L"Saved" : r->pinned ? L"Pinned" : L"Done");
	}
	void hide (const Reading& q)
	{
		if (!run) return; Run& r = *run; const Box z = finishedSize (r.s.area, r.s.ink); if (z.w != r.i.w || z.h != r.i.h || !r.s.ink.empty ()) alone ();
		const float k = r.s.desk.monitors.empty () ? 1 : r.s.desk.monitorAt (r.s.area.x + r.s.area.w / 2, r.s.area.y + r.s.area.h / 2).scale, g = 3 * k; for (const Box& b : hiding (q.words)) { Shape n; n.t = Tool::pix; n.k = k; n.pts = {{(float)(b.x + r.s.area.x) - g, (float)(b.y + r.s.area.y) - g}, {(float)(b.right () + r.s.area.x) + g, (float)(b.bottom () + r.s.area.y) + g}}; r.s.ink.push_back (n); }
		if (!r.s.ink.empty ()) { Hidden h (r.s.desk.image, k); r.i = finished (*r.s.desk.image, r.s.area, r.s.ink, h); }
		if (!q.able) { tell (L"Nothing was hidden", L"Windows can't read words yet: add a language with text recognition in its settings."); run.reset (); return; } // (better to stop than to copy what should have been hidden)
		step ();
	}
	void words (const Reading& q)
	{
		if (!run) return; std::wstring t = textOf (q.words, 0, q.words.size ()); if (t.empty ()) for (const auto& c : q.codes) t += (t.empty () ? L"" : L"\r\n") + c.text;
		if (!t.empty ()) { nabbshot::copyText (hwnd, t); run->said = t; } else { run->said = L"No words found in it"; } step ();
	}
	Look remembered () const { Look l = look; l.magnifier = store.set.magnifier; l.tool = Tool::move; l.language = store.set.translate ? store.set.language : ""; return l; }
	Overlay::Out overlayOut ()
	{
		Overlay::Out o; o.done = [this] (Shot s, Image i, Then t) { deliver (std::move (s), std::move (i), t, false); }; o.timer = [this] { timer (); }; o.copyText = [this] (std::wstring t) { nabbshot::copyText (hwnd, t); };
		o.openLink = [] (std::wstring t) { if (isLink (t)) ShellExecuteW (nullptr, L"open", t.c_str (), nullptr, nullptr, SW_SHOWNORMAL); }; o.earlier = [this] (const std::string& id) { return earlier (id); };
		o.words = [this] (std::wstring t) { auto n = std::make_unique<Note> (L"Text copied", t); own (std::move (n))->show (); };
		o.colour = [this] (std::wstring t) { auto n = std::make_unique<Note> (L"Colour copied", t); own (std::move (n))->show (); }; o.part = [this] (Shot s) { rolling = std::move (s); record = overlay && overlay->recording (); SetTimer (hwnd, ROLL, 180, nullptr); }; // (once this is off the screen)
		o.closed = [this] { overlay = nullptr; store.set.taken = look.taken; store.set.format = look.format; store.set.own = look.own; store.set.drop = look.drop; store.set.looks = look.looks; store.set.colour = (int)look.c; std::copy (look.sizes, look.sizes + (int)Sized::count, store.set.sizes.begin ()); store.set.brush = (int)look.brush; store.set.shape = (int)look.cut; store.set.speed = look.speed; store.set.follow = look.follow; store.set.bold = look.bold; store.set.slant = look.slant; store.set.font = look.font; store.set.sticker = look.sticker; store.set.stickers = look.stickers; store.keep (); if (!rolling.desk.image && !scroller && !(run && run->went)) back (); gone (); };
		return o;
	}
	void back () { if (webHidden) { webHidden = false; web::hide (false); } } // (Your shots steps aside for a new one)
	Picture earlier (const std::string& notThis) const { for (const auto& e : store.all ()) if (e.id != notThis && !e.clip () && !store.writing.count (e.id) && std::find (bin.begin (), bin.end (), e.id) == bin.end ()) if (auto p = load (e)) return p; return {}; }
	void timer ()
	{
		if (count || overlay) return;
		POINT p; GetCursorPos (&p); const auto all = monitors (); if (all.empty ()) return;
		const Monitor* m = &all[0]; for (const auto& a : all) if (a.box.has (p.x, p.y)) m = &a;
		auto c = std::make_unique<Count> (3, [this] { count = nullptr; take (0); }); count = own (std::move (c)); count->show (*m);
	}
	static Monitor onScreen (const Shot& s) // (its box counted Windows' way)
	{
		if (!s.desk.monitors.empty ()) { Monitor m = s.desk.monitorAt (s.area.x + s.area.w / 2, s.area.y + s.area.h / 2); m.box.x += s.desk.x; m.box.y += s.desk.y; return m; }
		POINT p; GetCursorPos (&p); auto all = monitors (); for (const auto& a : all) if (a.box.has (p.x, p.y)) return a; return all.empty () ? Monitor {{0, 0, 1280, 720}, 1, true} : all[0];
	}
	void deliver (Shot s, Image i, Then then, bool quick)
	{
		auto pic = std::make_shared<const Image> (std::move (i)); const auto& set = store.set; const bool own_ = !s.desk.monitors.empty ();
		if (own_) { store.set.last = {s.area.x + s.desk.x, s.area.y + s.desk.y, s.area.w, s.area.h}; store.keep (); }
		const bool doCopy = then == Then::copy ? !quick || set.copy : then == Then::save && set.copy, doSave = then == Then::save || set.keepCopies || (quick && !set.copy);
		const bool copied = doCopy && copy (pic); save (s, pic, doSave); // (what's only copied or pinned is there for half an hour, in case)
		if (then == Then::pin) pin (pic, s);
		if (set.sound) MessageBeep (MB_OK);
		if (then == Then::pin || !set.preview) { closePreview (); now = std::move (s); nowImage = pic; if (then != Then::pin && doCopy && !copied) tell (L"It couldn't be copied", L"Another program is using the clipboard. Try again."); if (then != Then::pin) now.desk = {}; return; }
		const std::wstring words = doCopy && !copied ? L"Not copied: try again" : copied && doSave ? L"Copied and saved" : copied ? L"Copied" : L"Saved";
		present (std::move (s), pic, words);
	}
	void present (Shot s, const Picture& pic, const std::wstring& words) // the small preview
	{
		closePreview (); now = std::move (s); nowImage = pic; if (!store.set.preview) { now.desk = {}; return; }
		Preview::Out o;
		o.edit = [this] { Shot x = std::move (now); closePreview (); edit (std::move (x)); };
		o.save = [this] { if (!now.id.empty ()) settle (now.id); else save (now, nowImage, true); if (preview) preview->say (L"Saved"); };
		o.pin = [this] { pin (nowImage, now); if (preview) preview->say (L"Pinned"); };
		o.file = [this] { SYSTEMTIME t; GetLocalTime (&t); const fs::path f = temporary () / (fileName (store.set.name, now.app, now.title, t, nowImage->w, nowImage->h) + L".png"); return writeFile (f, encode (*nowImage, Kind::png)) ? f : fs::path (); };
		o.closed = [this] { preview = nullptr; now.desk = {}; gone (); };
		auto p = std::make_unique<Preview> (pic, words, o); preview = own (std::move (p)); preview->show (onScreen (now));
	}
	Picture onBoard; bool copying = false; bool copy (const Picture& p) { copying = true; const bool ok = copyPicture (hwnd, *p, true); copying = false; if (ok) onBoard = p; return ok; } // (what's on the clipboard is ours to give until something else is copied)
	void closePreview () { if (Preview* p = preview) { preview = nullptr; DestroyWindow (p->hwnd); preview = nullptr; } }
	std::map<std::string, Entry> before; // temporary copies on their way to being kept, as they were
	void settle (const std::string& id)
	{
		const Entry* had = store.find (id); if (!had || !had->until) return;
		const Entry was = *had, e = store.settle (id); before[id] = was; store.writing.insert (id); saver->add ({nullptr, store.at (e), Kind::webp, id, store.at (was)});
	}
	void save (Shot& s, const Picture& pic, bool keep) // keep: for good, or for half an hour
	{
		Entry e; const Entry* had = s.id.empty () ? nullptr : store.find (s.id); Kind k = store.set.kind; fs::path from;
		if (had)
		{
			from = store.at (*had); const auto x = from.extension ().wstring (); k = x == L".webp" ? Kind::webp : x == L".png" ? Kind::png : Kind::jpg;
			if (keep) { if (had->until) before[s.id] = *had; e = store.settle (s.id); } else { store.stay (s.id); e = *store.find (s.id); }
			e.w = pic->w; e.h = pic->h; store.change (e);
		}
		else { e = store.add (s.app, s.title, utf8 (s.kind), pic->w, pic->h, !keep); s.id = e.id; }
		store.writing.insert (e.id); saver->add ({pic, store.at (e), k, e.id, from});
	}
	void pin (const Picture& pic, const Shot& s)
	{
		const Monitor m = onScreen (s); const Box at = s.desk.monitors.empty () ? Box {m.box.x + (m.box.w - pic->w) / 2, m.box.y + (m.box.h - pic->h) / 2, 0, 0} : Box {s.area.x + s.desk.x, s.area.y + s.desk.y, 0, 0};
		Pin::Out o; o.copy = [this, pic] { copy (pic); }; o.save = [this, pic, a = s.app, t = s.title] { Shot x; x.app = a; x.title = t; x.kind = L"Area"; save (x, pic, true); }; o.closed = [this] { gone (); };
		auto p = std::make_unique<Pin> (pic, o); own (std::move (p))->show (at.x, at.y, m.scale);
	}
	void edit (Shot s) { if (overlay || !s.desk.image) return; look = remembered (); auto o = std::make_unique<Overlay> (look, overlayOut ()); overlay = own (std::move (o)); if (!overlay->change (std::move (s))) overlay = nullptr; }
	static fs::path temporary () { wchar_t t[MAX_PATH + 1]; GetTempPathW (MAX_PATH, t); return fs::path (t) / L"Nabbshot"; }
	static void clean () { std::error_code no; const auto old = fs::file_time_type::clock::now () - std::chrono::hours (24); for (fs::directory_iterator i (temporary (), no), end; !no && i != end; i.increment (no)) if ((i->path ().extension () == L".png" || i->path ().extension () == L".jpg") && i->last_write_time (no) < old) { std::error_code e; fs::remove (i->path (), e); } } // (copies made for dragging)

	// ---------- The words in your shots, to find them by ----------
	std::set<std::string> asked; bool able = true;
	void read (const Entry& e) // when there's nothing better to do
	{
		if (!store.set.words || !able || testing || e.until || e.clip () || store.known (e.id) || !asked.insert (e.id).second) return;
		Reader::get ().ask ({nullptr, {}, true, false, [h = hwnd, id = e.id] (Reading r) { auto* p = new std::pair<std::string, std::wstring> (id, r.able ? textOf (r.words, 0, r.words.size (), true) : L""); if (!PostMessageW (h, WORDS, r.able, (LPARAM)p)) delete p; }, [f = store.at (e)] { return std::make_shared<const Image> (decode (readFile (f))); }}, false);
	}
	void readAll () { int n = 0; for (const auto& e : store.all ()) if (!e.clip () && !store.writing.count (e.id) && !store.known (e.id) && n++ < 300) read (e); }

	// ---------- Your shots and Settings ----------
	Picture load (const Entry& e) const { auto i = std::make_shared<const Image> (decode (readFile (store.at (e)), true)); return *i ? i : nullptr; }
	Shot shotOf (const Entry& e, const Picture& p) const { Shot s; s.desk.image = p; s.area = {0, 0, p->w, p->h}; s.title = wide (e.title); s.app = wide (e.app); s.kind = wide (e.kind); s.id = e.id; return s; }
	void pinEntry (const Entry& e) { if (const auto p = load (e)) pin (p, shotOf (e, p)); }
	void empty () // what was thrown away goes to the Recycle Bin
	{
		KillTimer (hwnd, BIN);
		for (const auto& id : bin) if (const Entry* e = store.find (id))
		{
			std::wstring f = (store.isDraft (*e) ? store.at (*e).parent_path () : store.at (*e)).wstring (); f.push_back (0); SHFILEOPSTRUCTW o {}; o.hwnd = web::window (); o.wFunc = FO_DELETE; o.pFrom = f.c_str (); o.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_WANTNUKEWARNING;
			if (!SHFileOperationW (&o) && !o.fAnyOperationsAborted) store.drop (id);
		}
		bin.clear ();
	}
	void state ()
	{
		if (!web::isOpen ()) return;
		const auto& s = store.set; json k = json::array (), l = json::array (), b = json::array (), lang = json::array (); for (size_t i = 0; i < s.buttons.size (); i++) { const auto& x = s.buttons[i]; b.push_back ({{"name", utf8 (x.name)}, {"text", utf8 (keysName (x.keys))}, {"set", x.keys.vk != 0}, {"failed", failed2[i]}, {"what", x.what}}); } for (const auto& [c, n] : LANGUAGES) lang.push_back ({c, utf8 (n)}); for (int i = 0; i < KEYS; i++) k.push_back ({{"text", utf8 (keysName (s.keys[i]))}, {"set", s.keys[i].vk != 0}, {"failed", failed[i]}});
		for (const auto& e : store.all ()) if (std::find (bin.begin (), bin.end (), e.id) == bin.end ()) l.push_back ({{"id", e.id}, {"title", e.title}, {"app", e.app}, {"kind", e.kind}, {"at", e.at}, {"w", e.w}, {"h", e.h}, {"file", utf8 (fs::path (e.file).filename ().wstring ())}, {"ready", !store.writing.count (e.id)}, {"until", e.until}, {"star", e.star}, {"groups", e.groups}, {"length", e.length}, {"draft", store.isDraft (e)}});
		std::wstring f = store.folder ().wstring (); const std::wstring me = special (FOLDERID_Profile).wstring (); if (!me.empty () && f.rfind (me + L"\\", 0) == 0) f = f.substr (me.size () + 1);
		std::wstring g = videos.wstring (); if (!me.empty () && g.rfind (me + L"\\", 0) == 0) g = g.substr (me.size () + 1);
		if (GetTickCount () - nabbitAt > 5000 || !nabbitAt) { nabbit = Nabbit::find (); nabbitAt = std::max (1ul, GetTickCount ()); }
		SYSTEMTIME t; GetLocalTime (&t); const std::wstring sample = fileName (s.name, L"Nabbit", L"Charts", t, 1000, 682) + Store::ending (s.kind);
		web::send ({{"t", "state"}, {"version", NABBSHOT_VERSION}, {"keys", k}, {"buttons", b}, {"groups", s.groups}, {"languages", lang}, {"shots", l}, {"bin", bin.size ()}, {"folder", utf8 (f)}, {"films", utf8 (g)}, {"nabbit", {{"here", (bool)nabbit}, {"friend", nabbit.does ("friend")}}}, {"sample", utf8 (sample)}, {"set", {{"copy", s.copy}, {"keepCopies", s.keepCopies}, {"preview", s.preview}, {"sound", s.sound}, {"magnifier", s.magnifier}, {"pointer", s.pointer}, {"hdr", s.hdr}, {"startup", s.startup}, {"words", s.words}, {"translate", s.translate}, {"language", s.language}, {"kind", (int)s.kind}, {"name", utf8 (s.name)}}}});
	}
	void newFolder ()
	{
		Com<IFileOpenDialog> d; if (FAILED (CoCreateInstance (CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof (IFileOpenDialog), d.out ()))) return;
		DWORD o = 0; d->GetOptions (&o); d->SetOptions (o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM); d->SetTitle (L"Where should your shots go?"); Com<IShellItem> i; PWSTR p = nullptr;
		if (FAILED (d->Show (web::window ())) || FAILED (d->GetResult (i.put ())) || FAILED (i->GetDisplayName (SIGDN_FILESYSPATH, &p))) return;
		const fs::path to = p; CoTaskMemFree (p); std::vector<Entry> all = store.all (); for (auto& e : all) { e.file = store.at (e).wstring (); store.change (e); } // (shots taken before stay where they are, and in the list)
		store.set.folder = to.wstring (); store.keep (); store.look ();
	}
	std::vector<std::string> those (const json& j) const { std::vector<std::string> v; if (const auto q = j.find ("ids"); q != j.end () && q->is_array ()) for (const auto& x : *q) if (x.is_string () && store.find (x.get<std::string> ())) v.push_back (x.get<std::string> ()); return v; }
	void place (const json& j, const std::string& name, bool on) { if (std::find (store.set.groups.begin (), store.set.groups.end (), name) == store.set.groups.end ()) return; for (const auto& x : those (j)) { store.place (x, name, on); if (on && !store.find (x)->clip ()) settle (x); } } // (what's put somewhere is kept)
	void heard (const json& j)
	{
		const auto word = [&] (const char* k) { const auto i = j.find (k); return i != j.end () && i->is_string () ? i->get<std::string> () : std::string (); }; const auto yes = [&] (const char* k) { const auto i = j.find (k); return i != j.end () && i->is_boolean () && i->get<bool> (); };
		const std::string t = word ("t"), id = word ("id"); const Entry* e = id.empty () ? nullptr : store.find (id);
		if (t == "closed") { if (hearing) { hearing = false; listen (true); } empty (); return; }
		if (t == "hello") { store.look (); state (); showClip (); readAll (); }
		else if (t == "find") { json a = json::object (); if (const auto q = j.find ("words"); q != j.end () && q->is_array ()) for (const auto& x : *q) if (x.is_string () && a.size () < 12) a[x.get<std::string> ()] = store.saying (wide (x.get<std::string> ())); web::send ({{"t", "found"}, {"by", a}}); }
		else if (t == "set")
		{
			auto& s = store.set; const std::string k = word ("key"); const std::pair<const char*, bool*> flags[] = {{"copy", &s.copy}, {"keepCopies", &s.keepCopies}, {"preview", &s.preview}, {"sound", &s.sound}, {"magnifier", &s.magnifier}, {"pointer", &s.pointer}, {"hdr", &s.hdr}, {"startup", &s.startup}, {"words", &s.words}, {"translate", &s.translate}};
			for (const auto& [n, f] : flags) if (k == n) *f = yes ("on");
			if (k == "kind") { const auto i = j.find ("to"); if (i != j.end () && i->is_number_unsigned () && *i < 3) s.kind = (Kind)i->get<int> (); }
			if (k == "name") { s.name = wide (word ("to")); if (s.name.size () > 200) s.name.resize (200); }
			if (k == "language") for (const auto& [c, n] : LANGUAGES) if (word ("to") == c) s.language = c;
			if (k == "startup") startWithWindows ();
			if (k == "words") { if (s.words) readAll (); else store.forget (); }
			store.keep (); state ();
		}
		else if (t == "hear") { hearing = yes ("on"); listen (!hearing); } // (so the keys can be typed)
		else if (t == "keys")
		{
			const auto n = [&] (const char* k) { const auto i = j.find (k); return i != j.end () && i->is_number_unsigned () ? i->get<uint64_t> () : 999; }; const auto i = n ("i"), v = n ("vk"), m = n ("mod");
			if (i < KEYS + store.set.buttons.size () && v < 256 && m < 16) { const Keys k {(UINT)v, (UINT)m}; for (auto& o : store.set.keys) if (v && o == k) o = {}; for (auto& o : store.set.buttons) if (v && o.keys == k) o.keys = {}; (i < KEYS ? store.set.keys[i] : store.set.buttons[i - KEYS].keys) = k; store.keep (); }
			hearing = false; listen (true); state ();
		}
		else if (t == "printscreen") { takePrintScreen (); state (); }
		else if (t == "new") { webHidden = true; web::hide (true); soon (0); }
		else if (t == "folder") { newFolder (); state (); }
		else if (t == "open") ShellExecuteW (nullptr, L"open", store.folder ().c_str (), nullptr, nullptr, SW_SHOWNORMAL);
		else if (t == "button") // one of yours, changed or new
		{
			auto& all = store.set.buttons; const auto i = j.find ("i"); if (i == j.end () || !i->is_number_unsigned () || *i > all.size () || *i >= 6) return; const size_t n = i->get<size_t> (); if (n == all.size ()) all.emplace_back ();
			Steps& b = all[n]; b.name = wide (word ("name")); if (b.name.size () > 40) b.name.resize (40); b.what.clear (); if (const auto q = j.find ("what"); q != j.end () && q->is_array ()) for (const auto& x : *q) if (x.is_string () && goodStep (x.get<std::string> ()) && b.what.size () < 12) b.what.push_back (x.get<std::string> ());
			store.keep (); state ();
		}
		else if (t == "unbutton") { auto& all = store.set.buttons; const auto i = j.find ("i"); if (i != j.end () && i->is_number_unsigned () && *i < all.size ()) { all.erase (all.begin () + i->get<int> ()); store.keep (); listen (true); state (); } }
		else if (t == "try") { const auto i = j.find ("i"); if (i != j.end () && i->is_number_unsigned () && *i < store.set.buttons.size ()) { webHidden = true; web::hide (true); soon (100 + i->get<int> ()); } }
		else if (t == "group") { if (!store.group (word ("name"))) web::send ({{"t", "sorry"}, {"text", "There's one called that already."}}); place (j, word ("name"), true); state (); }
		else if (t == "regroup") { if (!store.regroup (word ("name"), word ("to"))) web::send ({{"t", "sorry"}, {"text", "There's one called that already."}}); state (); }
		else if (t == "place") { place (j, word ("name"), yes ("on")); state (); }
		else if (t == "star") { for (const auto& x : those (j)) { Entry n = *store.find (x); n.star = yes ("on"); store.change (n); if (n.star && !n.clip ()) settle (x); } state (); }
		else if (t == "both") { const auto v = those (j); if (v.size () != 2) return; const Entry a = *store.find (v[0]), b = *store.find (v[1]); const auto p = load (a.at <= b.at ? a : b), q = load (a.at <= b.at ? b : a); const bool ok = p && q && copy (std::make_shared<const Image> (sideBySide (*p, *q))); web::send ({{"t", "sorry"}, {"text", ok ? "Both copied, side by side." : "They couldn't be copied. Try again."}}); }
		else if (t == "undo") { if (!bin.empty ()) bin.pop_back (); state (); }
		else if (t == "unmake") { if (job) job->stop = true; }
		else if (t == "leave") opened.clear ();
		else if (!e) return;
		else if (t == "bin") { bin.push_back (id); SetTimer (hwnd, BIN, 10000, nullptr); state (); }
		else if (t == "clip") { if (e->clip ()) { opened = id; showClip (); } }
		else if (t == "friend" || t == "nabbit")
		{
			std::error_code no; if (e->clip () && (store.isDraft (*e) || (t == "friend" && (double)fs::file_size (store.at (*e), no) > MOST * 1e6))) { web::send ({{"t", "sorry"}, {"text", t == "friend" ? "Making it small enough to send\u2026" : "Getting it ready\u2026"}}); makeClip (*e, {{"then", t}}); } else toNabbit (id, t);
		}
		else if (t == "make") { if (e->clip ()) makeClip (*e, j); }
		else if (e->clip () && t == "copy") { web::send ({{"t", copyFile (store.at (*e)) ? "copied" : "sorry"}, {"id", id}, {"text", "Another program is using the clipboard. Try again."}}); if (e->until && !store.isDraft (*e)) store.stay (id); }
		else if (e->clip () && t == "keep") { if (store.isDraft (*e)) return; Entry n = *e; const fs::path f = store.at (*e); n.until = 0; const Entry to = store.addClip (n, videos, f.extension ().c_str ()); n.file = to.file; if (MoveFileExW (f.c_str (), n.file.c_str (), MOVEFILE_COPY_ALLOWED)) store.change (n); else web::send ({{"t", "sorry"}, {"text", "It couldn't be saved there."}}); state (); }
		else if (t == "keep") { settle (id); state (); }
		else if (t == "show") { PIDLIST_ABSOLUTE p = nullptr; if (SUCCEEDED (SHParseDisplayName (store.at (*e).c_str (), nullptr, &p, 0, nullptr))) { SHOpenFolderAndSelectItems (p, 0, nullptr, 0); CoTaskMemFree (p); } }
		else if (e->clip ()) return;
		else if (const auto p = load (*e); !p) web::send ({{"t", "sorry"}, {"text", "That file couldn't be opened."}});
		else if (t == "copy") web::send ({{"t", copy (p) ? "copied" : "sorry"}, {"id", id}, {"text", "Another program is using the clipboard. Try again."}});
		else if (t == "text") Reader::get ().ask ({p, {0, 0, p->w, p->h}, true, true, [h = hwnd] (Reading r) { std::wstring w = textOf (r.words, 0, r.words.size ()); if (w.empty ()) for (const auto& q : r.codes) w += q.text + L" "; auto* x = new std::wstring (std::move (w)); if (!PostMessageW (h, WORDS2, r.able, (LPARAM)x)) delete x; }});
		else if (t == "pin") pin (p, shotOf (*e, p));
		else if (t == "edit") edit (shotOf (*e, p));
		else if (t == "png")
		{
			wchar_t f[2048]; wcsncpy (f, store.at (*e).stem ().c_str (), 2047); f[2047] = 0; OPENFILENAMEW o {}; o.lStructSize = sizeof o; o.hwndOwner = web::window (); o.lpstrFilter = L"PNG picture\0*.png\0"; o.lpstrFile = f; o.nMaxFile = 2048; o.lpstrDefExt = L"png"; o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
			if (GetSaveFileNameW (&o) && !writeFile (f, encode (*p, Kind::png))) web::send ({{"t", "sorry"}, {"text", "It couldn't be saved there."}});
		}
	}

	LRESULT message (UINT m, WPARAM w, LPARAM l)
	{
		if (m == taskbar) { tray (NIM_ADD); return 0; }
		switch (m)
		{
			case WM_HOTKEY: if (w >= 1 && (int)w <= KEYS) take ((int)w - 1); else if (w >= 100 && w < 106) take ((int)w); return 0;
			case STEP: step (); return 0;
			case MADE: made (); return 0;
			case HIDE: { const std::unique_ptr<Reading> r ((Reading*)l); hide (*r); return 0; }
			case TEXT_: { const std::unique_ptr<Reading> r ((Reading*)l); words (*r); return 0; }
			case TRAY: if (l == WM_LBUTTONUP) soon (0); else if (l == WM_RBUTTONUP) menu (); return 0;
			case WM_RENDERFORMAT: if (onBoard) givePng (*onBoard); return 0;
			case WM_RENDERALLFORMATS: if (onBoard && OpenClipboard (hwnd)) { if (GetClipboardOwner () == hwnd) givePng (*onBoard); CloseClipboard (); } return 0;
			case WM_DESTROYCLIPBOARD: if (!copying) onBoard = {}; return 0;
			case OPEN: pages (L"shots"); return 0;
			case REAP: std::erase_if (windows, [this] (const auto& x) { return !x->hwnd && x.get () != overlay && x.get () != preview && x.get () != scroller && x.get () != bar; }); if (count && std::none_of (windows.begin (), windows.end (), [this] (const auto& x) { return x.get () == count; })) count = nullptr; return 0;
			case SAVED:
			{
				const std::unique_ptr<std::string> id ((std::string*)l); store.writing.erase (*id); const auto next_ = after.find (*id); if (next_ != after.end ()) { const auto v = next_->second; after.erase (next_); if (w) for (const auto& x : v) toNabbit (*id, x); } if (w) { before.erase (*id); if (const Entry* e = store.find (*id)) read (*e); }
				if (!w && before.count (*id)) { store.change (before[*id]); tell (L"It couldn't be saved", L"It's still in Temp Copies. Look at the folder in Nabbshot's settings."); }
				else if (!w) { store.drop (*id); if (now.id == *id) now.id.clear (); if (preview) preview->say (L"It couldn't be saved"); else tell (L"It couldn't be saved", L"Look at the folder in Nabbshot's settings."); }
				state (); return 0;
			}
			case WORDS2: { const std::unique_ptr<std::wstring> x ((std::wstring*)l); if (x->empty ()) web::send ({{"t", "sorry"}, {"text", w ? "No words found in it." : "Windows can't read words yet: add a language with text recognition in its settings."}}); else { nabbshot::copyText (hwnd, *x); web::send ({{"t", "sorry"}, {"text", "Its text is copied."}}); } return 0; }
			case WORDS: { const std::unique_ptr<std::pair<std::string, std::wstring>> p ((std::pair<std::string, std::wstring>*)l); asked.erase (p->first); if (!w) able = false; else if (store.set.words) store.learn (p->first, p->second); return 0; }
			case WM_TIMER: if (w == BIN) { empty (); state (); } else if (w == TEMP) { if (store.waiting () && store.expire (Store::clock ())) state (); } else if (w == ROLL) roll (); else if (w == PART) { if (job) web::send ({{"t", "making"}, {"part", job->part.load ()}}); } else if (w == SOON) { KillTimer (hwnd, SOON); take (next); } return 0;
			case WM_ENDSESSION: if (w) { empty (); store.keep (); saver.reset (); } return 0;
			case WM_DESTROY: listen (false); if (icon.hWnd) Shell_NotifyIconW (NIM_DELETE, &icon); web::close (); store.keep (); PostQuitMessage (0); return 0;
			default: return DefWindowProcW (hwnd, m, w, l);
		}
	}
	static LRESULT CALLBACK proc (HWND h, UINT m, WPARAM w, LPARAM l)
	{
		if (m == WM_NCCREATE) { auto* a = (App*)((CREATESTRUCTW*)l)->lpCreateParams; a->hwnd = h; SetWindowLongPtrW (h, GWLP_USERDATA, (LONG_PTR)a); }
		auto* a = (App*)GetWindowLongPtrW (h, GWLP_USERDATA); return a ? a->message (m, w, l) : DefWindowProcW (h, m, w, l);
	}
};

// The build's own check: a picture of each screen, on a desktop made up for it.
static void pictures (const fs::path& to, const fs::path& desktop, float scale)
{
	const auto put = [&] (const wchar_t* n, const Image& i) { writeFile (to / n, encode (i, Kind::png)); };
	put (L"screen.png", *grab (true, true).image);
	const auto image = std::make_shared<const Image> (decode (readFile (desktop))); if (!*image) return;
	Desk d; d.image = image; d.monitors = {{{0, 0, image->w, image->h}, scale, true}}; d.windows = {{{70, 46, 1000, 682}, L"Charts", L"Nabbit", {{245, 100, 545, 562}, {790, 100, 280, 562}}}, {{1096, 270, 300, 396}, L"notes.txt", L"Notepad"}, {{0, 856, 1440, 44}, L"Taskbar"}}; d.front = 0;
	Look look; Overlay o (look, {}); const auto see = [&] (const wchar_t* n) { put (n, picture (image->w, image->h, [&] (Canvas& c) { o.drawOn (c); })); }; const auto drag = [&] (float a, float b, float c, float e) { o.mouse (a, b); o.press (); o.mouse ((a + c) / 2, (b + e) / 2); o.mouse (c, e); o.release (); };
	look.own = {0xB4E61D, 0x7A1FA2}; o.setUp (d, {10, 10, 100, 100}, scale); o.mouse (878, 308); see (L"1-choose.png"); o.wheel (-1); o.mouse (1250, 500); see (L"1-window.png");
	drag (250, 196, 788, 632); look.tool = Tool::mark; look.c = 0xFFFF00; drag (262, 216, 500, 216); look.tool = Tool::box; look.c = colour::red; drag (254, 280, 514, 310); look.tool = Tool::arrow; drag (610, 448, 520, 316);
	look.tool = Tool::text; o.mouse (566, 466); o.press (); o.release (); for (const wchar_t c : std::wstring (L"new number one")) o.type (c); o.key (VK_ESCAPE, false, false);
	look.tool = Tool::step; look.c = 0x0000FF; o.mouse (748, 294); o.press (); o.release (); o.mouse (748, 328); o.press (); o.release (); look.tool = Tool::pix; drag (576, 347, 728, 379); look.tool = Tool::blur; drag (290, 420, 470, 450);
	look.tool = Tool::circle; look.c = 0x00FF00; drag (560, 520, 700, 590); look.tool = Tool::pen; look.c = 0xFFFFFF; o.mouse (590, 555); o.press (); for (int i = 0; i < 40; i++) o.mouse (590 + (float)i * 2, 555 + 12 * std::sin ((float)i / 3)); o.release ();
	look.tool = Tool::arrow; look.c = colour::red; o.mouse (900, 800); see (L"2-draw.png"); if (scale == 1) { o.mouse (180, 407); o.press (); see (L"2-colour.png"); o.key (VK_RETURN, false, false); }
	{ // The other tools, picking words, and backdrops
		Overlay q (look, {}); const auto pic = [&] (const wchar_t* n) { put (n, picture (image->w, image->h, [&] (Canvas& c) { q.drawOn (c); })); }; const auto pull = [&] (float a, float b, float c, float e) { q.mouse (a, b); q.press (); q.mouse ((a + c) / 2, (b + e) / 2); q.mouse (c, e); q.release (); };
		q.setUp (d, {}, scale); pull (250, 130, 1064, 632); look.tool = Tool::spot; look.alts[0] = true; pull (252, 278, 512, 380); look.alts[0] = false; pull (800, 205, 1032, 448); look.tool = Tool::erase; look.size (Tool::erase) = 36; pull (572, 293, 730, 293); look.tool = Tool::zoom; look.c = 0xFFFF00; pull (360, 290, 640, 480); look.tool = Tool::ruler; look.c = 0x00FFFF; pull (802, 470, 1028, 470); look.tool = Tool::arrow; look.c = colour::red; pull (560, 560, 420, 420); q.key ('V', false, false); q.mouse (490, 490); q.press (); q.release (); pull (490, 490, 450, 540); q.mouse (900, 800); pic (L"7-tools.png");
		look.tool = Tool::cut; look.alts[2] = true; pull (500, 520, 505, 600); q.mouse (900, 800); pic (L"7-cut.png"); Hidden g (image, scale); put (L"7-shot.png", finished (*image, q.area (), q.ink (), g));
		q.setUp (d, {}, scale); pull (250, 196, 788, 632); q.key ('W', false, false); Reading r; int line = 0; for (const auto& [t, x, y, w] : std::initializer_list<std::tuple<const wchar_t*, int, int, int>> {{L"DECEMBER", 9, 10, 158}, {L"2026", 176, 10, 78}, {L"Neon", 64, 84, 26}, {L"Static", 94, 84, 38}, {L"Studio", 64, 98, 36}, {L"B", 104, 98, 8}, {L"38", 124, 98, 14}, {L"plays", 142, 98, 28}, {L"Static", 64, 118, 38}, {L"Bloom", 106, 118, 32}, {L"Hollow", 64, 132, 36}, {L"Arcade", 104, 132, 36}}) { static int lastY = -1; if (y != lastY) line++; lastY = y; r.words.push_back ({t, {x, y, w, y < 20 ? 20 : 10}, line}); } r.codes = {{L"https://github.com/N0lSES/Nabbshot", L"QR Code", {300, 200, 90, 90}}}; q.heard (Overlay::theWords, r); pull (320, 285, 380, 300); q.mouse (900, 800); pic (L"8-words.png"); q.key (VK_ESCAPE, false, false);
		look.drop = {}; q.key ('G', false, false); q.mouse (900, 30); pic (L"9-backdrop.png"); look.drop.fill = Backdrop::gradient; look.drop.blend = 5; look.drop.bar = look.drop.mark = true; look.drop.name = L"matt_404"; look.drop.size = Backdrop::wide; look.drop.shadow = 80; look.looks = {look.drop, {}}; look.looks[1].fill = Backdrop::plain; look.looks[1].colour = 0x0000FF; q.key ('G', false, false); q.key ('G', false, false); q.mouse (900, 30); pic (L"9-look.png"); look.drop = {}; look.looks.clear (); look.alts[2] = false;
	}
	{ // Choosing for something else, translating, and a long page
		Look l; l.taken = {0xFF0000, 0x7A1FA2, 0x0000FF, 0x1F6B4F, 0xFFFF00}; l.language = "es"; Overlay q (l, {}); const auto pic = [&] (const wchar_t* n) { put (n, picture (image->w, image->h, [&] (Canvas& c) { q.drawOn (c); })); }; const auto pull = [&] (float a, float b, float c, float e) { q.mouse (a, b); q.press (); q.mouse ((a + c) / 2, (b + e) / 2); q.mouse (c, e); q.release (); };
		q.setUp (d, {}, scale); q.want (For::colour); q.mouse (878, 308); pic (L"10-colour.png"); q.want (For::scroll); q.mouse (400, 400); pic (L"10-scroll.png"); q.want (For::shot); pull (250, 196, 788, 632); q.key ('W', false, false); Reading r; r.words = {{L"Neon", {64, 84, 26, 10}, 1}, {L"Static", {94, 84, 38, 10}, 1}, {L"Studio", {64, 98, 36, 10}, 2}, {L"Hollow", {64, 132, 36, 10}, 3}, {L"Arcade", {104, 132, 36, 10}, 3}}; q.heard (Overlay::theWords, r); q.mouse (900, 800); pic (L"11-words.png"); q.translate (); q.translated ({L"Est\u00E1tica de ne\u00F3n", L"Estudio", L"Arcade hueco"}, L""); q.mouse (900, 800); pic (L"11-translated.png");
		const Image page = decode (readFile (desktop.parent_path () / L"long.png")); if (page) { const int h = std::min (page.h, 600); Scroller w ({200, 100, page.w, h}, {}); w.setUp (scale); for (int y = 0; y + h <= page.h - 400; y += 120) w.see (crop (page, {0, y, page.w, h})); put (L"12-joining.png", picture (w.size ().w, w.size ().h, [&] (Canvas& c) { w.drawOn (c); })); }
	}
	{ // Shapes, brushes, stickers, and what there is to choose from
		Look l; Overlay q (l, {}); const auto pic = [&] (const wchar_t* n) { put (n, picture (image->w, image->h, [&] (Canvas& c) { q.drawOn (c); })); }; const auto pull = [&] (float a, float b, float c, float e) { q.mouse (a, b); q.press (); q.mouse ((a + c) / 2, (b + e) / 2); q.mouse (c, e); q.release (); }; const auto draws = [&] { picture (image->w, image->h, [&] (Canvas& c) { q.drawOn (c); }); };
		l.cut = Cut::star; q.setUp (d, {}, scale); q.mouse (700, 500); pic (L"13-shapes.png"); pull (420, 130, 980, 640); q.mouse (900, 830); pic (L"13-star.png"); l.cut = Cut::free; q.setUp (d, {}, scale); q.mouse (500, 200); q.press (); for (int i = 1; i <= 60; i++) { const float t = 6.2832f * (float)i / 60; q.mouse (700 - 200 * std::cos (t) - 0.f, 380 - (170 + 20 * std::sin (t * 5)) * std::sin (t)); } q.release (); q.mouse (900, 830); pic (L"13-hand.png"); l.cut = Cut::box;
		q.setUp (d, {}, scale); pull (250, 130, 1064, 600); l.tool = Tool::pen; int row = 0; for (int i = 0; i < (int)Brush::count; i++) for (const bool sp : {false, true}) { if (sp && !followsSpeed ((Brush)i)) continue; l.brush = (Brush)i; l.speed = sp; l.c = i == 5 ? 0x00FFFF : i % 2 ? 0xFFFF00 : 0xFFFFFF; l.size (Tool::pen) = i == 4 ? 26.f : i == 2 ? 16.f : 9.f; const float ox = sp ? 680.f : 275.f, oy = 165 + (float)i * 62; q.mouse (ox, oy); q.press (); for (int n = 1; n <= 70; n++) { q.mouse (ox + (float)n * 5, oy + 22 * std::sin ((float)n / 6)); if (sp) Sleep (n % 24 < 12 ? 1 : 12); } q.release (); row++; } (void)row; q.mouse (900, 830); pic (L"14-brushes.png");
		q.setUp (d, {}, scale); pull (250, 130, 1064, 600); l.tool = Tool::sticker; l.c = colour::red; int n = 0; for (const wchar_t* t : drawnStickers ()) { l.sticker = t; l.size (Tool::sticker) = 84; q.key ('J', false, false); q.mouse (310 + (float)(n % 5) * 160, 190 + (float)(n / 5) * 120); q.press (); q.release (); n++; } l.sticker = L"\U0001F525"; q.key ('J', false, false); q.mouse (980, 540); q.press (); q.release (); q.mouse (900, 830); pic (L"15-stickers.png"); q.popUpFor (true); draws (); pic (L"15-choose.png"); q.key (VK_ESCAPE, false, false);
		q.setUp (d, {}, scale); pull (250, 130, 1064, 600); l.tool = Tool::text; l.c = 0xFFFFFF; l.font = L"Georgia"; l.size (Tool::text) = 60; q.mouse (330, 300); q.press (); q.release (); for (const wchar_t c : std::wstring (L"Any font")) q.type (c); q.key (VK_ESCAPE, false, false); draws (); q.popUpFor (false); draws (); pic (L"16-fonts.png");
	}
	Hidden h (image, scale); const auto shot = std::make_shared<const Image> (finished (*image, o.area (), o.ink (), h)); put (L"3-shot.png", *shot);
	Preview p (shot, L"Copied and saved", {}); p.setUp (scale); put (L"4-preview.png", picture (p.size ().w, p.size ().h, [&] (Canvas& c) { p.drawOn (c); }));
	Menu m ({{L"Choose an area", L"PrtSc", {}, 1}, {L"This window", L"Alt PrtSc", {}}, {L"Whole screen", L"Shift PrtSc", {}}, {L"In 3 seconds", L"", {}}, {L"Your shots", L"", {}, 2}, {L"Settings", L"", {}}, {L"Quit", L"", {}, 3}}); m.setUp (scale); put (L"5-menu.png", picture (m.size ().w, m.size ().h, [&] (Canvas& c) { m.drawOn (c); }));
	Shot again; again.desk.image = shot; again.area = {0, 0, shot->w, shot->h}; again.desk.monitors = {{{0, 0, 1440, 900}, scale, true}}; Overlay e (look, {}); e.setUp (again, {300, 80, shot->w * 3 / 2, shot->h * 3 / 2}, scale); put (L"6-change.png", picture (1440, 900, [&] (Canvas& c) { e.drawOn (c); }));
}

int WINAPI wWinMain (HINSTANCE me, HINSTANCE, PWSTR, int)
{
	fs::path data = special (FOLDERID_RoamingAppData) / L"Nabbit" / L"Nabbshot", cache = special (FOLDERID_LocalAppData) / L"Nabbit" / L"Nabbshot", shots = special (FOLDERID_Pictures) / L"Nabbit" / L"Nabbshots", check, desktop;
	bool quiet = false; float scale = 1; int n = 0; fs::path movies = special (FOLDERID_Videos) / L"Nabbit" / L"Nabbshots"; LPWSTR* a = CommandLineToArgvW (GetCommandLineW (), &n);
	for (int i = 1; i < n; i++) { if (!wcscmp (a[i], L"--quiet")) quiet = true; if (!wcscmp (a[i], L"--check") && i + 2 < n) { check = fs::absolute (a[i + 1]); desktop = a[i + 2]; if (i + 3 < n) scale = (float)_wtof (a[i + 3]); } }
	LocalFree (a);
	if (check.empty ())
	{
		CreateMutexW (nullptr, TRUE, L"NabbitNabbshot"); if (GetLastError () == ERROR_ALREADY_EXISTS) { if (const HWND h = FindWindowW (L"NabbitNabbshot", nullptr)) { AllowSetForegroundWindow (ASFW_ANY); PostMessageW (h, OPEN, 0, 0); } return 0; }
	}
	else { data = check / L"data"; cache = check / L"cache"; shots = check / L"shots"; movies = check / L"videos"; }
	if (FAILED (OleInitialize (nullptr))) return 1;
	int code = 0;
	{
		App app (me, data, shots, cache, movies);
		if (check.empty ()) app.start (quiet);
		else
		{
			app.testing = true; pictures (check, desktop, scale); const auto i = decode (readFile (desktop)); const Box parts[] = {{250, 196, 538, 436}, {802, 214, 228, 228}, {1096, 270, 300, 396}, {70, 46, 1000, 682}, {0, 0, 1440, 900}}; const wchar_t* const names[][3] = {{L"Nabbit", L"Charts", L"Area"}, {L"Nabbit", L"Now playing", L"Area"}, {L"Notepad", L"notes.txt", L"Window"}, {L"Nabbit", L"Charts", L"Window"}, {L"", L"", L"Screen"}};
			if (i) for (int k = 4; k >= 0; k--) { const Image c = crop (i, parts[k]); Entry e = app.store.add (names[k][0], names[k][1], utf8 (names[k][2]), c.w, c.h); if (k > 2) { e.at -= 86400; app.store.change (e); } writeFile (app.store.at (e), encode (c, Kind::webp)); }
			{ // a recording for the trim page, with something moving in it
				const fs::path d = app.store.drafts / L"r1"; std::error_code no; fs::create_directories (d, no); if (auto f = i ? newFilm (d / L"video.mp4", 1000, 682, 30, 6000000, 0) : nullptr) { std::vector<uint8_t> v; for (int n = 0; n < 120; n++) { Image c = crop (i, {70, 46, 1000, 682}); for (int y = 330; y < 370; y++) for (int x = 200 + n * 3; x < 240 + n * 3; x++) c.at (x, y) = 0xFFFF0000; toNv12 (c.px.data (), 1000, 1000, 682, v); addFrame (*f, v, n * 10000000LL / 30, 10000000 / 30); } if (finish (*f)) { Wave w; w.open (d / L"pc.wav"); const std::vector<int16_t> hush (48000 * 8); w.add (hush.data (), 192000); w.close (); app.testClip (d); } }
			}
			web::pictures (check, [&] (int c) { code = c; PostQuitMessage (0); }); app.pages (L"shots"); if (!web::isOpen ()) PostQuitMessage (0);
		}
		MSG m; while (GetMessageW (&m, nullptr, 0, 0) > 0) { TranslateMessage (&m); DispatchMessageW (&m); }
		if (!check.empty ()) web::close ();
	}
	OleUninitialize ();
	return code;
}
