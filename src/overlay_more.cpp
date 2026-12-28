// The capture screen's other two steps: picking words out of the picture, and setting the shot on a backdrop.
#include "overlay.h"
#include "net.h"
#include <commdlg.h>
#include <cwctype>

namespace nabbshot
{
// ---------- Words and codes ----------
void Overlay::ask (int why)
{
	if (!hwnd || sel.w < 4 || sel.h < 4) return; // (tests answer for it: heard)
	const int mine = ++serial; if (why != codesOnly && why != toMark) waiting = true;
	Reader::get ().ask ({shot.desk.image, sel, why != codesOnly, why != toHide, [h = hwnd, mine, why] (Reading r) { auto* p = new std::pair<int, Reading> (why, std::move (r)); if (!PostMessageW (h, WM_APP + 20, (WPARAM)mine, (LPARAM)p)) delete p; }}); redraw ();
}
void Overlay::setWords (bool on)
{
	if (on == words) return;
	words = on; got = {}; wordA = wordB = -1; waiting = false; endTyping (); pop = Pop::none; typingSize = false; if (mixing) mix (false); picked = -1; if (on) ask (theWords); redraw ();
}
void Overlay::heard (int why, Reading r)
{
	waiting = false; for (auto& w : r.words) { w.box.x += sel.x; w.box.y += sel.y; } for (auto& w : r.codes) { w.box.x += sel.x; w.box.y += sel.y; }
	if (why != toHide) { codes = r.codes; code = 0; }
	const wchar_t* const unable = L"Windows can't read words yet: add a language with text recognition in its settings";
	if (why == toMark) { marks = std::move (r.words); redraw (); return; } // (when it can't read any, the highlighter draws as it always did)
	if (why == theWords && words) { if (!r.able) say (unable); else if (r.words.empty ()) say (r.codes.empty () ? L"No words found here" : L"No words here, only a code"); got = std::move (r); }
	else if (why == justText)
	{
		std::wstring t = textOf (r.words, 0, r.words.size ()); if (t.empty ()) for (const auto& q : r.codes) t += (t.empty () ? L"" : L"\r\n") + q.text;
		if (t.empty ()) { say (r.able ? L"No words found here. Try another box" : unable); again (); return; }
		if (out.copyText) out.copyText (t);
		const auto tell = out.words; close (); if (tell) tell (t);
	}
	else if (why == toHide)
	{
		if (!r.able) { say (unable); return; }
		const std::vector<Box> parts = hiding (r.words);
		if (parts.empty ()) { say (L"Nothing private found. Have a look yourself, too"); return; }
		remember (); for (const Box& b : parts) { Shape n; n.t = Tool::pix; n.k = s / std::min (k, 1.f); const float g = 3 * n.k; n.pts = {{(float)b.x - g, (float)b.y - g}, {(float)b.right () + g, (float)b.bottom () + g}}; list.push_back (n); }
		say ((parts.size () == 1 ? std::wstring (L"1 thing hidden") : std::to_wstring (parts.size ()) + L" things hidden") + L". Check that nothing was missed");
	}
	redraw ();
}
int Overlay::wordAt (Pt p) const // the nearest one on the nearest row
{
	int best = -1; float least = 1e9f; for (size_t i = 0; i < got.words.size (); i++) { const Box& b = got.words[i].box; const float dx = std::max ({(float)b.x - p.x, p.x - (float)b.right (), 0.f}), dy = std::max ({(float)b.y - p.y, p.y - (float)b.bottom (), 0.f}), d = dx + dy * 6; if (d < least) { least = d; best = (int)i; } }
	return best;
}
void Overlay::copyWords ()
{
	if (got.words.empty ()) return;
	const size_t a = wordA < 0 ? 0 : (size_t)std::min (wordA, wordB), b = wordA < 0 ? got.words.size () - 1 : (size_t)std::max (wordA, wordB); std::wstring t = textOf (got.words, a, b, oneLine); if (out.copyText) out.copyText (t);
	for (auto& c : t) if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';
	if (t.size () > 48) { t.resize (47); t += L'\u2026'; } say (L"Copied: " + t);
}
void Overlay::translate () // what's chosen, or all of it
{
	if (look.language.empty ()) { say (L"It's off: turn on translating in Settings. Only the words would go online"); return; }
	if (got.words.empty () || waiting) return;
	const size_t a = wordA < 0 ? 0 : (size_t)std::min (wordA, wordB), b = wordA < 0 ? got.words.size () - 1 : (size_t)std::max (wordA, wordB); blocks = blocksOf (got.words, a, b);
	size_t n = 0; std::vector<std::wstring> t; for (const auto& x : blocks) { t.push_back (x.text); n += x.text.size (); }
	if (n > 3000) { say (L"That's a lot at once: drag over a part of it"); return; }
	const int mine = ++serial; waiting = true; redraw ();
	if (hwnd) nabbshot::translate (std::move (t), look.language, [h = hwnd, mine] (std::vector<std::wstring> r, std::wstring problem) { auto* p = new std::pair<std::vector<std::wstring>, std::wstring> (std::move (r), std::move (problem)); if (!PostMessageW (h, WM_APP + 21, (WPARAM)mine, (LPARAM)p)) delete p; });
}
void Overlay::translated (std::vector<std::wstring> t, std::wstring problem)
{
	waiting = false; const Image& i = *shot.desk.image; bool any = false; const Canvas ruler (nullptr);
	for (size_t n = 0; n < t.size () && n < blocks.size (); n++)
	{
		if (t[n].empty () || t[n] == blocks[n].text) continue;
		const Box in = blocks[n].box, box = Box {in.x - 2, in.y - 2, in.w + 4, in.h + 4}.cut ({0, 0, i.w, i.h}); if (box.w < 4 || box.h < 4) continue;
		const auto apart = [] (uint32_t a, uint32_t b) { return std::abs ((int)((a >> 16) & 255) - (int)((b >> 16) & 255)) + std::abs ((int)((a >> 8) & 255) - (int)((b >> 8) & 255)) + std::abs ((int)(a & 255) - (int)(b & 255)); };
		std::vector<uint32_t> edge; for (int x = box.x; x < box.right (); x++) { edge.push_back (i.at (x, box.y)); edge.push_back (i.at (x, box.bottom () - 1)); } for (int y = box.y; y < box.bottom (); y++) { edge.push_back (i.at (box.x, y)); edge.push_back (i.at (box.right () - 1, y)); }
		std::nth_element (edge.begin (), edge.begin () + (ptrdiff_t)edge.size () / 2, edge.end ()); const uint32_t back_ = edge[edge.size () / 2] & 0xFFFFFF; // what's behind the words, and the colour furthest from it: theirs
		uint32_t front = back_; int most = -1; for (int y = in.y; y < in.bottom (); y++) for (int x = in.x; x < in.right (); x++) if (x >= 0 && y >= 0 && x < i.w && y < i.h) if (const int d = apart (i.at (x, y), back_); d > most) { most = d; front = i.at (x, y) & 0xFFFFFF; }
		if (!any) remember (); any = true;
		Shape w; w.t = Tool::said; w.k = s / std::min (k, 1.f); w.c = front; w.n = (int)back_; const float one = (float)in.h / (float)std::max (1, blocks[n].lines), least = std::min (one, 8 * w.k); float size = blocks[n].lines > 1 ? one * 0.72f : one * 0.95f; Box o = box;
		const auto empty = [&] (int x) { for (int y = box.y; y < box.bottom (); y++) if (apart (i.at (x, y), back_) > 24) return false; return true; }; const int most_ = std::min (sel.right (), box.right () + std::max (box.w, box.h * 4)); int right = box.right (); while (right < most_ && empty (right)) right++; // longer words can go on into empty space
		if (right < most_) right -= (int)(one / 2); o.w = std::max (box.w, right - box.x);
		for (;; size *= 0.94f)
		{
			w.text = wrapped (t[n], (float)o.w - 2, [&] (const std::wstring& x) { return ruler.width (x, size); }); const auto rows = 1 + std::count (w.text.begin (), w.text.end (), L'\n'); const float high = (float)rows * size * 1.25f;
			if (high <= std::max ((float)o.h, size * 1.25f) + 1 || size <= least) { o.h = std::max (o.h, (int)std::ceil (high)); break; }
		}
		{ float need = 0; for (size_t a = 0; a <= w.text.size ();) { const size_t e = std::min (w.text.find (L'\n', a), w.text.size ()); need = std::max (need, ruler.width (w.text.substr (a, e - a), size)); a = e + 1; } o.w = std::max (box.w, std::min (o.w, (int)std::ceil (need) + 4)); }
		w.zoom = size; w.pts = {{(float)o.x, (float)o.y}, {(float)o.right (), (float)o.bottom ()}}; list.push_back (std::move (w));
	}
	if (any) { words = false; wordA = wordB = -1; } say (!problem.empty () ? problem : any ? L"Translated. Ctrl+Z brings back what it said" : L"There's nothing here to translate"); redraw ();
}
void Overlay::paintWords (Canvas& c)
{
	const auto r = onScreen (sel); c.fill (r, 0x060809, 0.25f); const int a = std::min (wordA, wordB), b = std::max (wordA, wordB);
	for (size_t i = 0; i < got.words.size (); i++)
	{
		const Word& w = got.words[i]; const bool on = wordA >= 0 && (int)i >= a && (int)i <= b; auto q = onScreen (w.box); q.left -= 2 * s; q.right += 2 * s; q.top -= s; q.bottom += s;
		if (on && (int)i < b && got.words[i + 1].line == w.line && got.words[i + 1].box.x - w.box.right () < std::max (8, w.box.h) * 2) q.right = onScreen (got.words[i + 1].box).left - 2 * s; // (no gaps inside what's chosen)
		c.fill (q, on ? 0x39A0FF : 0xFFFFFF, on ? 0.45f : 0.16f);
	}
}
void Overlay::wordBar (Canvas& c)
{
	const Box m = screenBox (); const std::wstring hint = waiting ? got.words.empty () ? L"Reading\u2026" : L"Translating\u2026" : got.words.empty () ? L"No words here" : L"Drag over the words you want"; const float h = std::round (46 * s), hw = std::round (c.width (hint, 12 * s) + 32 * s), b = std::round (104 * s); const auto all = barPlace (m, onScreen (sel), hw + b * 4, h, s);
	c.fill (all, colour::bg); hit (all, nullptr); c.text (hint, rect (all.left, all.top, hw, h), 12 * s, colour::muted, false, Side::middle);
	struct Do { const wchar_t *name, *tip; bool on, red; std::function<void ()> go; }; const Do acts[] = {{L"One line", L"Without line breaks", oneLine, false, [this] { oneLine = !oneLine; redraw (); }}, {L"Translate", look.language.empty () ? L"Turn it on in Settings: the words go online for this one" : L"Puts the words in your language on the shot", false, false, [this] { translate (); }}, {L"Done", L"Back to drawing (Esc)", false, false, [this] { setWords (false); }}, {wordA < 0 ? L"Copy all" : L"Copy", L"Copy (Enter)", false, true, [this] { copyWords (); }}};
	float x = all.left + hw; for (const auto& a : acts) { const auto q = rect (x, all.top, b, h); if (a.red) c.block (q, s, over (q)); else if (a.on) c.picked (q, s); else if (over (q)) c.fill (q, colour::hover); c.text (a.name, a.red ? solid (q, s) : q, 12 * s, a.red ? colour::ink : a.on ? colour::text : colour::muted, true, Side::middle); c.fill (rect (x, all.top, 1, h), colour::line); hit (q, a.go); if (over (q)) { tip = a.tip; tipAt = q; } x += b; }
	c.frame (all, colour::strong);
}
void Overlay::codeTag (Canvas& c, float x, float y) // what a QR code on the shot says, before anything is opened
{
	std::vector<const Code*> here; for (const auto& q : codes) if (q.box.cut (sel).w * 2 > q.box.w) here.push_back (&q);
	if (here.empty ()) return;
	const Code& q = *here[code % here.size ()]; const bool link = isLink (q.text); const float h = 26 * s, b = std::round (58 * s), n = here.size () > 1 ? std::round (44 * s) : 0, more = b + (link ? b : 0) + n; const Box m = screenBox (); std::wstring t = q.text; for (auto& w : t) if (w < 32) w = L' ';
	const float room = std::max (160 * s, (float)m.right () - x - more - 12 * s); std::wstring shown_ = t; while (shown_.size () > 8 && c.width (shown_, 12 * s) + 20 * s > room) { shown_.resize (shown_.size () * 9 / 10); if (c.width (shown_ + L"\u2026", 12 * s) + 20 * s <= room) { shown_ += L'\u2026'; break; } }
	const float tw = std::round (std::min (room, c.width (shown_, 12 * s) + 20 * s)); x = std::round (std::min (x, (float)m.right () - tw - more - 6 * s)); const auto all = rect (x, y, tw + more, h); c.fill (all, colour::bg); hit (all, nullptr); const auto words_ = rect (x, y, tw, h); c.text (shown_, words_, 12 * s, colour::text, false, Side::middle);
	if (over (words_)) { tip = q.kind + (link ? L" \u00B7 Check where it goes before you open it" : L""); tipAt = words_; }
	float at = x + tw; const auto put = [&] (const std::wstring& name, float w, std::function<void ()> go) { const auto r = rect (at, y, w, h); if (over (r)) c.fill (r, colour::hover); c.fill (rect (at, y, 1, h), colour::line); c.text (name, r, 12 * s, colour::text, true, Side::middle); hit (r, std::move (go)); at += w; };
	if (n) put (std::to_wstring (code % here.size () + 1) + L"/" + std::to_wstring (here.size ()), n, [this] { code++; redraw (); });
	put (L"Copy", b, [this, v = q.text] { if (out.copyText) out.copyText (v); say (L"Copied"); }); if (link) put (L"Open", b, [this, v = q.text] { const auto go = out.openLink; close (); if (go) go (v); });
	c.frame (all, colour::strong);
}

// ---------- The backdrop ----------
void Overlay::setOff (bool on)
{
	if (on == (phase == Phase::set)) return;
	if (on) { endTyping (); pop = Pop::none; typingSize = false; if (mixing) mix (false); setWords (false); picked = -1; flat = made (); if (!flat) return; smallAt = 0; stale = true; focus = 0; typedSize = std::to_wstring (look.drop.w) + L"x" + std::to_wstring (look.drop.h); beside.bare = {}; fetch (); phase = Phase::set; }
	else { phase = Phase::edit; flat = {}; small_ = {}; preview = {}; slides.clear (); }
	redraw ();
}
void Overlay::fetch () // the pictures it uses, each read once
{
	if (!beside.bare) beside.bare = std::make_shared<const Image> (crop (*shot.desk.image, sel));
	const auto get = [&] (int i, const std::wstring& f, Picture& p) { if (loaded[i] == f) return; loaded[i] = f; p = {}; if (f.empty ()) return; auto n = std::make_shared<const Image> (decode (readFile (f), i == 1)); if (*n) p = n; else say (L"That picture couldn't be opened"); };
	get (0, look.drop.fill == Backdrop::own ? look.drop.picture : loaded[0], beside.picture); get (1, look.drop.logo, beside.logo);
	if (look.drop.two && !beside.second && out.earlier) { beside.second = out.earlier (shot.id); if (!beside.second && phase == Phase::set) say (L"There's no shot before this one"); }
}
std::wstring Overlay::browse ()
{
	wchar_t f[2048] = L""; OPENFILENAMEW o {}; o.lStructSize = sizeof o; o.hwndOwner = hwnd; o.lpstrFilter = L"Pictures\0*.png;*.jpg;*.jpeg;*.webp;*.bmp;*.gif\0"; o.lpstrFile = f; o.nMaxFile = 2048; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
	return hwnd && GetOpenFileNameW (&o) ? f : L"";
}
static void sizeIn (const std::wstring& t, Backdrop& b) { int w = 0, h = 0; if (swscanf (t.c_str (), L"%dx%d", &w, &h) == 2 && w >= 16 && h >= 16 && w <= 8000 && h <= 8000) { b.w = w; b.h = h; } }
void Overlay::typeSet (wchar_t c)
{
	std::wstring& t = focus == 1 ? typedSize : look.drop.name; if (!focus) return;
	if (c == L'\b') { if (!t.empty ()) t.pop_back (); }
	else if (focus == 1) { if (c == L'X' || c == L'*' || c == L' ' || c == L',') c = L'x'; if ((iswdigit (c) || (c == L'x' && t.find (L'x') == std::wstring::npos && !t.empty ())) && t.size () < 9) t += c; }
	else if (c >= 32 && c != 127 && t.size () < 40) t += c;
	if (focus == 1) sizeIn (t, look.drop);
	changed ();
}
bool Overlay::keySet (UINT v, bool ctrl)
{
	if (ctrl && v == 'C') finish (Then::copy);
	else if (ctrl && v == 'S') finish (Then::save);
	else if (v == VK_F3) finish (Then::pin);
	else if (focus) { if (v == VK_ESCAPE || v == VK_RETURN || v == VK_TAB) { focus = 0; redraw (); } }
	else if (v == VK_RETURN) finish (Then::copy);
	else if (v == VK_ESCAPE || v == 'G' || v == VK_BACK) setOff (false);
	return true;
}
void Overlay::paintSet (Canvas& c)
{
	Backdrop& b = look.drop; const Box m = screenBox (); c.fill ({(float)m.x, (float)m.y, (float)m.right (), (float)m.bottom ()}, 0x101010);
	const float full = 742, u = std::min (s, ((float)m.h - 24) / full), W = std::round (300 * u), pad = 16 * u, in_ = W - pad * 2; const auto side = rect ((float)m.right () - W, (float)m.y, W, (float)m.h);
	// The shot as it will be
	const float gap = 36 * s; const Box room {m.x + (int)gap, m.y + (int)gap, m.w - (int)(W + gap * 2), m.h - (int)(gap * 2)};
	const Box want = backdropSize ({0, 0, flat.w, flat.h}, b, beside, unit ()); const float f = std::min ({1.f, (float)room.w / (float)want.w, (float)room.h / (float)want.h});
	if (stale || !preview)
	{
		if (smallAt != f) { small_ = f < 1 ? resized (flat, (int)std::lround ((float)flat.w * f), (int)std::lround ((float)flat.h * f)) : flat; smallAt = f; }
		preview = c.bitmap (onBackdrop (small_, b, beside, unit () * f)); stale = false;
	}
	if (preview) { const auto z = preview->GetSize (); const auto r = rect (std::round ((float)room.x + ((float)room.w - z.width) / 2), std::round ((float)room.y + ((float)room.h - z.height) / 2), z.width, z.height); c.rt->DrawBitmap (preview.p, &r, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr); c.frame ({r.left - 1, r.top - 1, r.right + 1, r.bottom + 1}, colour::line); }
	{ const std::wstring t = std::to_wstring (want.w) + L" \u00D7 " + std::to_wstring (want.h); c.text (t, rect ((float)room.x, (float)m.y + 6 * s, 300 * s, 26 * s), 12 * s, colour::muted, true); }

	// Everything that can be changed
	c.fill (side, colour::bg); c.fill (rect (side.left, side.top, 1, (float)m.h), colour::line); hit (side, nullptr); slides.clear (); const float x = side.left + pad; float y = side.top + 10 * u;
	const auto title = [&] (const wchar_t* t) { y += 9 * u; c.text (t, rect (x, y, in_, 20 * u), 12 * u, colour::text, true); y += 23 * u; };
	const auto pick = [&] (std::initializer_list<const wchar_t*> names, int now, int across, const std::function<void (int)>& go) { int n = 0; const float w = in_ / (float)across, h = 28 * u; for (const auto* name : names) { const auto q = rect (std::round (x + w * (float)(n % across)), std::round (y + (h - 1) * (float)(n / across)), std::round (w) + 1, std::round (h)); const bool on = n == now; if (on) c.picked (q, u); else if (over (q)) c.fill (q, colour::hover); c.text (name, q, 11 * u, on ? colour::text : colour::muted, true, Side::middle); hit (q, [go, n] { go (n); }); n++; } y += (h - 1) * (float)((n + across - 1) / across) + 7 * u; };
	const auto dot = [&] (D2D1_RECT_F q, uint32_t a, uint32_t e, bool on, const std::function<void ()>& go) { const auto z = rect (std::round (q.left + 3 * u), std::round (q.top + 3 * u), std::round (q.right - q.left - 6 * u), std::round (q.bottom - q.top - 6 * u)); if (a == e) c.fill (z, a); else { c.fill (z, a); const float n = z.bottom - z.top; for (float k = 0; k < n; k++) c.fill ({z.right - (z.right - z.left) * (k + 1) / n, z.top + k, z.right, z.top + k + 1}, e); } if (on) c.frame ({z.left - 3 * u, z.top - 3 * u, z.right + 3 * u, z.bottom + 3 * u}, colour::white, std::max (1.f, 2 * u)); hit (q, go); };
	const auto field = [&] (int id, const std::wstring& t, const wchar_t* empty) { const auto q = rect (x, y, in_, 28 * u); c.fill (q, colour::panel); c.frame (q, focus == id ? colour::text : colour::strong); c.text (t.empty () && focus != id ? empty : t, {q.left + 10 * u, q.top, q.right - 4 * u, q.bottom}, 12 * u, t.empty () ? colour::muted : colour::text); if (focus == id) c.fill (rect (q.left + 11 * u + c.width (t, 12 * u), q.top + 6 * u, std::max (1.f, u), 16 * u), colour::text); hit (q, [this, id] { focus = id; redraw (); }); y += 35 * u; };
	const auto key = [&] (const std::wstring& t, D2D1_RECT_F q, const std::function<void ()>& go, bool live = true) { if (over (q) && live) c.fill (q, colour::hover); c.text (t, q, 11 * u, live ? colour::text : 0x6A6A66, true, Side::middle); if (live) { const float tw = c.width (t, 11 * u); c.fill (rect (std::round ((q.left + q.right - tw) / 2), std::round ((q.top + q.bottom) / 2 + 10 * u), tw, 1), colour::text); } hit (q, live ? go : nullptr); };

	c.title (titles::backdrop, x, y + 14 * u, u); y += 32 * u;
	{ // Looks you've kept
		size_t now = look.looks.size (); for (size_t i = 0; i < look.looks.size (); i++) { Backdrop l = look.looks[i]; l.always = b.always; if (l == b) now = i; }
		const float w = in_ / 6; for (size_t i = 0; i < look.looks.size (); i++) { const Backdrop& l = look.looks[i]; const auto [a, e] = l.fill == Backdrop::plain ? std::pair {l.colour, l.colour} : l.fill == Backdrop::gradient ? BLENDS[std::clamp (l.blend, 0, 7)] : l.fill == Backdrop::own ? std::pair<uint32_t, uint32_t> {0x6A6A66, 0x2A2A28} : coloursOf (beside.bare ? *beside.bare : flat); dot (rect (x + w * (float)i, y, w, 28 * u), a, e, i == now, [this, i] { const bool keep = look.drop.always; look.drop = look.looks[i]; look.drop.always = keep; typedSize = std::to_wstring (look.drop.w) + L"x" + std::to_wstring (look.drop.h); fetch (); changed (); }); }
		if (!look.looks.empty ()) y += 33 * u;
		key (now < look.looks.size () ? L"Forget this look" : look.looks.size () >= 6 ? L"Six looks is the most" : L"Keep this look", rect (x, y, in_, 26 * u), [this, now] { if (now < look.looks.size ()) look.looks.erase (look.looks.begin () + (ptrdiff_t)now); else look.looks.push_back (look.drop); redraw (); }, now < look.looks.size () || look.looks.size () < 6); y += 28 * u;
	}
	title (L"Behind it"); pick ({L"Auto", L"Colour", L"Blend", L"Picture"}, b.fill, 4, [this] (int n) { look.drop.fill = n; if (n == Backdrop::own) { if (look.drop.picture.empty ()) look.drop.picture = browse (); if (look.drop.picture.empty ()) look.drop.fill = Backdrop::automatic; } fetch (); changed (); });
	if (b.fill == Backdrop::plain) { static constexpr uint32_t C[] = {0xFF2A1F, 0xFF8A1F, 0xFFD23F, 0x3FD07A, 0x2CC9C0, 0x39A0FF, 0x9B5CFF, 0xFF5CB8, 0xFFFFFF, 0xC9C9C4, 0x2A2A28, 0x0C0C0C}; const float w = in_ / 6; for (size_t i = 0; i < std::size (C); i++) dot (rect (x + w * (float)(i % 6), y + 28 * u * (float)(i / 6), w, 28 * u), C[i], C[i], b.colour == C[i], [this, v = C[i]] { look.drop.colour = v; changed (); }); y += 58 * u; }
	else if (b.fill == Backdrop::gradient) { const float w = in_ / 4; for (size_t i = 0; i < std::size (BLENDS); i++) dot (rect (x + w * (float)(i % 4), y + 28 * u * (float)(i / 4), w, 28 * u), BLENDS[i].first, BLENDS[i].second, b.blend == (int)i, [this, i] { look.drop.blend = (int)i; changed (); }); y += 58 * u; }
	else if (b.fill == Backdrop::own) { std::wstring t = fs::path (b.picture).filename ().wstring (); if (t.size () > 26) t = t.substr (0, 25) + L"\u2026"; key (t, rect (x, y, in_, 28 * u), [this] { if (const auto p = browse (); !p.empty ()) { look.drop.picture = p; fetch (); changed (); } }); y += 58 * u; }
	else { c.text (L"Colours from the shot itself", rect (x, y, in_, 24 * u), 11 * u, colour::muted); y += 58 * u; }
	const auto slide = [&] (const wchar_t* name, int* v, int most) { c.text (name, rect (x, y, 74 * u, 26 * u), 12 * u); const auto q = rect (x + 78 * u, y, in_ - 112 * u, 26 * u); const float t = (float)*v / (float)most, cy = std::round (y + 13 * u); c.fill (rect (q.left, cy - u, q.right - q.left, 2 * u), 0x6A6A68); c.fill (rect (q.left, cy - 3 * u, (q.right - q.left) * t, 6 * u), colour::text); c.fill (rect (q.left + (q.right - q.left) * t - 2 * u, cy - 9 * u, 4 * u, 18 * u), colour::text); c.text (std::to_wstring (*v), rect (q.right, y, 34 * u, 26 * u), 12 * u, colour::muted, false, Side::right); slides.push_back ({q, v, most}); hits.push_back ({{q.left - 6 * u, q.top, q.right + 6 * u, q.bottom}, nullptr, {}, true}); slides.back ().r = q; y += 28 * u; };
	slide (L"Padding", &b.pad, 40); slide (L"Corners", &b.round, 100); slide (L"Shadow", &b.shadow, 100);
	title (L"Size"); pick ({L"Fit", L"Square", L"16:9", L"4:3", L"9:16", L"Your own"}, b.size, 3, [this] (int n) { look.drop.size = n; focus = n == Backdrop::typed ? 1 : 0; smallAt = 0; changed (); });
	if (b.size == Backdrop::typed) field (1, typedSize, L"1200x675"); else y += 35 * u;
	const auto tick = [&] (const wchar_t* name, bool* v, bool pictures_) { const auto q = rect (x, y, in_, 27 * u); if (over (q)) c.fill ({q.left - 6 * u, q.top, q.right + 6 * u, q.bottom}, colour::hover); c.text (name, q, 12 * u); const auto z = rect (std::round (q.right - 17 * u), std::round (y + 5 * u), std::round (17 * u), std::round (17 * u)); { const float p = std::max (1.f, std::round (2 * u)), a = std::round (z.left), e = a + 8 * p, t0 = std::round (z.top), t1 = t0 + 8 * p; const uint32_t k = *v ? colour::text : colour::muted; for (const float g : {a, e - p}) c.fill ({g, t0, g + p, t1}, k); for (const float g : {t0, t1 - p}) { c.fill ({a, g, a + 2 * p, g + p}, k); c.fill ({e - 2 * p, g, e, g + p}, k); } if (*v) c.fill ({a + 2 * p, t0 + 2 * p, e - 2 * p, t1 - 2 * p}, k); } hit (q, [this, v, pictures_] { *v = !*v; if (pictures_) { fetch (); if (v == &look.drop.two && !beside.second) *v = false; } changed (); }); y += 28 * u; };
	tick (L"Window bar on top", &b.bar, false); tick (L"Shot before it, side by side", &b.two, true); tick (L"Your name in the corner", &b.mark, true);
	if (b.mark) { const auto q = rect (x + in_ - 74 * u, y, 74 * u, 28 * u); const float keep = y; { const auto old = in_; (void)old; const auto z = rect (x, y, in_ - 80 * u, 28 * u); c.fill (z, colour::panel); c.frame (z, focus == 2 ? colour::text : colour::strong); c.text (b.name.empty () && focus != 2 ? L"Type it" : b.name, {z.left + 10 * u, z.top, z.right - 4 * u, z.bottom}, 12 * u, b.name.empty () ? colour::muted : colour::text); if (focus == 2) c.fill (rect (std::min (z.right - 3 * u, z.left + 11 * u + c.width (b.name, 12 * u)), z.top + 6 * u, std::max (1.f, u), 16 * u), colour::text); hit (z, [this] { focus = 2; redraw (); }); } key (b.logo.empty () ? L"Logo\u2026" : L"No logo", q, [this] { look.drop.logo = look.drop.logo.empty () ? browse () : L""; fetch (); changed (); }); y = keep + 33 * u; } else y += 33 * u;
	tick (L"Use this for every shot", &b.always, false);

	const float h = std::round (40 * u), bottom = std::round (side.bottom - h - 12 * u), third = in_ / 5; const auto put = [&] (int i, int n, const wchar_t* icon, const wchar_t* t, const std::function<void ()>& go) { const auto q = rect (std::round (x + third * (float)i), bottom, std::round (third * (float)n), h); button (c, q, icon, false, true, go, t); };
	put (0, 1, L"M14 5l-7 7l7 7M7 12h13", L"Back to drawing (Esc)", [this] { setOff (false); }); put (1, 1, L"M9 3h6l-1 7l4 4H6l4-4zM12 14v7", L"Pin on top (F3)", [this] { finish (Then::pin); }); put (2, 1, L"M4 4h13l3 3v13H4zM8 4v5h7V4M8 20v-7h8v7", L"Save (Ctrl+S)", [this] { finish (Then::save); });
	const auto go = rect (std::round (x + third * 3), bottom, std::round (third * 2), h); c.block (go, u, over (go)); c.text (L"Copy", solid (go, u), 13 * u, colour::ink, true, Side::middle); hit (go, [this] { finish (Then::copy); });
}
} // namespace nabbshot
