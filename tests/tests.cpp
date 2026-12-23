#include "grab.h"
#include "ink.h"
#include "overlay.h"
#include "store.h"
#include <cstdio>

using namespace nabbshot;
static int bad = 0, count = 0;
#define IS(x) do { count++; if (!(x)) { bad++; printf ("NOT SO, line %d: %s\n", __LINE__, #x); } } while (0)

static Image noise (int w, int h, uint32_t seed = 7) { Image i (w, h); for (auto& p : i.px) { seed = seed * 1664525 + 1013904223; p = 0xFF000000u | (seed >> 8); } return i; }
static bool same (const Image& a, const Image& b) { return a.w == b.w && a.h == b.h && a.px == b.px; }
static float srgb (float v) { v /= 255; return v <= 0.04045f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); }

static void files ()
{
	for (const auto& i : {noise (61, 43), noise (1, 1), noise (300, 2), Image (500, 400, 0xFF123456)}) for (const Kind k : {Kind::webp, Kind::png}) { const auto d = encode (i, k); IS (!d.empty ()); IS (same (decode (d), i)); }
	Image soft (200, 120); for (int y = 0; y < 120; y++) for (int x = 0; x < 200; x++) soft.at (x, y) = 0xFF000000u | (uint32_t)x << 16 | (uint32_t)y << 8 | 90;
	const auto j = decode (encode (soft, Kind::jpg)); IS (j.w == 200 && j.h == 120); int most = 0; if (j.px.size () == soft.px.size ()) for (size_t n = 0; n < j.px.size (); n++) for (int c = 0; c < 24; c += 8) most = std::max (most, std::abs ((int)((j.px[n] >> c) & 255) - (int)((soft.px[n] >> c) & 255))); IS (most < 12);
	IS (!decode ({})); IS (!decode ({1, 2, 3, 4, 5})); auto cut = encode (noise (90, 90), Kind::webp); cut.resize (cut.size () / 2); IS (!decode (cut)); cut = encode (noise (90, 90), Kind::png); cut.resize (30); IS (!decode (cut));
	const Image n = noise (40, 30), c = crop (n, {35, 25, 50, 50}); IS (c.w == 5 && c.h == 5 && c.at (0, 0) == n.at (35, 25) && c.at (4, 4) == n.at (39, 29)); IS (!crop (n, {60, 0, 5, 5}));
}
static void hiding ()
{
	const Image flat (50, 40, 0xFF405060); IS (same (blurred (flat, 6), flat)); IS (same (pixelated (flat, 12), flat));
	const Image n = noise (80, 60), p = pixelated (n, 12); bool blocks = true; for (int y = 0; y < 60; y++) for (int x = 0; x < 80; x++) blocks = blocks && p.at (x, y) == p.at (x / 12 * 12, y / 12 * 12); IS (blocks);
	const Image b = blurred (n, 7); int lo = 255, hi = 0; for (const auto v : b.px) { lo = std::min (lo, (int)(v & 255)); hi = std::max (hi, (int)(v & 255)); } IS (hi - lo < 70); IS (blurred (Image (3, 2, 0xFF010203), 50).at (2, 1) == 0xFF010203);
	// What's hidden really isn't in the finished shot.
	Shape s; s.t = Tool::pix; s.pts = {{24, 12}, {60, 48}}; auto pic = std::make_shared<const Image> (n); Hidden h (pic, 1); const Image f = finished (n, {10, 5, 60, 50}, {s}, h);
	IS (f.w == 60 && f.h == 50); bool in = true, out = true; for (int y = 0; y < f.h; y++) for (int x = 0; x < f.w; x++) { const int a = x + 10, c = y + 5; if (a >= 24 && a < 60 && c >= 12 && c < 48) in = in && f.at (x, y) == h.pix ().at (a, c); else out = out && f.at (x, y) == n.at (a, c); } IS (in); IS (out);
}
static void colours ()
{
	const Tone t; bool exact = true; for (int v = 0; v < 256; v++) { const float l = srgb ((float)v); const uint32_t p = t (l, l, l, 1); exact = exact && (int)(p & 255) == v; } IS (exact); // on an HDR screen, ordinary windows come out exactly as they are
	IS (Tone::half (0x3C00) == 1.f && Tone::half (0) == 0.f && Tone::half (0xC000) == -2.f && Tone::half (0x3800) == 0.5f && Tone::half (0x7E00) == 0.f && std::abs (Tone::half (0x0001) - 5.96e-8f) < 1e-9f);
	IS (t (5, 5, 5, 1) == 0xFFFFFFFFu); IS (t (-1, 0, 0, 1) == 0xFF000000u); IS (t (8, 8, 8, 8) == 0xFFFFFFFFu);
	int was = -1; bool up = true; for (int i = 0; i < 400; i++) { const int v = (int)(t ((float)i / 50, (float)i / 50, (float)i / 50, 8) & 255); up = up && v >= was; was = v; } IS (up); // brighter is never darker
	IS ((t (2, 2, 2, 8) & 255) < 255 && (t (4, 4, 4, 8) & 255) > (t (2, 2, 2, 8) & 255)); IS (t (0.3f, 0.3f, 0.3f, 8) == t (0.3f, 0.3f, 0.3f, 1));
	const uint32_t r = t (6, 0.6f, 0.6f, 8); IS (((r >> 16) & 255) > 230 && (r & 255) < 120); // red stays red
}
static void names ()
{
	SYSTEMTIME t {}; t.wYear = 2026; t.wMonth = 12; t.wDay = 3; t.wHour = 9; t.wMinute = 5; t.wSecond = 7;
	IS (fileName (L"{app} {date} {time}", L"Nabbit", L"x", t, 1, 2) == L"Nabbit 2026-12-03 09.05.07"); IS (fileName (L"{title}-{width}x{height}", L"a", L"What? <1/2>: \"yes\"", t, 30, 20) == L"What 1 2 yes -30x20" || fileName (L"{title}", L"a", L"a/b", t, 1, 1) == L"a b");
	IS (fileName (L"..\\..\\{app}", L"C:\\Windows", L"", t, 1, 1).find_first_of (L"\\/:") == std::wstring::npos); IS (fileName (L"", L"", L"", t, 1, 1) == L"Shot 2026-12-03 09.05.07"); IS (fileName (L"con", L"", L"", t, 1, 1) != L"con"); IS (fileName (L"{title}", L"", std::wstring (900, L'a'), t, 1, 1).size () <= 120); IS (fileName (L"{app}", L"", L"", t, 1, 1) == L"Screen"); IS (fileName (L"a. . .", L"", L"", t, 1, 1) == L"a");
	IS (fileName (L"{app}", L"{title}", L"no", t, 1, 1) == L"{title}");
	IS (keysName ({VK_SNAPSHOT, MOD_CONTROL | MOD_SHIFT}) == L"Ctrl + Shift + Print Screen"); IS (keysShort ({VK_SNAPSHOT, MOD_ALT}) == L"Alt PrtSc"); IS (keysName ({}) == L"Not set"); IS (keysName ({VK_F5, 0}) == L"F5");
}
static void keeping ()
{
	wchar_t tmp[MAX_PATH + 1]; GetTempPathW (MAX_PATH, tmp); const fs::path at = fs::path (tmp) / (L"nabbshot-test-" + std::to_wstring (GetCurrentProcessId ())); std::error_code no;
	{
		Store s (at / L"data", at / L"shots"); const Settings plain; IS (s.set.toJson () == plain.toJson ()); s.set.keys[4] = {VK_F9, MOD_CONTROL}; s.set.kind = Kind::jpg; s.set.name = L"\u00E9 {app}"; s.set.last = {-5, 6, 70, 80}; s.set.own = {0x123456, 0xABCDEF}; s.keep ();
		const auto a = s.add (L"Nabbit", L"Caf\u00E9", "Area", 10, 20), b = s.add (L"Nabbit", L"Caf\u00E9", "Area", 10, 20); IS (a.file != b.file && a.id != b.id); IS (s.all ().front ().id == b.id); IS (a.file.ends_with (L".jpg"));
		s.writing.insert (b.id); writeFile (s.at (a), encode (noise (10, 20), Kind::jpg)); s.look (); IS (s.find (a.id) && s.find (b.id)); s.writing.clear (); s.look (); IS (s.find (a.id) && !s.find (b.id)); // (one never arrived)
		writeFile (s.folder () / L"mine.png", encode (noise (5, 5), Kind::png)); writeFile (s.folder () / L"notes.txt", {1, 2}); s.look (); IS (s.all ().size () == 2);
	}
	{
		Store s (at / L"data", at / L"shots"); IS (s.set.kind == Kind::jpg && s.set.keys[4] == (Keys {VK_F9, MOD_CONTROL}) && s.set.name == L"\u00E9 {app}" && s.set.last == (Box {-5, 6, 70, 80}) && s.set.own.size () == 2 && s.set.own[1] == 0xABCDEF); IS (s.all ().size () == 2); s.look (); IS (s.all ().size () == 2);
		bool title = false; for (const auto& e : s.all ()) title = title || wide (e.title) == L"Caf\u00E9"; IS (title); const auto e = s.all ().front (); s.drop (e.id); IS (!s.find (e.id));
	}
	{ // Temporary copies: gone after half an hour, unless they're kept; and nothing else is ever deleted.
		Store s (at / L"data2", at / L"shots2"); const auto t = s.add (L"App", L"", "Area", 4, 4, true), k = s.add (L"App", L"", "Area", 4, 4, true), n = s.add (L"App", L"", "Area", 4, 4); const auto d = encode (noise (4, 4), Kind::png); for (const auto& e : {t, k, n}) writeFile (s.at (e), d);
		IS (t.file.starts_with (L"Temp Copies\\") && t.until > t.at && !n.until && s.waiting ()); s.look (); IS (s.all ().size () == 3); IS (!s.expire (Store::clock ())); const auto was = s.at (k), to = s.at (s.settle (k.id)); IS (to.parent_path () == s.folder () && s.find (k.id)->until == 0); fs::rename (was, to); s.look (); IS (s.all ().size () == 3);
		writeFile (s.folder () / L"Temp Copies" / L"yours.png", d); { Store again (at / L"data2", at / L"shots2"); IS (again.waiting ()); again.writing.insert (t.id); IS (!again.expire (Store::clock () + 1801)); again.writing.clear (); IS (again.expire (Store::clock () + 1801) && !again.find (t.id) && !again.waiting ()); IS (!fs::exists (again.at (t), no) && fs::exists (again.at (n), no) && fs::exists (to, no) && fs::exists (again.folder () / L"Temp Copies" / L"yours.png", no)); }
		Entry odd = n; odd.until = 5; s.change (odd); IS (!s.expire (Store::clock ()) && fs::exists (s.at (n), no)); // (a file that isn't in Temp Copies stays, whatever the list says)
	}
	Settings z; z.fromJson (json::parse (R"({"keys":{"area":[999,1],"window":"no","screen":[65,99],"again":[-4,2]},"kind":77,"copy":"yes","folder":"..\\up","last":[1,2,"3",4],"name":5,"tool":-3,"size":99999999999})")); IS (z.toJson () == Settings ().toJson ()); z.fromJson (json::array ());
	writeFile (at / L"data" / L"shots.json", {'[', '{', '}', ',', '5', ']'}); writeFile (at / L"data" / L"settings.json", {'{', '"'}); { Store s (at / L"data", at / L"shots"); IS (s.all ().empty ()); IS (s.set.copy); }
	fs::remove_all (at, no);
}
static void using_ ()
{
	const auto pic = std::make_shared<const Image> (noise (1000, 700)); Desk d; d.image = pic; d.monitors = {{{0, 0, 600, 700}, 1, true}, {{600, 0, 400, 500}, 1.5f}}; d.windows = {{{100, 100, 300, 200}, L"Top", L"App", {{100, 130, 300, 170}, {120, 140, 80, 40}}}, {{50, 50, 500, 500}, L"Under", L"App"}};
	Look look; Shot got; Image out; Then then {}; int done = 0; Overlay o (look, {[&] (Shot s, Image i, Then t) { got = std::move (s); out = std::move (i); then = t; done++; }, {}, {}, {}});
	const auto draw = [&] { picture (1000, 700, [&] (Canvas& c) { o.drawOn (c); }); }; const auto click = [&] (float x, float y) { o.mouse (x, y); o.press (); o.release (); }; const auto drag = [&] (float a, float b, float c, float e) { o.mouse (a, b); o.press (); o.mouse ((a + c) / 2, (b + e) / 2); o.mouse (c, e); o.release (); };
	const auto fresh = [&] { o.setUp (d, {}, 1); };
	fresh (); draw (); click (150, 150); IS (!o.picking () && o.area () == (Box {100, 100, 300, 200})); // a click takes the window on top
	fresh (); o.mouse (150, 150); o.wheel (-1); click (150, 150); IS (o.area () == (Box {100, 130, 300, 170})); fresh (); click (700, 400); IS (o.area () == (Box {600, 0, 400, 500})); // its part; the screen, where there's no window
	fresh (); drag (400, 300, 200, 120); IS (o.area () == (Box {200, 120, 200, 180})); drag (200, 120, 250, 150); IS (o.area () == (Box {250, 150, 150, 150})); drag (400, 225, 240, 225); IS (o.area () == (Box {240, 150, 10, 150})); // drawn backwards, by its corner, and turned inside out
	fresh (); drag (100, 100, 5000, 5000); IS (o.area ().right () <= 1000 && o.area ().bottom () <= 700);
	fresh (); drag (100, 100, 400, 400); look.tool = Tool::box; drag (150, 150, 250, 250); look.tool = Tool::arrow; drag (300, 300, 200, 350); IS (o.ink ().size () == 2); click (300, 200); IS (o.ink ().size () == 2); // (a click isn't an arrow)
	o.key ('Z', true, false); IS (o.ink ().size () == 1); o.key ('Z', true, true); IS (o.ink ().size () == 2); o.key ('Z', true, false); look.tool = Tool::step; click (200, 300); click (220, 300); IS (o.ink ().size () == 3 && o.ink ().back ().n == 2); o.key ('Y', true, false); IS (o.ink ().size () == 3); // nothing to redo once something new is drawn
	o.key ('T', false, false); IS (o.tool () == Tool::text); click (150, 300); for (const wchar_t c : std::wstring (L"hey\b\bi\rP")) o.type (c); o.key ('P', false, false); IS (o.tool () == Tool::text); IS (o.ink ().back ().text == L"hi\nP"); o.key (VK_ESCAPE, false, false); draw (); click (350, 350); o.key (VK_ESCAPE, false, false); IS (o.ink ().size () == 4); // (empty text isn't kept)
	o.key ('V', false, false); drag (150, 200, 170, 230); IS (o.ink ().front ().a ().x == 170 || o.ink ().front ().b ().x == 270); o.key (VK_DELETE, false, false); IS (o.ink ().size () == 3); o.key ('Z', true, false); IS (o.ink ().size () == 4); o.key ('Z', true, false); IS (o.ink ().front ().a ().x == 150);
	draw (); o.key (VK_RETURN, false, false); IS (done == 1 && then == Then::copy && out.w == 300 && out.h == 300); IS (got.title == L"Top" && got.kind == L"Area" && got.ink.size () == 4);
	// Opened again, bigger than there's room for: what's drawn lands in the same place on the picture.
	Shot s; s.desk.image = pic; s.desk.monitors = {{{0, 0, 600, 500}, 1, true}}; s.area = {0, 0, 1000, 700}; s.id = "x"; o.setUp (s, {50, 40, 500, 350}, 1); look.tool = Tool::pix; drag (100, 90, 150, 140); draw (); IS (o.ink ().size () == 1 && std::abs (o.ink ()[0].a ().x - 100) < 1 && std::abs (o.ink ()[0].b ().y - 200) < 1); drag (560, 450, 580, 470); IS (o.area () == (Box {0, 0, 1000, 700}));
	o.key ('S', true, false); IS (done == 2 && then == Then::save && out.w == 1000 && got.id == "x" && out.at (0, 0) == pic->at (0, 0)); o.setUp (s, {50, 40, 500, 350}, 1); o.key (VK_F3, false, false); IS (then == Then::pin && same (out, *pic));
	// Colours and thickness: left of the box, or right of it when there's no room.
	look.c = colour::red; look.size = 1; look.tool = Tool::line; fresh (); drag (100, 100, 400, 500); draw (); click (36, 150); IS (look.c == 0xFFD23F && o.area () == (Box {100, 100, 300, 400})); draw (); click (73, 352); IS (look.size == 2); fresh (); drag (10, 100, 300, 500); draw (); click (334, 120); IS (look.c == colour::red && !o.picking ());
	// A colour of your own: typed, dragged, and taken from the picture.
	fresh (); drag (100, 100, 400, 500); drag (150, 150, 300, 200); draw (); click (36, 311); draw (); for (const char c : std::string ("2468ac")) o.key ((UINT)toupper (c), false, false); IS (look.c == 0x2468AC); o.key (VK_RETURN, false, false); IS (look.own == (std::vector<uint32_t> {0x2468AC}) && o.ink ().size () == 1 && o.ink ()[0].c == colour::red);
	draw (); click (36, 311); draw (); drag (150, 300, 274, 268); draw (); IS ((look.c >> 16 & 255) + (look.c & 255) > 200 && look.own.size () == 1); { const auto was = look.c; drag (295, 300, 295, 268); draw (); IS (look.c != was && (look.c >> 16) == 255); } o.key (VK_ESCAPE, false, false); IS (look.own.size () == 2 && !o.picking ());
	draw (); click (36, 311); draw (); click (150, 505); o.mouse (222, 333); draw (); o.press (); o.release (); IS (look.c == (pic->at (222, 333) & 0xFFFFFF)); click (390, 490); IS (look.own.size () == 3 && look.own[0] == look.c && o.ink ().size () == 1);
	for (const uint32_t c : {0xFF2A1Fu, 0x000000u, 0xFFFFFFu, 0x123456u, 0x808080u, 0x00FF7Fu}) { float a = 0, b = 0, d2 = 0; toHsv (c, a, b, d2); const uint32_t e = fromHsv (a, b, d2); bool near_ = true; for (int k = 0; k < 24; k += 8) near_ = near_ && std::abs ((int)((c >> k) & 255) - (int)((e >> k) & 255)) <= 1; IS (near_); }
	// Something drawn can be clicked and changed.
	o.key ('V', false, false); click (225, 175); draw (); click (36, 150); IS (o.ink ()[0].c == 0xFFD23F); o.key ('Z', true, false); IS (o.ink ()[0].c == colour::red);
	// Every button does something without falling over, at every size.
	for (const float z : {1.f, 1.5f, 3.f}) for (const Box b : {Box {0, 0, 1000, 700}, Box {2, 2, 9, 9}, Box {980, 680, 20, 20}, Box {0, 0, 1000, 40}}) { Desk q = d; q.monitors = {{{0, 0, 1000, 700}, z, true}}; o.setUp (q, {}, z); drag ((float)b.x, (float)b.y, (float)b.right (), (float)b.bottom ()); draw (); for (int x = 5; x < 1000; x += 105) for (int y = 5; y < 700; y += 62) { o.mouse ((float)x, (float)y); draw (); if ((x + y) % 7 == 0) { o.press (); o.release (); } if (o.picking ()) break; } }
}
static void desk ()
{
	const Desk d = grab (true, true); IS (d.image && d.image->w >= 640 && d.image->h >= 480 && !d.monitors.empty ()); bool solid = true; for (const auto p : d.image->px) solid = solid && p >> 24 == 255; IS (solid);
	printf ("this screen: %d x %d, %d windows%s\n", d.image->w, d.image->h, (int)d.windows.size (), d.monitors[0].hdr ? ", HDR" : "");
	const HWND h = CreateWindowExW (0, L"STATIC", L"Find me", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 50, 320, 240, nullptr, nullptr, nullptr, nullptr); for (int i = 0; i < 20; i++) { MSG m; while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW (&m); Sleep (10); }
	const Desk e = grab (false, true); bool found = false; for (const auto& w : e.windows) if (w.title == L"Find me") found = w.box.w > 200 && w.box.w <= 320; IS (found);
	const Image n = noise (33, 21); IS (copyPicture (h, n)); IS (IsClipboardFormatAvailable (CF_DIBV5) && IsClipboardFormatAvailable (CF_BITMAP)); if (OpenClipboard (h)) { const HANDLE g = GetClipboardData (RegisterClipboardFormatW (L"PNG")); const auto* p = (const uint8_t*)GlobalLock (g); IS (p && same (decode ({p, p + GlobalSize (g)}), n)); GlobalUnlock (g); CloseClipboard (); } IS (copyText (h, L"#FF2A1F")); DestroyWindow (h);
}
int wmain ()
{
	setvbuf (stdout, nullptr, _IONBF, 0); OleInitialize (nullptr); IS (Ui::get ().fonts); const std::pair<const char*, void (*) ()> all[] = {{"files", files}, {"hiding", hiding}, {"colours", colours}, {"names", names}, {"keeping", keeping}, {"using", using_}, {"desk", desk}};
	for (const auto& [n, f] : all) { printf ("%s\n", n); f (); }
	printf ("%d checks, %d wrong\n", count, bad); return bad != 0;
}
