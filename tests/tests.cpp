#include "net.h"
#include "nabbit.h"
#include "clip.h"
#include "bar.h"
#include "record.h"
#include "image.h"
#include "scroll.h"
#include "grab.h"
#include "ink.h"
#include "overlay.h"
#include "store.h"
#include "read.h"
#include <cstdio>
#include <cstring>

using namespace nabbshot;
extern const char* const QR;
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
static void changing ()
{
	// The eraser: flat and gently changing backgrounds come back as they were.
	const Image flat (200, 120, 0xFF284868); Image soiled = flat; for (int y = 50; y < 60; y++) for (int x = 40; x < 150; x += 3) soiled.at (x, y) = 0xFFFFFFFF; auto pic = std::make_shared<const Image> (soiled); Hidden h (pic, 1); Shape e; e.t = Tool::erase; e.size = 1; e.pts = {{36, 55}, {155, 55}}; IS (same (finished (soiled, {0, 0, 200, 120}, {e}, h), flat));
	Image ramp (300, 200); for (int y = 0; y < 200; y++) for (int x = 0; x < 300; x++) ramp.at (x, y) = 0xFF000000u | (uint32_t)(40 + x / 2) << 16 | (uint32_t)(30 + y / 2) << 8 | 90; Image dirty = ramp; for (int y = 80; y < 120; y++) for (int x = 100; x < 200; x++) dirty.at (x, y) = 0xFF000000; std::vector<uint8_t> mask (dirty.px.size ()); for (int y = 78; y < 122; y++) for (int x = 98; x < 202; x++) mask[(size_t)y * 300 + (size_t)x] = 1; heal (dirty, mask); int most = 0; for (size_t i = 0; i < ramp.px.size (); i++) for (int c = 0; c < 24; c += 8) most = std::max (most, std::abs ((int)((ramp.px[i] >> c) & 255) - (int)((dirty.px[i] >> c) & 255))); printf ("eraser on a gradient: %d of 255 off at most\n", most); IS (most <= 4);
	std::vector<uint8_t> all (flat.px.size (), 1); Image k = flat; heal (k, all); IS (same (k, flat)); // (nothing to go by: left alone)
	// Spotlights: lit parts untouched, the rest darker, and two of them don't cancel out.
	const Image n = noise (120, 90); auto np = std::make_shared<const Image> (n); Hidden hn (np, 1); Shape a; a.t = Tool::spot; a.alt = true; a.pts = {{10, 10}, {60, 50}}; Shape b = a; b.pts = {{40, 30}, {90, 80}}; const Image l = finished (n, {0, 0, 120, 90}, {a, b}, hn); IS (l.at (20, 20) == n.at (20, 20) && l.at (50, 40) == n.at (50, 40) && l.at (80, 70) == n.at (80, 70)); IS ((l.at (110, 5) & 255) <= (n.at (110, 5) & 255) && l.at (110, 5) != n.at (110, 5));
	// Cutting: rows go, the rest closes up; never everything; overlapping cuts count once.
	Shape c; c.t = Tool::cut; c.pts = {{30, 20}, {34, 50}}; Image o = finished (n, {0, 0, 120, 90}, {c}, hn); IS (o.w == 120 && o.h == 60 && o.at (7, 19) == n.at (7, 19) && o.at (7, 20) == n.at (7, 50) && o.at (119, 59) == n.at (119, 89)); Shape c2 = c; c2.pts = {{0, 40}, {1, 60}}; Shape v = c; v.pts = {{100, 5}, {130, 9}}; o = finished (n, {0, 0, 120, 90}, {c, c2, v}, hn); IS (o.w == 100 && o.h == 50); IS (finishedSize ({0, 0, 120, 90}, {c, c2, v}) == (Box {0, 0, 100, 50})); c.pts = {{0, -9}, {5, 500}}; IS (finished (n, {0, 0, 120, 90}, {c}, hn).h == 90); c.pts = {{30, 20}, {34, 50}}; c.alt = true; o = finished (n, {10, 10, 100, 70}, {c}, hn); IS (o.w == 100 && o.h == 40);
}
static void setting ()
{
	const Image n = noise (200, 100); Backdrop b; b.fill = Backdrop::plain; b.colour = 0x123456; b.pad = 10; b.round = 30; b.shadow = 0; Image o = onBackdrop (n, b, {}, 1); const int x = (o.w - 200) / 2, y = (o.h - 100) / 2; IS (x > 5 && y == x && o.at (0, 0) == 0xFF123456 && o.at (x, y) == 0xFF123456 && o.at (x + 100, y + 50) == n.at (100, 50)); IS (backdropSize ({0, 0, 200, 100}, b, {}, 1) == (Box {0, 0, o.w, o.h}));
	b.pad = 0; b.round = 0; IS (same (onBackdrop (n, b, {}, 1), n)); b.pad = 10; b.shadow = 100; o = onBackdrop (n, b, {}, 1); IS ((o.at (o.w / 2, y + 103) & 255) < 0x56 && o.at (o.w / 2, y + 99) == n.at (o.w / 2 - x, 99));
	b.size = Backdrop::square; o = onBackdrop (n, b, {}, 1); IS (o.w == o.h && o.w > 200); b.size = Backdrop::tall; o = onBackdrop (n, b, {}, 1); IS (std::abs (o.w * 16 - o.h * 9) <= 16); b.size = Backdrop::typed; b.w = 400; b.h = 300; o = onBackdrop (n, b, {}, 1); IS (o.w == 400 && o.h == 300 && o.at (200, 150) == n.at (100, 50)); b.w = 100; b.h = 80; o = onBackdrop (n, b, {}, 1); IS (o.w == 100 && o.h == 80); o = onBackdrop (n, b, {}, 0.5f); IS (o.w == 50 && o.h == 40);
	b.size = Backdrop::fit; Beside two; two.second = std::make_shared<const Image> (noise (50, 50, 3)); b.two = true; b.bar = b.mark = true; b.name = L"me"; o = onBackdrop (n, b, two, 1); IS (o.w > 300); for (int f = 0; f < 4; f++) { b.fill = f; two.picture = two.second; IS ((bool)onBackdrop (n, b, two, 1.5f)); }
	Backdrop c; c.fromJson (b.toJson ()); IS (c == b); c = {}; c.fromJson (nlohmann::json::parse (R"({"fill":9,"pad":-5,"w":999999,"name":7,"always":"yes","blend":55})")); IS (c == Backdrop {}); const Image s = resized (n, 200, 100); IS (same (s, n)); IS (resized (Image (90, 70, 0xFF102030), 31, 17).at (30, 16) == 0xFF102030); IS (resized (Image (9, 7, 0xFF102030), 40, 40).at (39, 39) == 0xFF102030);
	Image red (100, 100, 0xFF202020); for (int i = 0; i < 3000; i++) red.px[(size_t)i] = 0xFFE02020; const auto two2 = coloursOf (red); IS (((two2.first >> 16) & 255) > ((two2.first >> 8) & 255) + 60); coloursOf (Image (1, 1)); 
	// A logo can be see-through.
	Backdrop m; m.fill = Backdrop::plain; m.colour = 0xFFFFFF; m.mark = true; m.shadow = 0; Beside lg; auto li = std::make_shared<Image> (24, 24, 0x00FF0000u); for (int i = 0; i < 24 * 12; i++) li->px[(size_t)i] = 0xFF0000FFu; lg.logo = li; o = onBackdrop (n, m, lg, 1); IS (o.at (o.w - 14 - 12, o.h - 14 - 4) == 0xFFFFFFFF && o.at (o.w - 14 - 12, o.h - 14 - 20) == 0xFF0000FF);
}
static void reading ()
{
	std::vector<Word> w {{L"total", {200, 52, 40, 12}, 3}, {L"Hello", {10, 10, 40, 12}, 0}, {L"there", {54, 11, 40, 12}, 0}, {L"next", {10, 50, 30, 12}, 1}, {L"far", {10, 100, 30, 12}, 2}}; arrange (w); IS (textOf (w, 0, 9) == L"Hello there\r\n\r\nnext\ttotal\r\n\r\nfar"); IS (textOf (w, 0, 9, true) == L"Hello there next total far"); IS (textOf ({}, 0, 0).empty ()); IS (textOf ({{L"exam-", {0, 0, 9, 9}, 0}, {L"ple", {0, 12, 9, 9}, 1}}, 0, 1, true) == L"example"); IS (textOf ({{L"\u65E5", {0, 0, 9, 9}, 0}, {L"\u672C", {10, 0, 9, 9}, 0}}, 0, 1) == L"\u65E5\u672C");
	const auto hidden = [] (const std::wstring& line) { std::vector<Word> v; int x = 0; std::wstring now; for (const wchar_t c : line + L" ") if (c == L' ') { if (!now.empty ()) { v.push_back ({now, {x, 0, (int)now.size () * 7, 12}, 0}); x += (int)now.size () * 7 + 6; } now.clear (); } else now += c; std::wstring o; for (const Box& b : privateParts (v)) for (const auto& q : v) if (q.box == b) o += q.text + L"|"; return o; };
	IS (hidden (L"write to jo.smith+x@mail.example.com today") == L"jo.smith+x@mail.example.com|"); IS (hidden (L"call +1 (555) 010-9999 now") == L"+1|(555)|010-9999|"); IS (hidden (L"card 4111 1111 1111 1111 ok") == L"4111|1111|1111|1111|"); IS (hidden (L"on 2026-12-23 at 17:42 we had 1,200 of 38 plays").empty ()); IS (hidden (L"build 51402842493").size () > 0); IS (hidden (L"ping 192.168.100.100").empty ()); IS (hidden (L"555-0199 maybe").empty ()); IS (hidden (L"(212) 555-0199") == L"(212)|555-0199|");
	IS (isLink (L"https://a.b") && isLink (L"HTTP://x") && !isLink (L"file:///c:/x") && !isLink (L"javascript:alert(1)") && !isLink (L"https://") && !isLink (L"https://a b") && !isLink (L"WIFI:S:x;;"));
	// A real QR code: "https://github.com/N0lSES/Nabbshot"
	const int n = (int)std::sqrt ((double)strlen (QR)); Image q ((n + 8) * 4 + 60, (n + 8) * 4 + 40, 0xFFFFFFFF); for (int y = 0; y < n * 4; y++) for (int x = 0; x < n * 4; x++) if (QR[(y / 4) * n + x / 4] == '1') q.at (x + 46, y + 26) = 0xFF101010; const Reading r = readPicture (q, false, true); IS (r.codes.size () == 1 && r.codes[0].text == L"https://github.com/N0lSES/Nabbshot" && std::abs (r.codes[0].box.x - 46) < 8 && r.words.empty ()); IS (readPicture (noise (300, 200), false, true).codes.empty ()); IS (readPicture (Image (), true, true).words.empty ());
	// Words, by Windows itself (where it can)
	const Image page = picture (700, 160, [] (Canvas& c) { c.fill (rect (0, 0, 700, 160), 0xFFFFFF); c.text (L"Nabbshot reads this line", rect (20, 20, 660, 40), 24, 0x101010); c.text (L"and mail me@example.com too", rect (20, 80, 660, 40), 24, 0x101010); });
	const Reading t = readPicture (page, true, false); if (!t.able) printf ("Windows can't read words here\n"); else { const auto s = textOf (t.words, 0, t.words.size ()); printf ("read: %s\n", utf8 (s).c_str ()); IS (s.find (L"reads this line") != std::wstring::npos && s.find (L"\r\n") != std::wstring::npos); if (!t.words.empty ()) IS (std::abs (t.words[0].box.x - 20) < 6 && std::abs (t.words[0].box.y + t.words[0].box.h / 2 - 40) < 10); }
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
	{ Store s (at / L"data3", at / L"shots3"); const auto a = s.add (L"App", L"", "Area", 4, 4), b = s.add (L"App", L"", "Area", 4, 4); s.learn (a.id, L"Hello W\u00D6RLD\r\nagain"); s.learn (b.id, L""); s.learn ("nobody", L"hello"); IS (s.saying (L"w\u00F6rl") == (std::vector<std::string> {a.id}) && s.saying (L"zzz").empty () && s.saying (L"").empty () && s.known (b.id) && !s.known ("nobody")); Store again (at / L"data3", at / L"shots3"); IS (again.saying (L"hello").size () == 1); again.drop (a.id); IS (again.saying (L"hello").empty ()); again.forget (); IS (!again.known (b.id)); }
	Settings z; z.fromJson (json::parse (R"({"keys":{"area":[999,1],"window":"no","screen":[65,99],"again":[-4,2]},"kind":77,"copy":"yes","folder":"..\\up","last":[1,2,"3",4],"name":5,"tool":-3,"size":99999999999})")); IS (z.toJson () == Settings ().toJson ()); z.fromJson (json::array ());
	{ // Collections, favourites and your own buttons are there next time
		std::string id; { Store s (at / L"data4", at / L"shots4"); auto e = s.add (L"App", L"", "Area", 4, 4); id = e.id; e.star = true; s.change (e); IS (s.group ("Bugs") && !s.group ("bugs") && !s.group ("  ") && s.group ("Guitar")); s.place (id, "Bugs", true); s.place (id, "Bugs", true); s.set.buttons = {{L"Post it", {'1', MOD_CONTROL}, {"window", "copy", "group:Bugs", "group:Guitar"}}}; s.set.translate = true; s.set.language = "ja"; s.set.taken = {1, 2, 3}; IS (!s.regroup ("Bugs", "guitar") && s.regroup ("Bugs", "Fixes") && s.regroup ("Guitar", "")); s.keep (); }
		Store s (at / L"data4", at / L"shots4"); const Entry* e = s.find (id); IS (e && e->star && e->groups == std::vector<std::string> {"Fixes"}); IS (s.set.groups == std::vector<std::string> {"Fixes"} && s.set.buttons.size () == 1 && s.set.buttons[0].keys == (Keys {'1', MOD_CONTROL}) && s.set.buttons[0].what == (std::vector<std::string> {"window", "copy", "group:Fixes"})); IS (s.set.translate && s.set.language == "ja" && s.set.taken.size () == 3);
		for (int k = 4; k < KEYS; k++) IS (!Settings ().keys[k].vk); Settings t; t.fromJson (json::parse (R"({"language":"xx","buttons":[{"what":["area","format c:","copy"]},5],"groups":[3,""],"taken":["a"]})")); IS (t.language == "en" && t.buttons.size () == 1 && t.buttons[0].what.size () == 2 && t.groups.empty () && t.taken.empty ()); IS (!t.translate);
	}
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
	Shot s; s.desk.image = pic; s.desk.monitors = {{{0, 0, 600, 500}, 1, true}}; s.area = {0, 0, 1000, 700}; s.id = "x"; o.setUp (s, {50, 40, 500, 350}, 1); look.tool = Tool::pix; drag (100, 90, 150, 140); draw (); IS (o.ink ().size () == 1 && std::abs (o.ink ()[0].a ().x - 100) < 1 && std::abs (o.ink ()[0].b ().y - 200) < 1); drag (585, 20, 595, 60); IS (o.area () == (Box {0, 0, 1000, 700}));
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
	// Arrows bend by their middle, and any end can be moved.
	fresh (); drag (100, 100, 700, 500); look.tool = Tool::arrow; drag (200, 200, 400, 200); o.key ('V', false, false); click (300, 200); drag (300, 200, 300, 260); IS (o.ink ()[0].bend.y > 55 && std::abs (o.ink ()[0].bend.x) < 5); drag (400, 200, 450, 300); IS (o.ink ()[0].b ().x == 450 && o.ink ()[0].b ().y == 300); draw (); o.key ('Z', true, false); o.key ('Z', true, false); IS (o.ink ()[0].bend.y == 0 && o.ink ()[0].b ().x == 400); IS (!o.ink ()[0].touches ({300, 260}, 6) && o.ink ()[0].touches ({300, 203}, 6));
	// The magnifier: either end moves on its own, and the wheel zooms.
	fresh (); drag (100, 100, 900, 600); o.key ('M', false, false); drag (200, 200, 500, 400); IS (o.ink ().size () == 1); o.key ('V', false, false); drag (500, 400, 600, 420); IS (o.ink ()[0].b ().x == 600 && o.ink ()[0].a ().x == 200); drag (200, 200, 230, 210); IS (o.ink ()[0].a ().x == 230 && o.ink ()[0].b ().x == 600); o.wheel (2); IS (o.ink ()[0].zoom == 3.f); draw ();
	// Words: heard, picked by dragging, copied.
	{
		std::wstring said, whole; bool gone = false; Overlay q (look, {{}, {}, [&] { gone = true; }, [&] (std::wstring w) { said = w; }, {}, [&] (std::wstring w) { whole = w; }, {}}); const auto pull = [&] (float a, float b, float c, float e) { q.mouse (a, b); q.press (); q.mouse (c, e); q.release (); };
		Reading r; r.words = {{L"one", {0, 0, 30, 12}, 0}, {L"two", {36, 0, 30, 12}, 0}, {L"three", {0, 20, 40, 12}, 1}, {L"me@home.org", {50, 20, 80, 12}, 1}}; r.codes = {{L"https://a.b/c", L"QR Code", {200, 100, 50, 50}}};
		q.setUp (d, {}, 1); pull (100, 100, 400, 400); q.key ('W', false, false); IS (q.wording ()); q.heard (Overlay::theWords, r); picture (1000, 700, [&] (Canvas& c) { q.drawOn (c); }); pull (145, 105, 110, 125); IS (said == L"two\r\nthree"); q.key ('A', true, false); q.key ('C', true, false); IS (said == L"one two\r\nthree me@home.org"); q.key (VK_ESCAPE, false, false); IS (!q.wording () && !gone);
		q.heard (Overlay::toHide, r); IS (q.ink ().size () == 1 && q.ink ()[0].t == Tool::pix && q.ink ()[0].a ().x < 150 && q.ink ()[0].b ().x > 230); q.key ('Z', true, false); IS (q.ink ().empty ()); q.heard (Overlay::justText, r); IS (whole == L"one two\r\nthree me@home.org");
	}
	// The backdrop is a step of its own; what comes out is the shot, set.
	fresh (); drag (100, 100, 400, 300); look.drop = {}; look.drop.fill = Backdrop::plain; look.drop.colour = 0x39A0FF; look.drop.round = 0; look.drop.shadow = 0; o.key ('G', false, false); IS (o.setting ()); draw (); const int was_ = done; o.key (VK_ESCAPE, false, false); IS (!o.setting () && done == was_ && o.area () == (Box {100, 100, 300, 200})); o.key ('G', false, false); draw (); o.key (VK_RETURN, false, false);
	IS (done == was_ + 1 && out.w > 300 && out.h > 200 && out.at (0, 0) == 0xFF39A0FF && out.at ((out.w - 300) / 2, (out.h - 200) / 2) == pic->at (100, 100) && out.at ((out.w - 300) / 2 + 299, (out.h - 200) / 2 + 199) == pic->at (399, 299));
	look.drop.always = true; fresh (); drag (100, 100, 400, 300); o.key (VK_RETURN, false, false); IS (out.at (0, 0) == 0xFF39A0FF); o.setUp (s, {50, 40, 500, 350}, 1); o.key (VK_RETURN, false, false); IS (same (out, *pic)); look.drop = {};
	// Every button does something without falling over, at every size.
	for (const float z : {1.f, 1.5f, 3.f}) for (const Box b : {Box {0, 0, 1000, 700}, Box {2, 2, 9, 9}, Box {980, 680, 20, 20}, Box {0, 0, 1000, 40}}) { Desk q = d; q.monitors = {{{0, 0, 1000, 700}, z, true}}; o.setUp (q, {}, z); drag ((float)b.x, (float)b.y, (float)b.right (), (float)b.bottom ()); draw (); for (int x = 5; x < 1000; x += 105) for (int y = 5; y < 700; y += 62) { o.mouse ((float)x, (float)y); draw (); if ((x + y) % 7 == 0) { o.press (); o.release (); } if (o.picking ()) break; } }
}
static void longer () // scrolling, and joining what goes by
{
	Image page (400, 2400, 0xFFF4F4F4); srand (4); for (int row = 0; row < 100; row++) { int x = 20; const int n = 2 + rand () % 9; for (int w = 0; w < n && x < 340; w++) { const int len = 12 + rand () % 60; for (int y = row * 24 + 6; y < row * 24 + 17; y++) for (int p = x; p < std::min (360, x + len); p++) page.at (p, y) = (p * 7 + y * 3 + row) % 5 < 2 ? 0xFF202020 : 0xFFF4F4F4; x += len + 8; } }
	for (const auto& [head, foot] : {std::pair {0, 0}, {50, 0}, {0, 40}, {50, 40}})
	{
		const int H = 500, room = H - head - foot; Joiner j; const auto view = [&, head = head, foot = foot] (int y) { Image v (400, H); for (int r = 0; r < H; r++) for (int x = 0; x < 400; x++) v.at (x, r) = r < head ? 0xFF000000u | (uint32_t)(x / 9 % 2 * 0x505050) : r >= H - foot ? 0xFF000000u | (uint32_t)(x / 5 % 3 * 0x404040) : page.at (x, y + r - head); for (int r = head; r < H - foot; r++) for (int x = 390; x < 400; x++) v.at (x, r) = r - head > y * room / 2400 && r - head < y * room / 2400 + 80 ? 0xFF808080 : 0xFFDDDDDD; return v; };
		const int start = 700; IS (j.add (view (start)) == Joiner::Got::more); IS (j.add (view (start)) == Joiner::Got::same); for (int y = start + 40; y < 2400 - room; y += 113) j.add (view (y)); j.add (view (2400 - room)); IS (j.add (view (2400 - room - 60)) == Joiner::Got::moved);
		IS (j.add (view (900)) == Joiner::Got::moved); for (int y = 800; y > 0; y -= 97) j.add (view (y)); j.add (view (0)); IS (j.add (view (30)) == Joiner::Got::moved); j.add (view (0)); // back down past where it began, and up to the top
		const Image w = j.whole (); IS (w.h == 2400 + head + foot); bool right = w.h == 2400 + head + foot; for (int y = 0; right && y < 2400; y++) for (int x = 0; x < 380; x++) right = right && w.at (x, y + head) == page.at (x, y); IS (right);
		if (foot && w.h == 2400 + head + foot) IS (w.at (6, w.h - 3) == view (0).at (6, H - 3) && (!head || w.at (12, 3) == view (0).at (12, 3)));
	}
	Joiner j; j.add (crop (page, {0, 0, 400, 300})); IS (j.add (noise (400, 300)) == Joiner::Got::lost); IS (j.height () == 300); IS (j.add (crop (page, {0, 90, 400, 300})) == Joiner::Got::more); IS (j.whole ().h == 390);
	Image s = sideBySide (noise (30, 20), noise (40, 50)); IS (s.w == 86 && s.h == 50); s = sideBySide (noise (300, 20), noise (200, 50)); IS (s.w == 300 && s.h == 86);
}
static void nabbit ()
{
	for (const wchar_t* t : {L"C:\\Program Files\\a b\\x.webp", L"C:\\end\\", L"it's \"quoted\"", L"a\\\"b", L"", L"--nabbit-friend=send", L"\u00E9 \u65E5.mp4"}) { const auto v = arguments (L"x.exe " + quoted (t) + L" " + quoted (L"last")); IS (v.size () == 3 && v[1] == t && v[2] == L"last"); }
	IS (arguments (L"  ").empty ()); Nabbit n; IS (!n && !n.does ("friend") && !n.ask (L"--x", L"C:\\nothing")); n.launch = {L"C:\\not there\\Nabbit.exe"}; IS (!n.ask (L"--x", L"C:\\nothing")); n = Nabbit::find (); IS (!n || fs::exists (n.launch[0])); IS (goodStep ("friend") && goodStep ("nabbit"));
}
static void languages ()
{
	const auto is = [] (const wchar_t* t, const char* l) { const auto r = languageOf (t); if (r != l) printf ("  %s, not %s\n", r.c_str (), l); return r == l; };
	IS (is (L"The settings are on this page and you can change them", "en")); IS (is (L"La configuraci\u00F3n est\u00E1 en la p\u00E1gina de los ajustes", "es")); IS (is (L"Les r\u00E9glages sont dans une autre page pour vous", "fr")); IS (is (L"Die Einstellungen sind auf der Seite und nicht hier", "de")); IS (is (L"\u8A2D\u5B9A\u3092\u958B\u304F", "ja")); IS (is (L"\u8BBE\u7F6E\u9875\u9762", "zh-CN")); IS (is (L"\uC124\uC815", "ko")); IS (is (L"\u041D\u0430\u0441\u0442\u0440\u043E\u0439\u043A\u0438", "ru")); IS (is (L"\u041D\u0430\u043B\u0430\u0448\u0442\u0443\u0432\u0430\u043D\u043D\u044F \u0456", "uk")); IS (languageOf (L"12 34").empty ());
	std::wstring p; IS (answerIn (R"({"responseData":{"translatedText":"Don&#39;t &amp; do","match":1},"responseStatus":200})", p) == L"Don't & do" && p.empty ()); IS (answerIn (R"({"responseData":{"translatedText":"x"},"responseStatus":"200"})", p) == L"x"); IS (answerIn (R"({"responseData":{"translatedText":"MYMEMORY WARNING: YOU USED ALL AVAILABLE FREE TRANSLATIONS FOR TODAY"},"responseStatus":200})", p).empty () && !p.empty ()); p.clear (); IS (answerIn (R"({"responseData":{"translatedText":"'XX' IS AN INVALID TARGET LANGUAGE"},"responseStatus":"403"})", p).empty () && !p.empty ()); p.clear (); IS (answerIn ("<html>", p).empty () && !p.empty ());
	IS (escaped ("a b&c=\xC3\xA9") == "a%20b%26c%3D%C3%A9");
	const auto measure = [] (const std::wstring& t) { return (float)t.size (); }; IS (wrapped (L"one two three four", 9, measure) == L"one two\nthree\nfour"); IS (wrapped (L"extraordinary", 4, measure) == L"extraordinary"); IS (wrapped (L"\u8BBE\u7F6E\u9875\u9762", 2, measure) == L"\u8BBE\u7F6E\n\u9875\u9762");
	std::vector<Word> w; const auto row = [&] (const wchar_t* t, int x, int y, int line) { std::wstring one; for (const wchar_t c : std::wstring (t) + L" ") if (c == L' ') { const int n = (int)one.size () * 8; w.push_back ({one, {x, y, n, 14}, line}); x += n + 6; one.clear (); } else one += c; };
	row (L"This sentence runs on over", 10, 10, 0); row (L"two rows of it.", 10, 30, 1); row (L"Save", 10, 90, 2); row (L"Open", 10, 110, 3); row (L"Far away", 400, 10, 4); const auto b = blocksOf (w, 0, w.size () - 1); IS (b.size () == 4 && b[0].text == L"This sentence runs on over two rows of it." && b[0].lines == 2 && b[0].box.bottom () == 44 && b[1].text == L"Save" && b[2].text == L"Open" && b[3].text == L"Far away");
	IS (colourText (0xFF2A1F, 0) == L"#FF2A1F" && colourText (0xFF2A1F, 1) == L"rgb(255, 42, 31)" && colourText (0xFF0000, 2) == L"hsl(0, 100%, 50%)" && colourText (0x808080, 2) == L"hsl(0, 0%, 50%)" && colourText (0x3FD07A, 2) == L"hsl(144, 61%, 53%)" && colourText (0xFFFFFF, 2) == L"hsl(0, 0%, 100%)");
}
static void choosing () // what else an area can be chosen for
{
	const auto pic = std::make_shared<const Image> (noise (1000, 700)); Desk d; d.image = pic; d.monitors = {{{0, 0, 1000, 700}, 1, true}}; Look look; Shot got; std::wstring said, colour_; int closed = 0;
	Overlay::Out x; x.copyText = [&] (std::wstring t) { said = t; }; x.colour = [&] (std::wstring t) { colour_ = t; }; x.part = [&] (Shot s) { got = std::move (s); closed++; }; Overlay o (look, x); const auto draw = [&] { picture (1000, 700, [&] (Canvas& c) { o.drawOn (c); }); }; const auto drag = [&] (float a, float b, float c, float e) { o.mouse (a, b); o.press (); o.mouse ((a + c) / 2, (b + e) / 2); o.mouse (c, e); o.release (); };
	for (const For f : {For::scroll, For::part}) { got = {}; o.setUp (d, {}, 1); o.want (f); draw (); drag (100, 100, 400, 300); IS (got.area == Box ({100, 100, 300, 200}) && got.desk.image == pic); got = {}; o.setUp (d, {}, 1); o.want (f); o.mouse (500, 400); o.press (); o.release (); IS (got.area.w == 1000 && got.kind == L"Screen"); }
	IS (closed == 4); o.setUp (d, {}, 1); o.want (For::colour); draw (); o.mouse (333, 222); o.press (); o.release (); const uint32_t c = pic->at (333, 222) & 0xFFFFFF; IS (look.taken.size () == 1 && look.taken[0] == c && said == hexOf (c) && colour_ == said); look.format = 1; draw (); o.mouse (20, 222); o.key (VK_RETURN, false, false); IS (look.taken.size () == 2 && said.rfind (L"rgb(", 0) == 0);
	for (int i = 0; i < 20; i++) { o.mouse ((float)(40 + i * 3), 300); o.key ('C', false, false); } IS (look.taken.size () == 12); draw (); o.setUp (d, {}, 1); o.want (For::shot); drag (100, 100, 400, 300); IS (o.area ().w == 300);
	// Translating: off until it's on, and what comes back goes over the words
	Image paper (600, 300, 0xFF203040); for (int y = 40; y < 54; y++) for (int q = 50; q < 250; q++) if ((q + y) % 3) paper.at (q, y) = 0xFFF0F0F0; for (int y = 0; y < 300; y++) paper.at (300, y) = 0xFFFFFFFF; Desk e; e.image = std::make_shared<const Image> (paper); e.monitors = {{{0, 0, 600, 300}, 1, true}}; look.language.clear (); o.setUp (e, {}, 1); drag (10, 10, 580, 280); Reading r; r.words = {{L"Hola", {40, 30, 90, 14}, 0}, {L"mundo", {140, 30, 100, 14}, 0}};
	o.key ('W', false, false); o.heard (Overlay::theWords, r); const auto press = [&] { picture (600, 300, [&] (Canvas& c2) { o.drawOn (c2); }); }; press (); IS (o.wording ()); look.language = "en"; o.translate (); IS (o.wording ()); o.translated ({L"Hello world"}, {}); IS (!o.wording () && o.ink ().size () == 1 && o.ink ()[0].t == Tool::said && o.ink ()[0].text == L"Hello world" && o.ink ()[0].n == 0x203040 && o.ink ()[0].c == 0xF0F0F0); press ();
	Hidden h (e.image, 1); const Image z = finished (*e.image, o.area (), o.ink (), h); int left_ = 0; for (int q = 200; q < 240; q++) left_ += z.at (q, 36) != 0xFF203040; IS (left_ == 0); o.key ('Z', true, false); IS (o.ink ().empty ());
	o.key ('W', false, false); o.heard (Overlay::theWords, r); o.translate (); o.translated ({L"This is very much longer than what was there before, and has to go somewhere"}, {}); IS (o.ink ().size () == 1 && o.ink ()[0].zoom < 14 && o.ink ()[0].text.find (L'\n') != std::wstring::npos && o.ink ()[0].b ().x > 255 && o.ink ()[0].b ().x < 300); o.key ('W', false, false); o.heard (Overlay::theWords, r); o.translate (); o.translated ({L""}, L"No answer"); IS (o.wording () && o.ink ().size () == 1);
}
static void clips ()
{
	{ const Image i = noise (64, 48); std::vector<uint8_t> v; toNv12 (i.px.data (), 64, 64, 48, v); IS (v.size () == 64 * 48 * 3 / 2); bool near_ = true; for (const uint32_t c : {0xFFFF2A1Fu, 0xFF000000u, 0xFFFFFFFFu, 0xFF39A0FFu, 0xFF3FD07Au, 0xFF808080u}) { const Image f (16, 8, c); toNv12 (f.px.data (), 16, 16, 8, v); const Image b = fromNv12 (v.data (), v.data () + 128, 16, 16, 8); for (int k = 0; k < 24; k += 8) near_ = near_ && std::abs ((int)((b.at (5, 5) >> k) & 255) - (int)((c >> k) & 255)) <= 4; } IS (near_); }
	const auto dir = fs::temp_directory_path () / L"NabbshotTests" / L"clips"; std::error_code no; fs::remove_all (dir, no); fs::create_directories (dir, no);
	const auto scene = [] (int k) { Image i (640, 360, 0xFF203040); const int x = k * 8 % 560; for (int y = 100; y < 180; y++) for (int q = x; q < x + 80; q++) i.at (q, y) = k < 60 ? 0xFFFF2A1F : 0xFF3FD07A; for (int y = 300; y < 320; y++) for (int q = 20; q < 200; q++) i.at (q, y) = (q / 3 + y / 2) % 2 ? 0xFFFFFFFF : 0xFF000000; return i; };
	{ std::vector<Image> like {scene (0), scene (70)}; Gif g (640, 360, like); for (int k = 0; k < 30; k++) g.add (scene (k < 20 ? k * 4 : 76), 10); const auto d = g.done (); writeFile (dir / L"a.gif", d); IS (d.size () > 2000 && d.size () < 200000); const Image f = decode (d); IS (f.w == 640 && f.h == 360 && f.at (40, 140) == 0xFFFF2A1F && f.at (300, 10) == 0xFF203040); }
	{ Wave w; IS (w.open (dir / L"pc.wav")); std::vector<int16_t> t (96000 * 2); for (size_t i = 0; i < 96000; i++) t[i * 2] = t[i * 2 + 1] = (int16_t)(9000 * std::sin ((double)i * 0.05)); w.add (t.data (), 96000); w.close (); IS (soundOf (dir / L"pc.wav") == t); for (auto& x : t) x = 3000; IS (w.open (dir / L"mic.wav")); w.add (t.data (), 48000); }
	{ const Plan a = planFor ({1920, 1080, 60, 1, 60}, 60, 10, 1, 2e7), b = planFor ({1920, 1080, 60, 1, 5}, 5, 0, 1, 2e7), c = planFor ({1920, 1080, 60, 1, 600}, 600, 10, 1, 2e7); IS (a.w < 1920 && a.w >= 640 && a.w % 2 == 0 && a.fps == 30 && a.bitrate * 60.0 / 8 < 1e7); IS (b.w == 1920 && b.fps == 60 && b.bitrate >= 2e7); IS (c.h >= 300 && c.fps == 15); }
	auto f = newFilm (dir / L"a.mp4", 640, 360, 30, 4000000, 0); if (!f) { printf ("Windows can't make videos here\n"); return; }
	std::vector<uint8_t> v; const auto t0 = GetTickCount64 (); for (int k = 0; k < 90; k++) { const Image i = scene (k); toNv12 (i.px.data (), 640, 640, 360, v); IS (addFrame (*f, v, k * 10000000LL / 30, 10000000 / 30)); } IS (finish (*f)); const auto size = [&] (const wchar_t* n) { const auto s = fs::file_size (dir / n, no); return no ? 0LL : (long long)s; };
	const auto c = clipInfo (dir / L"a.mp4"); printf ("video: %d x %d, %d a second, %.2f s, %lld bytes, %llu ms\n", c.w, c.h, c.fps, c.length, size (L"a.mp4"), (unsigned long long)(GetTickCount64 () - t0)); IS (c.w == 640 && c.h == 360 && c.fps == 30 && std::abs (c.length - 3) < 0.1 && c.sounds == 0);
	const auto like = [] (uint32_t a, uint32_t b) { return std::abs ((int)((a >> 16) & 255) - (int)((b >> 16) & 255)) + std::abs ((int)((a >> 8) & 255) - (int)((b >> 8) & 255)) + std::abs ((int)(a & 255) - (int)(b & 255)) < 40; };
	Image i = frameAt (dir / L"a.mp4", 1.0); IS (i.w == 640 && i.h == 360 && like (i.at (280, 140), 0xFFFF2A1F) && like (i.at (400, 50), 0xFF203040)); i = frameAt (dir / L"a.mp4", 2.5); IS (i && like (i.at (75 * 8 % 560 + 40, 140), 0xFF3FD07A));
	std::atomic<float> part {0}; std::atomic<bool> stop {false}; const auto go = [&] (const wchar_t* to, auto&& with) { Make m; m.from = dir / L"a.mp4"; m.to = dir / to; with (m); std::wstring p; const auto t = GetTickCount64 (); const bool ok = make (m, part, stop, p); const auto q = clipInfo (m.to); printf ("%ls: %s, %d x %d, %d a second, %.2f s, %d sounds, %lld bytes, %llu ms %ls\n", to, ok ? "made" : "not made", q.w, q.h, q.fps, q.length, q.sounds, size (to), (unsigned long long)(GetTickCount64 () - t), p.c_str ()); return ok ? q : ClipInfo {}; };
	auto r = go (L"whole.mp4", [&] (Make& m) { m.pc = dir / L"pc.wav"; m.mic = dir / L"mic.wav"; }); IS (r.sounds == 1 && std::abs (r.length - 3) < 0.15 && part == 1); { const auto s = soundOf (dir / L"whole.mp4"); int64_t early = 0, late = 0; for (size_t k = 48000; k < 72000 && k < s.size () / 2; k++) early += s[k * 2]; for (size_t k = 24000; k < 44000 && k < s.size () / 2; k++) late += s[k * 2]; printf ("  sound: %zu, mic there %lld, then %lld\n", s.size () / 2, (long long)(late / 20000), (long long)(early / 24000)); IS (s.size () / 2 > 130000 && late / 20000 > 2000 && std::abs (early / 24000) < 900); }
	r = go (L"apart.mp4", [&] (Make& m) { m.pc = dir / L"pc.wav"; m.mic = dir / L"mic.wav"; m.apart = true; }); IS (r.sounds == 2);
	r = go (L"cut.mp4", [&] (Make& m) { m.pc = dir / L"pc.wav"; m.a = 1.5; m.b = 2.5; }); IS (std::abs (r.length - 1) < 0.12); i = frameAt (dir / L"cut.mp4", 0.05); IS (i && like (i.at (46 * 8 % 560 + 40, 140), 0xFFFF2A1F)); i = frameAt (dir / L"cut.mp4", 0.8); IS (i && like (i.at (69 * 8 % 560 + 40, 140), 0xFF3FD07A));
	r = go (L"small.mp4", [&] (Make& m) { m.pc = dir / L"pc.wav"; m.most = 0.1; }); IS (r && size (L"small.mp4") <= 100000);
	r = go (L"set.mp4", [&] (Make& m) { m.set = true; m.drop.fill = Backdrop::plain; m.drop.colour = 0x39A0FF; }); i = frameAt (dir / L"set.mp4", 1); IS (r.w > 640 && r.sounds == 0 && i && like (i.at (2, 2), 0xFF39A0FF) && like (i.at (r.w / 2 - 320 + 280, r.h / 2 - 180 + 140), 0xFFFF2A1F));
	r = go (L"b.gif", [&] (Make& m) { m.gif = true; m.b = 1.5; m.most = 0.05; }); const Image g = decode (readFile (dir / L"b.gif")); IS (g.w >= 120 && size (L"b.gif") <= 50000); go (L"again.mp4", [&] (Make& m) { m.from = dir / L"whole.mp4"; m.a = 0.5; }); IS (clipInfo (dir / L"again.mp4").sounds == 1);
	stop = true; IS (!go (L"never.mp4", [&] (Make& m) { m.a = 1; }) && !size (L"never.mp4"));
}
static void recording ()
{
	const auto held = [] (std::initializer_list<int> v) { return [v = std::vector<int> (v)] (int k) { return std::find (v.begin (), v.end (), k) != v.end (); }; };
	IS (keysDown (held ({VK_CONTROL, 'K'}), 'K') == L"Ctrl + K" && keysDown (held ({VK_CONTROL, VK_SHIFT, 'S'}), 'S') == L"Ctrl + Shift + S" && keysDown (held ({VK_F5}), VK_F5) == L"F5" && keysDown (held ({VK_LWIN, 'D'}), 'D') == L"Win + D");
	IS (keysDown (held ({'K'}), 'K').empty () && keysDown (held ({VK_SHIFT, 'K'}), 'K').empty () && keysDown (held ({VK_CONTROL}), VK_CONTROL).empty () && keysDown (held ({VK_CONTROL, VK_MENU, VK_RMENU, 'Q'}), 'Q').empty () && keysDown (held ({VK_RETURN}), VK_RETURN).empty ()); // never what's typed
	{ Zooming z; double t = 0; const auto go = [&] (double to, double x, double y) { bool m = false; for (; t < to; t += 0.0167) m = z.step (t, 0.0167, x, y, 1000, 600); return m; }; IS (!go (0.5, 100, 100) && z.z == 1); z.click (t, 900, 550); go (1.8, 900, 550); IS (z.z > 1.98 && z.x > 700 && z.x <= 750 && z.y <= 450); go (6, 900, 550); IS (z.z == 1 && std::abs (z.x - 500) < 1); }
	IS (Recorder::fitting ({-20, 10, 333, 201}, {0, 0, 1920, 1080}) == Box ({0, 10, 312, 200})); IS (Recorder::fitting ({1900, 1070, 5, 5}, {0, 0, 1920, 1080}) == Box ({1760, 960, 160, 120}));
	const auto dir = fs::temp_directory_path () / L"NabbshotTests" / L"rec"; std::error_code no; fs::remove_all (dir, no);
	const HWND h = CreateWindowExW (WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP | WS_VISIBLE, 100, 100, 320, 200, nullptr, nullptr, nullptr, nullptr); const auto colour = [&] (COLORREF c) { HDC d = GetDC (h); RECT r {0, 0, 320, 200}; const HBRUSH b = CreateSolidBrush (c); FillRect (d, &r, b); DeleteObject (b); ReleaseDC (h, d); GdiFlush (); }; const auto wait = [&] (int ms, COLORREF c) { const auto e = GetTickCount64 () + (ULONGLONG)ms; while (GetTickCount64 () < e) { MSG m; while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW (&m); colour (c); Sleep (15); } };
	SetCursorPos (400, 280); wait (300, RGB (255, 42, 31)); Recording set; set.mic = true; set.fps = 30; Recorder r ({100, 100, 320, 200}, set, dir); const auto t0 = GetTickCount64 (); while (!r.seconds () && !r.over () && GetTickCount64 () < t0 + 5000) wait (10, RGB (255, 42, 31)); wait (1000, RGB (255, 42, 31)); r.pause (true); const double at = r.seconds (); wait (600, RGB (255, 255, 0)); IS (r.seconds () == at); r.pause (false); wait (1000, RGB (57, 160, 255)); const Taken k = r.stop ();
	DestroyWindow (h); printf ("recorded: %d x %d, %.2f s, sound %d, mic %d, %ls\n", k.w, k.h, k.length, !k.pc.empty (), !k.mic.empty (), k.problem.c_str ()); if (!k) return;
	const auto c = clipInfo (k.video); IS (k.w == 320 && k.h == 200 && c.w == 320 && c.h == 200 && k.length > 1.7 && k.length < 2.5 && std::abs (c.length - k.length) < 0.15); const auto like = [] (uint32_t a, uint32_t b) { int d = 0; for (int i = 0; i < 24; i += 8) d += std::abs ((int)((a >> i) & 255) - (int)((b >> i) & 255)); return d < 45; };
	const Image a = frameAt (k.video, 0.6), b = frameAt (k.video, k.length - 0.2); printf ("  %06X then %06X\n", a ? a.at (150, 100) & 0xFFFFFF : 0, b ? b.at (150, 100) & 0xFFFFFF : 0); IS (a && like (a.at (150, 100), 0xFF2A1F) && b && like (b.at (150, 100), 0x39A0FF)); IS (k.look && like (k.look.at (20, 20), 0xFF2A1F)); if (!k.pc.empty ()) IS (std::abs ((double)soundOf (k.pc).size () / 96000 - k.length) < 0.35);
}
static void bars () // the whole way, with real windows: count down, record, draw, stop
{
	const auto dir = fs::temp_directory_path () / L"NabbshotTests" / L"bar"; std::error_code no; fs::remove_all (dir, no); Taken got; std::wstring sorry; bool shut = false; Recording set; set.mic = true; Bar::Out o; o.done = [&] (Taken t) { got = std::move (t); }; o.sorry = [&] (std::wstring t) { sorry = t; }; o.closed = [&] { shut = true; };
	Bar b ({200, 150, 400, 300}, nullptr, set, 0x3FD07A, L"", dir, o); if (!b.show ()) return; const auto pump = [&] (int ms, const std::function<bool ()>& until = {}) { const auto e = GetTickCount64 () + (ULONGLONG)ms; while (GetTickCount64 () < e && !(until && until ())) { MSG m; for (int q = 0; q < 20 && PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE); q++) { TranslateMessage (&m); DispatchMessageW (&m); } Sleep (5); } };
	pump (200); b.press (); pump (6000, [&] { return b.rolling (); }); IS (b.rolling () || !sorry.empty ()); pump (1500); Pen p; if (p.show ({200, 150, 400, 300}, 0x3FD07A, 12)) { SendMessageW (p.hwnd, WM_LBUTTONDOWN, 0, MAKELPARAM (50, 100)); SendMessageW (p.hwnd, WM_MOUSEMOVE, 0, MAKELPARAM (350, 100)); SendMessageW (p.hwnd, WM_LBUTTONUP, 0, MAKELPARAM (350, 100)); IS (p.any); } pump (1000); b.press (); pump (1000, [&] { return shut; }); IS (shut && !b.rolling ()); p.gone ();
	printf ("the bar: %d x %d, %.2f s, %ls\n", got.w, got.h, got.length, sorry.c_str ()); if (!got) { IS (!sorry.empty ()); return; } const Image i = frameAt (got.video, got.length - 0.3); const uint32_t c = i ? i.at (200, 100) & 0xFFFFFF : 0; printf ("  drawn: %06X\n", c); IS (std::abs ((int)((c >> 8) & 255) - 0xD0) < 30 && std::abs ((int)(c >> 16) - 0x3F) < 40);
	const Image e = frameAt (got.video, 0.5); { int d = 0; for (int k = 0; k < 24; k += 8) d += i && e ? std::abs ((int)((i.at (200, 250) >> k) & 255) - (int)((e.at (200, 250) >> k) & 255)) : 999; IS (d < 24); } bool red = false; for (int x = 0; e && x < e.w; x++) red = red || (e.at (x, 0) & 0xFFFFFF) == 0xFF2A1F; IS (!red);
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
	setvbuf (stdout, nullptr, _IONBF, 0); OleInitialize (nullptr); IS (Ui::get ().fonts); const std::pair<const char*, void (*) ()> all[] = {{"files", files}, {"hiding", hiding}, {"changing", changing}, {"setting", setting}, {"reading", reading}, {"colours", colours}, {"names", names}, {"keeping", keeping}, {"using", using_}, {"longer", longer}, {"nabbit", nabbit}, {"languages", languages}, {"choosing", choosing}, {"clips", clips}, {"recording", recording}, {"bars", bars}, {"desk", desk}};
	for (const auto& [n, f] : all) { printf ("%s\n", n); f (); }
	printf ("%d checks, %d wrong\n", count, bad); return bad != 0;
}

// What the QR code in the tests looks like, row by row
extern const char* const QR;
const char* const QR = "1111111000101100100000111111110000010111100111001001000001101110100001011010000010111011011101000100111011000101110110111010100110100011001011101100000100011010001110010000011111111010101010101010111111100000000010001101111000000000101010100001101110000000100101111010100110011011000100100111011010110111001110111010111001111001010000111101001100100001001100110000011111100101110011001000101001001111001001011111101010001001000010110110011100110011110111011100101000000111000100111001101101011001001010010101010000110011011011001010000100110001011001101001101111110010101111111010101000110001000111011111100000000000010000100110110001011111111110010110100011101011011100000100101011001101000110111011101010101010010011111000110111010001011101100100110111101110101100101011110001110011000001000011000010111001001011111110101010001101110110011";
