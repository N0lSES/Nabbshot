#include "overlay.h"
#include <cwctype>

namespace nabbshot
{
struct ToolInfo { Tool t; const wchar_t *name, *icon, *hint; wchar_t key; bool coloured, sized; const wchar_t *one = nullptr, *other = nullptr; int alt = 0; };
#define ROUND L"M12 4C16.42 4 20 7.58 20 12C20 16.42 16.42 20 12 20C7.58 20 4 16.42 4 12C4 7.58 7.58 4 12 4z"
#define SQUARE L"M5 5h14v14H5z"
static const ToolInfo TOOLS[] = { // the top row, then the bottom one
	{Tool::move, L"Move", L"M12 3v18M3 12h18M9 6l3-3 3 3M9 18l3 3 3-3M6 9l-3 3 3 3M18 9l3 3-3 3", L"Drag the box, or something you drew. Delete removes it", 'V', false, false},
	{Tool::pen, L"Pen", L"M4 20l1-5L16 4l4 4L9 19zM13 7l4 4", L"Hold Shift for a straight line", 'P', true, true},
	{Tool::line, L"Line", L"M5 19L19 5", L"Hold Shift to keep it level. Bend it with Move", 'L', true, true},
	{Tool::arrow, L"Arrow", L"M5 19L19 5M10 5h9v9", L"Hold Shift to keep it level. Bend it with Move", 'A', true, true},
	{Tool::box, L"Box", L"M4 5h16v14H4z", L"Hold Shift for a square", 'R', true, true},
	{Tool::circle, L"Circle", ROUND, L"Hold Shift for a round one", 'O', true, true},
	{Tool::mark, L"Highlighter", L"M4 20h16M8 15l-1-4l8-8l5 5l-8 8z", L"Follows words. Hold Shift to draw freely", 'H', true, true},
	{Tool::text, L"Text", L"M5 7V4h14v3M12 4v16M9 20h6", L"Click where it should go", 'T', true, true},
	{Tool::step, L"Numbers", L"M12 3C16.97 3 21 7.03 21 12C21 16.97 16.97 21 12 21C7.03 21 3 16.97 3 12C3 7.03 7.03 3 12 3zM10 9l2.5-1.5V17", L"Each click adds the next number", 'N', true, true},
	{Tool::ruler, L"Ruler", L"M3 15L15 3l6 6L9 21zM7 11l2 2M10 8l3 3M13 5l2 2", L"Measures in pixels. Hold Shift to keep it level", 'U', true, true},
	{Tool::sticker, L"Stickers", L"M20 13V7C20 5.3 18.7 4 17 4H7C5.3 4 4 5.3 4 7v10C4 18.7 5.3 20 7 20h6zM20 13h-4C14.3 13 13 14.3 13 16v4M8.5 9v1.5M15 9v1.5", L"Click where it goes. Its corner makes it bigger, the dot above turns it", 'J', true, true},
	{Tool::blur, L"Blur", L"M12 3c4 5 6 8 6 11C18 17.31 15.31 20 12 20C8.69 20 6 17.31 6 14c0-3 2-6 6-11z", L"Drag over what to soften", 'B', false, false},
	{Tool::pix, L"Pixelate", L"M4 4h16v16H4zM4 9.3h16M4 14.7h16M9.3 4v16M14.7 4v16", L"Drag over what to hide", 'X', false, false},
	{Tool::erase, L"Eraser", L"M9 20l-5-5L14 5l6 6l-9 9zM9 10l6 6M9 20h11", L"Paint over something and what's around it fills in", 'E', false, true},
	{Tool::spot, L"Spotlight", L"M12 7C14.76 7 17 9.24 17 12C17 14.76 14.76 17 12 17C9.24 17 7 14.76 7 12C7 9.24 9.24 7 12 7zM12 2v2M12 20v2M2 12h2M20 12h2M5 5l1.4 1.4M17.6 17.6L19 19M19 5l-1.4 1.4M6.4 17.6L5 19", L"Drag over what matters: the rest goes dark", 'S', false, true, ROUND, SQUARE, 0},
	{Tool::zoom, L"Magnify", L"M10 4C13.31 4 16 6.69 16 10C16 13.31 13.31 16 10 16C6.69 16 4 13.31 4 10C4 6.69 6.69 4 10 4zM14.5 14.5L20 20M10 7.5v5M7.5 10h5", L"Drag from the spot to where the close-up goes. The wheel zooms", 'M', true, true, ROUND, SQUARE, 1},
	{Tool::cut, L"Cut out a strip", L"M3 8h18M3 16h18M8 12h8M12 2v3M12 19v3", L"Drag down or across: that part goes, and the gap closes", 'K', false, false, L"M4 12h16", L"M3 14l3-4l3 4l3-4l3 4l3-4l3 4", 2},
};
static const std::pair<const wchar_t*, uint32_t> COLOURS[] = {{L"Red", 0xFF2A1F}, {L"Orange", 0xFF8A1F}, {L"Yellow", 0xFFD23F}, {L"Green", 0x3FD07A}, {L"Teal", 0x2CC9C0}, {L"Blue", 0x39A0FF}, {L"Purple", 0x9B5CFF}, {L"Pink", 0xFF5CB8}, {L"Brown", 0x9A6238}, {L"Grey", 0x8E8E8A}, {L"White", 0xFFFFFF}, {L"Black", 0x0C0C0C}};
static const ToolInfo& infoOf (Tool t) { for (const auto& i : TOOLS) if (i.t == t) return i; return TOOLS[0]; }
std::wstring colourText (uint32_t c, int f)
{
	if (f == 0) return hexOf (c);
	wchar_t t[40]; const int r = (int)((c >> 16) & 255), g = (int)((c >> 8) & 255), b = (int)(c & 255);
	if (f == 1) swprintf (t, 40, L"rgb(%d, %d, %d)", r, g, b);
	else { float h = 0, s = 0, v = 0; toHsv (c, h, s, v); const float l = v * (1 - s / 2), m = std::min (l, 1 - l); swprintf (t, 40, L"hsl(%d, %d%%, %d%%)", (int)std::lround (h * 360) % 360, (int)std::lround (m > 0 ? (v - l) / m * 100 : 0), (int)std::lround (l * 100)); }
	return t;
}
std::wstring hexOf (uint32_t c) { wchar_t t[8]; swprintf (t, 8, L"#%06X", (unsigned)(c & 0xFFFFFF)); return t; }
#undef ROUND
#undef SQUARE
uint32_t fromHsv (float h, float s, float v)
{
	const auto f = [&] (float n) { const float k = std::fmod (n + h * 6, 6.f), c = v - v * s * std::clamp (std::min (k, 4 - k), 0.f, 1.f); return (uint32_t)std::lround (std::clamp (c, 0.f, 1.f) * 255); };
	return f (5) << 16 | f (3) << 8 | f (1);
}
void toHsv (uint32_t c, float& h, float& s, float& v)
{
	const float r = (float)((c >> 16) & 255) / 255, g = (float)((c >> 8) & 255) / 255, b = (float)(c & 255) / 255, m = std::max ({r, g, b}), d = m - std::min ({r, g, b}); v = m; s = m > 0 ? d / m : 0;
	if (d > 0) { h = m == r ? (g - b) / d : m == g ? 2 + (b - r) / d : 4 + (r - g) / d; h = h < 0 ? (h + 6) / 6 : h / 6; } // (a grey keeps the hue it had)
}
static const std::pair<const wchar_t*, const wchar_t*> CUTS[] = {{L"Box", L"M4 5h16v14H4z"}, {L"Rounded", L"M8 5h8C18.2 5 20 6.8 20 9v6C20 17.2 18.2 19 16 19H8C5.8 19 4 17.2 4 15V9C4 6.8 5.8 5 8 5z"}, {L"Circle", L"M12 4C16.42 4 20 7.58 20 12C20 16.42 16.42 20 12 20C7.58 20 4 16.42 4 12C4 7.58 7.58 4 12 4z"}, {L"Star", L"M12 3.5l2.6 5.6 6.1.7-4.5 4.2 1.2 6L12 17l-5.4 3 1.2-6L3.3 9.8l6.1-.7z"}, {L"Heart", L"M12 20C5 15 3.5 11.5 3.5 9C3.5 6.5 5.4 4.8 7.6 4.8C9.5 4.8 11 5.8 12 7.5C13 5.8 14.5 4.8 16.4 4.8C18.6 4.8 20.5 6.5 20.5 9C20.5 11.5 19 15 12 20z"}, {L"Hexagon", L"M8 5h8l4.5 7L16 19H8l-4.5-7z"}, {L"Triangle", L"M12 4.5L20.5 19h-17z"}, {L"Diamond", L"M12 3.5l8.5 8.5-8.5 8.5L3.5 12z"}, {L"By hand", L"M5 8C7 4 12 3 16 5C21 7.5 21 13 18 15.5C15 18 13 15.5 11 17.5C9 19.5 6 20 4.5 17C3 14 3.8 10.5 5 8z"}}; // as in Cut
static const std::pair<const wchar_t*, const wchar_t*> BRUSHES[] = {{L"Pen", L""}, {L"Paintbrush", L"Thin where it starts and ends"}, {L"Flat nib", L"Thick one way, thin the other"}, {L"Pencil", L""}, {L"Spray", L""}, {L"Glow", L""}, {L"Dashes", L""}}; // as in Brush
static double clockNow () { static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency (&q); return (double)q.QuadPart; } (); LARGE_INTEGER t; QueryPerformanceCounter (&t); return (double)t.QuadPart / f; }
static bool shiftDown () { return GetKeyState (VK_SHIFT) < 0; }
static std::wstring sizeOf (const Box& b) { return std::to_wstring (b.w) + L" \u00D7 " + std::to_wstring (b.h); }
static std::wstring cutTo (std::wstring s, size_t n) { if (s.size () > n) { s.resize (n - 1); s += L'\u2026'; } return s; }

Overlay::Overlay (Look& l, Out o) : look (l), out (std::move (o)) {}
void Overlay::setUp (Desk d, Box l, float scale)
{
	shot = {}; shot.desk = std::move (d); last = l; s = scale; k = 1; view = {0, 0, shot.desk.image->w, shot.desk.image->h}; phase = Phase::pick; still = tall = false; kept = {}; loop.clear (); pop = Pop::none; typingSize = false; marks.clear ();
	hidden = std::make_shared<Hidden> (shot.desk.image, scale);
}
void Overlay::setUp (Shot x, Box v, float scale)
{
	shot = std::move (x); kept = {}; loop.clear (); pop = Pop::none; typingSize = false; marks.clear (); if (seeThrough (*shot.desk.image)) // one that was cut out before stays that way
	{
		auto n = std::make_shared<Image> (*shot.desk.image); kept = {n->w, n->h, std::vector<uint8_t> (n->px.size ())}; for (size_t i = 0; i < n->px.size (); i++) { kept.a[i] = (uint8_t)(n->px[i] >> 24); n->px[i] |= 0xFF000000u; } shot.desk.image = n;
	}
	s = scale; view = v; k = (float)v.w / (float)shot.desk.image->w; still = k != 1 || v.x || v.y;
	sel = last = shot.area; list = shot.ink; phase = Phase::edit; hidden = std::make_shared<Hidden> (shot.desk.image, scale / std::min (k, 1.f));
}
bool Overlay::choose (Desk d, Box l, For f, std::wstring hint)
{
	const Box where {d.x, d.y, d.image->w, d.image->h}; const float scale = [&] { POINT p; GetCursorPos (&p); return d.monitorAt (p.x - d.x, p.y - d.y).scale; } ();
	setUp (std::move (d), l, scale); want (f); asks = std::move (hint);
	if (!create (L"Nabbshot", where, WS_EX_TOPMOST)) return false;
	POINT p; GetCursorPos (&p); mx = (float)(p.x - where.x); my = (float)(p.y - where.y);
	drawNow (); ShowWindow (hwnd, SW_SHOW); SetWindowPos (hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); SetForegroundWindow (hwnd); SetFocus (hwnd);
	return true;
}
bool Overlay::change (Shot x)
{
	const bool here = !x.desk.monitors.empty (); // still has the whole screen it came from
	Box where {x.desk.x, x.desk.y, x.desk.image->w, x.desk.image->h}, v {0, 0, where.w, where.h}; float scale = 1;
	if (here) scale = x.desk.monitorAt (x.area.x + x.area.w / 2, x.area.y + x.area.h / 2).scale;
	else
	{
		POINT p; GetCursorPos (&p); const auto all = monitors (); if (all.empty ()) return false;
		const Monitor* m = &all[0]; for (const auto& a : all) if (a.box.has (p.x, p.y)) m = &a;
		const Box mb = m->box; scale = m->scale; const float roomW = (float)mb.w - 80 * scale, roomH = (float)mb.h - 250 * scale;
		float f = std::min ({1.f, roomW / (float)where.w, roomH / (float)where.h}); const float g = std::min (1.f, (roomW - 160 * scale) / (float)where.w); tall = where.h > where.w * 3 / 2 && g > f * 1.6f; if (tall) f = g; // (a long one is moved through instead)
		v.w = std::max (1, (int)((float)where.w * f)); v.h = std::max (1, (int)((float)where.h * f));
		v.x = (mb.w - v.w) / 2; v.y = (int)(50 * scale) + std::max (0, (int)(roomH - (float)v.h) / 2); if (tall) v.y = (int)(50 * scale); where = mb;
		x.desk.monitors = {{{0, 0, mb.w, mb.h}, scale, true}};
	}
	const bool t = tall; setUp (std::move (x), v, scale); still = !here; tall = t;
	if (!create (L"Nabbshot", where, WS_EX_TOPMOST)) return false;
	POINT p; GetCursorPos (&p); mx = (float)(p.x - where.x); my = (float)(p.y - where.y);
	drawNow (); ShowWindow (hwnd, SW_SHOW); SetForegroundWindow (hwnd); SetFocus (hwnd);
	return true;
}

Box Overlay::screenBox () const
{
	if (still) return shot.desk.monitors.empty () ? view : shot.desk.monitors.front ().box;
	return phase == Phase::pick ? shot.desk.monitorAt ((int)mx, (int)my).box : shot.desk.monitorAt (sel.x + sel.w / 2, sel.y + sel.h / 2).box;
}
Box Overlay::snap (std::wstring* name) const
{
	const int x = (int)mx, y = (int)my; const Monitor& m = shot.desk.monitorAt (x, y); const Window* w = whole ? nullptr : shot.desk.windowAt (x, y);
	if (!w) { if (name) *name = shot.desk.monitors.size () > 1 ? L"This screen" : L"Whole screen"; return m.box; }
	Box b = w->box; if (name) *name = cutTo (w->title.empty () ? w->app.empty () ? L"Window" : w->app : w->title, 40);
	if (depth > 0) // the wheel goes into its parts, biggest first
	{
		std::vector<Box> in; for (const auto& p : w->parts) if (p.has (x, y) && std::find (in.begin (), in.end (), p) == in.end ()) in.push_back (p);
		std::sort (in.begin (), in.end (), [] (const Box& a, const Box& c) { return (int64_t)a.w * a.h > (int64_t)c.w * c.h; });
		if (!in.empty ()) { b = in[(size_t)std::min (depth, (int)in.size ()) - 1]; if (name) *name = L"Part of " + *name; }
	}
	return b;
}
void Overlay::begin (Box b, std::wstring kind)
{
	sel = b.cut ({0, 0, shot.desk.image->w, shot.desk.image->h}); if (sel.w < 1 || sel.h < 1) return;
	const Window* w = shot.desk.windowAt (sel.x + sel.w / 2, sel.y + sel.h / 2);
	shot.kind = std::move (kind); shot.cut = purpose == For::shot && !quick && shot.kind == L"Area" && drag == Drag::area ? look.cut : Cut::box; shot.path = loop; if (shot.cut == Cut::free && loop.size () < 3) shot.cut = Cut::box; shot.title = w && shot.kind != L"Screen" ? w->title : L""; shot.app = w && shot.kind != L"Screen" ? w->app : L"";
	list.clear (); back.clear (); forth.clear (); picked = typing = -1; phase = Phase::edit; codes.clear (); setWords (false); if (drag == Drag::none) { if (handing ()) handOver (); else ask (quick ? justText : look.tool == Tool::mark && look.follow ? toMark : codesOnly); }
}
void Overlay::handOver () { shot.area = sel; Shot x = std::move (shot); const auto go = out.part; close (); if (go) go (std::move (x)); }
void Overlay::pan (float by) { if (!tall) return; const Box m = screenBox (); view.y = std::clamp (view.y + (int)by, std::min ((int)(50 * s), m.h - (int)(130 * s) - view.h), (int)(50 * s)); if (drag != Drag::none) moved (); redraw (); }
void Overlay::takeColour (uint32_t c)
{
	c &= 0xFFFFFF; std::erase (look.taken, c); look.taken.insert (look.taken.begin (), c); if (look.taken.size () > 12) look.taken.resize (12);
	const bool more = shiftDown (); several = std::min (several + 1, (int)look.taken.size ()); std::wstring t; for (int i = several; i-- > 0;) t += (t.empty () ? L"" : L"\r\n") + colourText (look.taken[(size_t)i], look.format);
	if (out.copyText) out.copyText (t);
	if (more) { note = std::to_wstring (several) + (several == 1 ? L" taken" : L" taken"); redraw (); return; }
	const auto tell = out.colour; close (); if (tell) tell (t);
}
void Overlay::colourIn (uint32_t c, bool step)
{
	look.c = c; if (Shape* n = chosen ()) if (infoOf (n->t).coloured && n->c != c) { if (step && typing < 0) remember (); n = chosen (); n->c = c; }
	redraw ();
}
void Overlay::mix (bool open)
{
	if (open && !mixing) { toHsv (look.c, hue, sat, val); hex = hexOf (look.c).substr (1); if (picked >= 0 && typing < 0) remember (); }
	if (!open && mixing) // yours to use again
	{
		bool known = false; for (const auto& [n, c] : COLOURS) known = known || c == look.c;
		if (!known) { std::erase (look.own, look.c); look.own.insert (look.own.begin (), look.c); if (look.own.size () > 4) look.own.resize (4); }
	}
	mixing = open; dropping = false; redraw ();
}
void Overlay::mixed () { const uint32_t c = fromHsv (hue, sat, val); hex = hexOf (c).substr (1); colourIn (c, false); }
void Overlay::again () { if (still) { close (); return; } mixing = dropping = false; setWords (false); codes.clear (); serial++; waiting = false; phase = Phase::pick; pop = Pop::none; typingSize = false; loop.clear (); drag = Drag::none; list.clear (); back.clear (); forth.clear (); picked = typing = -1; whole = false; depth = 0; redraw (); }
void Overlay::undo () { endTyping (); if (back.empty ()) return; forth.push_back (list); list = back.back (); back.pop_back (); picked = -1; redraw (); }
void Overlay::redo () { endTyping (); if (forth.empty ()) return; back.push_back (list); list = forth.back (); forth.pop_back (); picked = -1; redraw (); }
void Overlay::endTyping () { if (typing < 0) return; if (list[(size_t)typing].text.empty ()) { list.erase (list.begin () + typing); if (!back.empty ()) back.pop_back (); } typing = -1; }
void Overlay::finish (Then t)
{
	endTyping (); shot.area = sel; shot.ink = list;
	Image i = phase == Phase::set ? std::move (flat) : made (); if (!i) return;
	if (phase == Phase::set || (look.drop.always && !still)) { fetch (); i = onBackdrop (i, look.drop, beside, unit ()); } // (one that's already been set isn't set again)
	Shot x = shot; if (still) x.desk.monitors.clear ();
	const auto done = out.done; close (); if (done) done (std::move (x), std::move (i), t);
}
Image Overlay::made () // the shot with everything on it, in its shape
{
	Image i = finished (*shot.desk.image, sel, list, *hidden); if (!i || (shot.cut == Cut::box && kept.a.empty ())) return i;
	Mask m = maskOf (shot.cut, shot.path, sel.w, sel.h); if (kept.w == sel.w && kept.h == sel.h) for (size_t n = 0; n < m.a.size (); n++) m.a[n] = (uint8_t)(m.a[n] * kept.a[n] / 255);
	if (i.w != sel.w || i.h != sel.h) // strips were taken out: out of the shape as well
	{
		Image g (sel.w, sel.h); for (size_t n = 0; n < m.a.size (); n++) g.px[n] = 0xFF000000u | m.a[n]; auto cuts = list; for (auto& c : cuts) c.alt = false; g = without (g, {(float)sel.x, (float)sel.y}, cuts); m = {g.w, g.h, std::vector<uint8_t> (g.px.size ())}; for (size_t n = 0; n < g.px.size (); n++) m.a[n] = (uint8_t)(g.px[n] & 255);
	}
	cutOut (i, m); return i;
}
void Overlay::setCut (Cut c) { look.cut = c; if (phase == Phase::edit) { shot.cut = c == Cut::free && shot.path.size () < 3 ? Cut::box : c; } redraw (); }
bool Overlay::shift () const { return held_ || shiftDown (); }
void Overlay::square (float ax, float ay, float& x, float& y, float l, float t, float r, float b) const
{
	const float dx = x - ax, dy = y - ay, room = std::min (dx < 0 ? ax - l : r - ax, dy < 0 ? ay - t : b - ay), side = std::min (std::max (std::abs (dx), std::abs (dy)), std::max (1.f, room)); x = ax + (dx < 0 ? -side : side); y = ay + (dy < 0 ? -side : side);
}
void Overlay::say (std::wstring t) { toast = std::move (t); if (hwnd) SetTimer (hwnd, 7, 2800, nullptr); redraw (); }
void Overlay::shapeUp (const std::function<void (Shape&)>& f) { if (!chosen ()) return; if (typing < 0) remember (); f (*chosen ()); redraw (); }

void Overlay::down ()
{
	const Pt p = at (); px = p.x; py = p.y; sx = mx; sy = my; note.clear ();
	if (phase == Phase::pick) { if (purpose == For::colour) { const Image& i = *shot.desk.image; takeColour (i.at (std::clamp ((int)p.x, 0, i.w - 1), std::clamp ((int)p.y, 0, i.h - 1))); return; } drag = Drag::area; return; }
	if (phase == Phase::set) { focus = 0; for (size_t i = 0; i < slides.size (); i++) if (in (slides[i].r, mx, my)) { sliding = i; drag = Drag::slide; moved (); return; } return; }
	if (quick) return;
	if (typingSize) sizeDone (true);
	if (pop != Pop::none) { if (in (popBar, mx, my)) { drag = Drag::bar; moved (); return; } if (!in (popBox, mx, my)) { pop = Pop::none; redraw (); return; } return; }
	if (in (track, mx, my) && !words && !dropping) { if (chosen () && typing < 0) remember (); drag = Drag::size; moved (); return; }
	if (words) { wordA = wordB = in (onScreen (sel), mx, my) ? wordAt (p) : -1; drag = Drag::word; return; }
	if (dropping) { const Image& i = *shot.desk.image; const uint32_t c = i.at (std::clamp ((int)p.x, 0, i.w - 1), std::clamp ((int)p.y, 0, i.h - 1)) & 0xFFFFFF; dropping = false; toHsv (c, hue, sat, val); hex = hexOf (c).substr (1); colourIn (c, false); return; }
	if (mixing && in (shade, mx, my)) { drag = Drag::shade; moved (); return; }
	if (mixing && in (rainbow, mx, my)) { drag = Drag::hue; moved (); return; }
	if (mixing) mix (false); // a click elsewhere takes the colour
	const D2D1_RECT_F r = onScreen (sel);
	if (const Shape* n = chosen (); n && typing < 0)
	{
		const auto h = n->handles (); for (size_t i = h.size (); i-- > 0;) if (std::hypot (h[i].x - p.x, h[i].y - p.y) * k <= 9 * s) { remember (); held = i; drag = Drag::handle; return; }
	}
	if (!still)
	{
		const float g = 9 * s; gh = gv = 0;
		const bool nx = mx > r.left - g && mx < r.right + g, ny = my > r.top - g && my < r.bottom + g;
		const float cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
		if (nx && ny)
		{
			const int h = std::abs (mx - r.left) <= g ? -1 : std::abs (mx - r.right) <= g ? 1 : 0, v = std::abs (my - r.top) <= g ? -1 : std::abs (my - r.bottom) <= g ? 1 : 0;
			// The corners and the middle of each side; along the rest of an edge you can still draw.
			if ((h && v) || (h && std::abs (my - cy) <= g) || (v && std::abs (mx - cx) <= g)) { gh = h; gv = v; }
		}
		if (gh || gv) { endTyping (); drag = Drag::grip; was = sel; return; }
	}
	if (!in (r, mx, my)) { endTyping (); if (!still) drag = Drag::area; return; }
	if (typing >= 0) { const bool same = in (list[(size_t)typing].bounds (), p.x, p.y); endTyping (); if (same || look.tool == Tool::text) { if (same) return; } }
	if (look.tool == Tool::move || look.tool == Tool::sticker)
	{
		picked = -1; for (int i = (int)list.size () - 1; i >= 0; i--) if ((look.tool == Tool::move || list[(size_t)i].t == Tool::sticker) && list[(size_t)i].touches (p, 6 * s / k)) { picked = i; break; }
		if (picked >= 0) { remember (); drag = Drag::shape; const Shape& z = list[(size_t)picked]; if (z.t == Tool::zoom) { held = std::hypot (p.x - z.b ().x, p.y - z.b ().y) <= z.bubble () ? 1 : 0; drag = Drag::handle; } } else if (look.tool == Tool::sticker) { if (look.sticker.empty ()) popUp (Pop::stickers); else place (look.sticker); } else if (!still) { drag = Drag::sel; was = sel; }
		return;
	}
	Shape n; n.t = look.tool; n.c = look.c; n.size = look.size (n.t); n.k = s / std::min (k, 1.f); n.pts = {p}; if (n.t == Tool::pen) { n.brush = look.brush; if (look.speed && followsSpeed (n.brush)) { n.fast = {1}; penFast = 1; penAt = clockNow (); } } if (n.t == Tool::text) { n.font = look.font; n.bold = look.bold; n.slant = look.slant; } n.zoom = look.zoom; if (const auto& t = infoOf (n.t); t.one) n.alt = look.alts[t.alt];
	if (n.t == Tool::step) { n.n = 1; for (const auto& i : list) if (i.t == Tool::step) n.n = std::max (n.n, i.n + 1); remember (); list.push_back (n); return; }
	if (n.t == Tool::text)
	{
		for (int i = (int)list.size () - 1; i >= 0; i--) if (list[(size_t)i].t == Tool::text && in (list[(size_t)i].bounds (), p.x, p.y)) { remember (); typing = i; caret = list[(size_t)i].text.size (); return; }
		n.pts[0].y -= n.letters () * 0.7f; remember (); list.push_back (n); typing = (int)list.size () - 1; caret = 0; return;
	}
	making = std::make_unique<Shape> (n); drag = Drag::ink;
}
void Overlay::moved ()
{
	const Pt p = at (); const Box all {0, 0, shot.desk.image->w, shot.desk.image->h};
	switch (drag)
	{
		case Drag::none: return;
		case Drag::word: if (const int w = wordAt (p); w >= 0) { if (wordA < 0) wordA = w; wordB = w; } return;
		case Drag::slide: if (sliding < slides.size ()) { auto& q = slides[sliding]; const int v = (int)std::lround (std::clamp ((mx - q.r.left) / (q.r.right - q.r.left), 0.f, 1.f) * (float)q.most); if (*q.v != v) { *q.v = v; changed (); } } return;
		case Drag::handle: { Shape& z = list[(size_t)picked]; if (z.t == Tool::zoom) { z.pts[held].x += p.x - px; z.pts[held].y += p.y - py; } else z.pull (held, p); px = p.x; py = p.y; return; }
		case Drag::size: { const auto& z = rangeOf (sizedAs (chosen () ? chosen ()->t : look.tool)); const float t = std::clamp ((mx - track.left - 7 * s) / std::max (1.f, track.right - track.left - 14 * s), 0.f, 1.f); sizeTo (std::round (z.low + (z.high - z.low) * std::pow (t, 1.6f)), false); return; }
		case Drag::bar: barTo (my); return;
		case Drag::shade: sat = std::clamp ((mx - shade.left) / (shade.right - shade.left), 0.f, 1.f); val = 1 - std::clamp ((my - shade.top) / (shade.bottom - shade.top), 0.f, 1.f); mixed (); return;
		case Drag::hue: hue = std::clamp ((my - rainbow.top) / (rainbow.bottom - rainbow.top), 0.f, 0.9999f); mixed (); return;
		case Drag::area:
		{
			if (std::abs (mx - sx) + std::abs (my - sy) < 6 * s) return;
			float ex = p.x, ey = p.y; const bool loops = look.cut == Cut::free && purpose == For::shot && !quick;
			if (loops) // around it, by hand
			{
				if (loop.empty ()) loop = {{px, py}}; for (auto& q : loop) if (sel.w > 0 && phase == Phase::edit && drag == Drag::area && loop.size () > 1) q = {(float)sel.x + q.x * (float)sel.w, (float)sel.y + q.y * (float)sel.h};
				const Pt to {std::clamp (p.x, 0.f, (float)all.w), std::clamp (p.y, 0.f, (float)all.h)}; if (std::hypot (to.x - loop.back ().x, to.y - loop.back ().y) >= 1.5f || loop.size () < 2) loop.push_back (to); float l = 1e9f, t = 1e9f, r = 0, d = 0; for (const auto& q : loop) { l = std::min (l, q.x); r = std::max (r, q.x); t = std::min (t, q.y); d = std::max (d, q.y); }
				const Box b = Box {(int)std::floor (l), (int)std::floor (t), std::max (1, (int)std::ceil (r) - (int)std::floor (l)), std::max (1, (int)std::ceil (d) - (int)std::floor (t))}.cut (all); if (b.w < 1 || b.h < 1) { loop.clear (); return; } for (auto& q : loop) q = {(q.x - (float)b.x) / (float)b.w, (q.y - (float)b.y) / (float)b.h}; const Tool keep = look.tool; begin (b, L"Area"); look.tool = keep; return;
			}
			if (shift ()) square ((float)(int)px, (float)(int)py, ex, ey, 0, 0, (float)all.w, (float)all.h);
			const Box b = Box::between ((int)px, (int)py, (int)ex, (int)ey).cut (all); if (b.w < 1 || b.h < 1) return;
			const Tool keep = look.tool; begin (b, L"Area"); look.tool = keep; drag = Drag::area; return;
		}
		case Drag::sel: sel.x = std::clamp (was.x + (int)(p.x - px), 0, all.w - was.w); sel.y = std::clamp (was.y + (int)(p.y - py), 0, all.h - was.h); return;
		case Drag::grip:
		{
			int a = was.x, b = was.y, c = was.right (), d = was.bottom (); const int x = std::clamp ((int)std::lround (p.x), 0, all.w), y = std::clamp ((int)std::lround (p.y), 0, all.h);
			if (shift () && gh && gv) { float ex = (float)x, ey = (float)y; const float ox = (float)(gh < 0 ? c : a), oy = (float)(gv < 0 ? d : b); square (ox, oy, ex, ey, 0, 0, (float)all.w, (float)all.h); const Box n = Box::between ((int)ox, (int)oy, (int)std::lround (ex), (int)std::lround (ey)); if (n.w && n.h) sel = n; return; }
			if (gh < 0) a = x;
			if (gh > 0) c = x;
			if (gv < 0) b = y;
			if (gv > 0) d = y;
			const Box n = Box::between (a, b, c, d); if (n.w && n.h) sel = n;
			return;
		}
		case Drag::shape: list[(size_t)picked].shift (p.x - px, p.y - py); px = p.x; py = p.y; return;
		case Drag::ink:
		{
			Shape& m = *making; const bool shift = this->shift (); Pt q = p; const Pt a = m.a ();
			if (m.t == Tool::pen || m.t == Tool::mark || m.t == Tool::erase)
			{
				if (m.t == Tool::mark && !shift && look.follow && markWords ({px, py}, q)) return;
				if (m.t == Tool::mark && m.alt) { m.alt = false; m.pts = {{px, py}}; }
				if (m.t == Tool::mark && !shift) { const Pt a {px, py}; m.pts = {a, std::abs (q.x - a.x) >= std::abs (q.y - a.y) ? Pt {q.x, a.y} : Pt {a.x, q.y}}; return; }
				if (m.t != Tool::mark && shift) { m.pts = {a, q}; if (!m.fast.empty ()) m.fast = {1, 1}; return; }
				if (std::hypot (q.x - m.b ().x, q.y - m.b ().y) >= 1.5f / k)
				{
					if (!m.fast.empty ()) // quick is thin, slow is thick, and it never jumps
					{
						const double t = clockNow (); const float pace = std::hypot (q.x - m.b ().x, q.y - m.b ().y) * k / s / std::max (0.5f, (float)((t - penAt) * 1000)), want = std::clamp (1.5f - 0.62f * std::sqrt (pace), 0.28f, 1.45f); penAt = t; penFast += (want - penFast) * 0.22f; m.fast.push_back (penFast);
					}
					m.pts.push_back (q);
				}
				return;
			}
			if (shift)
			{
				const float dx = q.x - a.x, dy = q.y - a.y;
				if (m.t == Tool::line || m.t == Tool::arrow || m.t == Tool::ruler) { const float l = std::hypot (dx, dy), t = std::round (std::atan2 (dy, dx) / 0.785398f) * 0.785398f; q = {a.x + l * std::cos (t), a.y + l * std::sin (t)}; }
				else { const float l = std::max (std::abs (dx), std::abs (dy)); q = {a.x + std::copysign (l, dx), a.y + std::copysign (l, dy)}; }
			}
			m.pts = {a, q}; return;
		}
	}
}
void Overlay::up ()
{
	const Drag d = drag; drag = Drag::none;
	if (d == Drag::area && phase == Phase::pick) { const bool win = !whole && shot.desk.windowAt ((int)mx, (int)my); begin (snap (), win ? L"Window" : L"Screen"); }
	else if (d == Drag::area || d == Drag::grip || d == Drag::sel) { if (handing ()) handOver (); else ask (quick ? justText : look.tool == Tool::mark && look.follow ? toMark : codesOnly); }
	else if (d == Drag::word) copyWords ();
	else if (d == Drag::ink && making) { const auto r = making->bounds (); const bool big = making->wordy () || making->t == Tool::pen || making->t == Tool::erase || std::hypot (making->b ().x - making->a ().x, making->b ().y - making->a ().y) > (making->t == Tool::zoom ? 20 * s : 4) || (r.right - r.left > 40 * s && making->pts.size () > 2); if (big) { remember (); list.push_back (*making); } making.reset (); }
	else if (d == Drag::shape && !back.empty () && back.back ().size () == list.size () && back.back ()[(size_t)picked].a ().x == list[(size_t)picked].a ().x && back.back ()[(size_t)picked].a ().y == list[(size_t)picked].a ().y) back.pop_back (); // (only clicked)
}
void Overlay::wheel (int by)
{
	if (pop != Pop::none) { scrollPop (-by); return; }
	if (tall && phase == Phase::edit && GetKeyState (VK_CONTROL) >= 0) { pan ((float)by * 110 * s); return; }
	if (phase == Phase::pick) { if (purpose == For::colour) return; const Window* w = shot.desk.windowAt ((int)mx, (int)my); int n = 0; if (w) { std::vector<Box> v; for (const auto& p : w->parts) if (p.has ((int)mx, (int)my) && std::find (v.begin (), v.end (), p) == v.end ()) { v.push_back (p); n++; } } depth = std::clamp (depth - by, 0, n); }
	else if (phase == Phase::set || quick || words) return;
	else if (Shape* n = making ? making.get () : chosen (); (n && n->t == Tool::zoom) || (!n && look.tool == Tool::zoom)) { look.zoom = std::clamp ((n ? n->zoom : look.zoom) + (float)by * 0.5f, 1.5f, 8.f); if (n) n->zoom = look.zoom; }
	else if (const Shape* n = chosen (); infoOf (n ? n->t : look.tool).sized) { if (n && n->t == Tool::sticker && shift ()) { const float q = (float)by * 0.0873f; chosen ()->turn += q; } else { const float v = sizeNow (); sizeTo (std::round (v + (float)by * std::max (1.f, std::round (v * 0.08f))), false); } }
	redraw ();
}
void Overlay::type (wchar_t c)
{
	if (phase == Phase::set) { typeSet (c); return; }
	if (typingSize) { if (c == L'\b') { if (!sizeText.empty ()) sizeText.pop_back (); } else if (c == L',' || c == L'.') { if (sizeText.find (L'.') == std::wstring::npos) sizeText += L'.'; } else if (c >= L'0' && c <= L'9' && sizeText.size () < 6) sizeText += c; redraw (); return; }
	if (pop == Pop::fonts) { if (c == L'\b') { if (!sought.empty ()) sought.pop_back (); } else if (c >= 32 && c != 127 && sought.size () < 30) sought += c; popAt = 0; redraw (); return; }
	if (mixing || typing < 0) return;
	auto& t = list[(size_t)typing].text;
	if (c == L'\b') { if (caret) t.erase (--caret, 1); }
	else if (c == L'\r') t.insert (caret++, 1, L'\n');
	else if (c >= 32 && c != 127) t.insert (caret++, 1, c);
	redraw ();
}
bool Overlay::key (UINT v, bool ctrl, bool shift)
{
	note.clear (); redraw ();
	if (phase == Phase::set) return keySet (v, ctrl);
	if (quick && phase == Phase::edit) { if (v == VK_ESCAPE) close (); return true; }
	if (words)
	{
		if (v == VK_ESCAPE || v == 'W') setWords (false);
		else if (v == VK_RETURN || (ctrl && v == 'C')) copyWords ();
		else if (ctrl && v == 'A' && !got.words.empty ()) { wordA = 0; wordB = (int)got.words.size () - 1; }
		return true;
	}
	if (typingSize) { if (v == VK_RETURN || v == VK_TAB) sizeDone (true); else if (v == VK_ESCAPE) sizeDone (false); else if (v == VK_UP || v == VK_DOWN) { const float now = (float)_wtof (sizeText.c_str ()) + (v == VK_UP ? 1.f : -1.f) * (shift ? 10.f : 1.f); sizeDone (false); sizeTo (now, true); sizeText = std::to_wstring ((int)std::lround (sizeNow ())); typingSize = true; } return true; }
	if (pop != Pop::none)
	{
		if (v == VK_ESCAPE) pop = Pop::none; else if (v == VK_UP || v == VK_DOWN) scrollPop (v == VK_UP ? -1 : 1); else if (v == VK_PRIOR || v == VK_NEXT) scrollPop (v == VK_PRIOR ? -8 : 8);
		else if (v == VK_RETURN && pop == Pop::fonts) { const auto f = fontsNow (); if (!f.empty ()) { look.font = f[0] == L"Space Mono" ? L"" : f[0]; if (Shape* n = chosen (); n && n->t == Tool::text) { if (typing < 0) remember (); chosen ()->font = look.font; } } pop = Pop::none; }
		return true;
	}
	if (mixing) // typing a colour code
	{
		const auto take = [&] { if (hex.size () != 6) return; const uint32_t c = (uint32_t)wcstoul (hex.c_str (), nullptr, 16); toHsv (c, hue, sat, val); colourIn (c, false); };
		if (v == VK_ESCAPE && dropping) dropping = false;
		else if (v == VK_ESCAPE || v == VK_RETURN) mix (false);
		else if (v == VK_BACK) { if (!hex.empty ()) hex.pop_back (); }
		else if (ctrl && v == 'V') { if (hwnd && OpenClipboard (hwnd)) { if (const HANDLE h = GetClipboardData (CF_UNICODETEXT)) if (const auto* c = (const wchar_t*)GlobalLock (h)) { std::wstring in; for (; *c && in.size () < 6; c++) if (iswxdigit (*c)) in += (wchar_t)towupper (*c); GlobalUnlock (h); if (in.size () == 6) { hex = in; take (); } } CloseClipboard (); } }
		else if (!ctrl && ((v >= '0' && v <= '9') || (v >= 'A' && v <= 'F') || (v >= VK_NUMPAD0 && v <= VK_NUMPAD9))) { if (hex.size () >= 6) hex.clear (); hex += (wchar_t)(v >= VK_NUMPAD0 && v <= VK_NUMPAD9 ? v - VK_NUMPAD0 + '0' : v); take (); }
		return true;
	}
	if (typing >= 0 && !(ctrl && (v == 'S' || v == 'Z' || v == 'Y')) && v != VK_F3)
	{
		auto& t = list[(size_t)typing].text;
		switch (v)
		{
			case VK_ESCAPE: endTyping (); return true;
			case VK_RETURN: if (ctrl) finish (Then::copy); return true;
			case VK_LEFT: if (caret) caret--; return true;
			case VK_RIGHT: caret = std::min (caret + 1, t.size ()); return true;
			case VK_HOME: while (caret && t[caret - 1] != L'\n') caret--; return true;
			case VK_END: while (caret < t.size () && t[caret] != L'\n') caret++; return true;
			case VK_DELETE: if (caret < t.size ()) t.erase (caret, 1); return true;
			case 'V':
				if (ctrl && hwnd && OpenClipboard (hwnd)) { if (const HANDLE h = GetClipboardData (CF_UNICODETEXT)) if (const auto* c = (const wchar_t*)GlobalLock (h)) { std::wstring in = c; GlobalUnlock (h); std::erase (in, L'\r'); if (in.size () > 5000) in.resize (5000); t.insert (caret, in); caret += in.size (); } CloseClipboard (); }
				return ctrl;
			case 'C': if (ctrl) finish (Then::copy); return ctrl;
			default: return false;
		}
	}
	if (phase == Phase::pick)
	{
		const int by = shift ? 10 : 1; const auto nudge = [&] (int x, int y) { POINT p; if (hwnd && GetCursorPos (&p)) SetCursorPos (p.x + x * by, p.y + y * by); else { mx += (float)(x * by); my += (float)(y * by); } };
		switch (v)
		{
			case VK_ESCAPE: close (); return true;
			case VK_LEFT: nudge (-1, 0); return true;
			case VK_RIGHT: nudge (1, 0); return true;
			case VK_UP: nudge (0, -1); return true;
			case VK_DOWN: nudge (0, 1); return true;
			case 'C': { const int x = std::clamp ((int)mx, 0, view.w - 1), y = std::clamp ((int)my, 0, view.h - 1); if (purpose == For::colour) { takeColour (shot.desk.image->at (x, y)); return true; } const auto t = hexOf (shot.desk.image->at (x, y)); note = t + L" copied"; if (out.copyText) out.copyText (t); return true; }
			case VK_RETURN: case VK_SPACE: if (purpose == For::colour) return key ('C', false, shift); begin (snap (), !whole && shot.desk.windowAt ((int)mx, (int)my) ? L"Window" : L"Screen"); return true;
			case 'A': if (ctrl) begin ({0, 0, view.w, view.h}, L"Screen"); return true;
			default: return false;
		}
	}
	if (ctrl)
	{
		switch (v)
		{
			case 'C': finish (Then::copy); return true;
			case 'S': finish (Then::save); return true;
			case 'Z': if (shift) redo (); else undo (); return true;
			case 'Y': redo (); return true;
			case 'A': if (!still) sel = {0, 0, view.w, view.h}; return true;
			default: return false;
		}
	}
	const int by = shift ? 10 : 1; const auto nudge = [&] (int x, int y) { if (picked >= 0 && look.tool == Tool::move) { remember (); list[(size_t)picked].shift ((float)(x * by), (float)(y * by)); } else if (tall) pan ((float)(-y * 60) * s); else if (!still) { sel.x = std::clamp (sel.x + x * by, 0, view.w - sel.w); sel.y = std::clamp (sel.y + y * by, 0, view.h - sel.h); } };
	switch (v)
	{
		case VK_ESCAPE: close (); return true;
		case VK_RETURN: finish (Then::copy); return true;
		case VK_F3: finish (Then::pin); return true;
		case VK_LEFT: nudge (-1, 0); return true;
		case VK_RIGHT: nudge (1, 0); return true;
		case VK_UP: nudge (0, -1); return true;
		case VK_DOWN: nudge (0, 1); return true;
		case VK_DELETE: case VK_BACK: if (picked >= 0 && picked < (int)list.size ()) { remember (); list.erase (list.begin () + picked); picked = -1; } return true;
		case VK_PRIOR: case VK_NEXT: pan ((float)screenBox ().h * (v == VK_PRIOR ? 0.7f : -0.7f)); return true;
		case VK_HOME: case VK_END: pan (v == VK_HOME ? 1e6f : -1e6f); return true;
		case 'W': setWords (true); return true;
		case 'I': ask (toHide); return true;
		case 'G': setOff (true); return true;
		default: for (const auto& t : TOOLS) if ((UINT)t.key == v) { look.tool = t.t; picked = -1; if (t.t == Tool::mark && look.follow && marks.empty ()) ask (toMark); return true; } return false;
	}
}

bool Overlay::button (Canvas& c, D2D1_RECT_F r, const wchar_t* icon, bool on, bool live, std::function<void ()> go, std::wstring t)
{
	const bool here = over (r) && drag == Drag::none; if (on) c.picked (r, s); else if (here && live) c.fill (r, colour::hover);
	c.icon (icon, r, 19 * s, live || on ? colour::text : 0x6A6A66);
	if (here) { tip = t; tipAt = r; }
	hit (r, std::move (go), std::move (t));
	return here;
}
void Overlay::magnifier (Canvas& c)
{
	const Image& i = *shot.desk.image; const Pt here = at (); const int x = std::clamp ((int)here.x, 0, i.w - 1), y = std::clamp ((int)here.y, 0, i.h - 1), n = 19; const float z = std::round ((purpose == For::colour ? 11.f : 8.f) * s), side = z * n, foot = 32 * s;
	const Box m = screenBox (); float l = mx + 22 * s, t = my + 22 * s;
	if (l + side + 2 > (float)m.right ()) l = mx - 22 * s - side;
	if (t + side + foot + 2 > (float)m.bottom ()) t = my - 22 * s - side - foot;
	l = std::round (l); t = std::round (t);
	c.fill (rect (l - 1, t - 1, side + 2, side + foot + 2), colour::bg);
	if (shown) { const auto to = rect (l, t, side, side); D2D1_RECT_F from = rect ((float)(x - n / 2), (float)(y - n / 2), (float)n, (float)n); const D2D1_RECT_F ok {std::max (0.f, from.left), std::max (0.f, from.top), std::min ((float)i.w, from.right), std::min ((float)i.h, from.bottom)}; const D2D1_RECT_F at {to.left + (ok.left - from.left) * z, to.top + (ok.top - from.top) * z, to.right - (from.right - ok.right) * z, to.bottom - (from.bottom - ok.bottom) * z}; c.rt->DrawBitmap (shown.p, &at, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, &ok); }
	for (int j = 1; j < n; j++) { c.fill (rect (l + (float)j * z, t, 1, side), 0, 0.22f); c.fill (rect (l, t + (float)j * z, side, 1), 0, 0.22f); }
	c.frame (rect (l + (float)(n / 2) * z - s, t + (float)(n / 2) * z - s, z + 1 + 2 * s, z + 1 + 2 * s), colour::text, 2 * s); c.frame (rect (l + (float)(n / 2) * z - 2 * s, t + (float)(n / 2) * z - 2 * s, z + 1 + 4 * s, z + 1 + 4 * s), colour::ink, std::max (1.f, std::floor (s)));
	c.frame (rect (l - 1, t - 1, side + 2, side + foot + 2), colour::strong); c.fill (rect (l, t + side, side, 1), colour::line);
	const uint32_t p = i.at (x, y); const auto sw = rect (l + 8 * s, t + side + 9 * s, 14 * s, 14 * s); c.fill (sw, p & 0xFFFFFF); c.frame (sw, colour::strong);
	const auto line = rect (l + 29 * s, t + side, side - 37 * s, foot); c.text (note.empty () ? purpose == For::colour ? colourText (p, look.format) : hexOf (p) : note, line, 12 * s, colour::text, true);
	if (note.empty ()) c.text (dropping || purpose == For::colour ? L"Click" : L"C copy", line, 12 * s, colour::muted, false, Side::right);
}
void Overlay::paintPick (Canvas& c)
{
	const bool taking = purpose == For::colour; std::wstring name; const Box b = snap (&name); const auto r = rect (b); const float W = (float)view.w, H = (float)view.h;
	if (!taking) { c.fill ({0, 0, W, r.top}, 0x060809, 0.58f); c.fill ({0, r.bottom, W, H}, 0x060809, 0.58f); c.fill ({0, r.top, r.left, r.bottom}, 0x060809, 0.58f); c.fill ({r.right, r.top, W, r.bottom}, 0x060809, 0.58f); c.frame (r, colour::text, 2 * s); }
	const Box m = screenBox (); const float bar = 42 * s;
	struct Mode { const wchar_t* name; std::function<void ()> go; const wchar_t* tip; bool on; };
	std::vector<Mode> modes; const auto pick = [&] (const wchar_t* n, For f, const wchar_t* t) { modes.push_back ({n, [this, f] { want (purpose == f ? For::shot : f); whole = false; note.clear (); redraw (); }, t, purpose == f && !whole}); };
	if (purpose != For::part) pick (L"Area", For::shot, L"Drag a box, or click a window");
	modes.push_back ({L"Screen", [this] { whole = true; begin (screenBox (), L"Screen"); redraw (); }, L"All of this screen", false}); if (last.w > 0) modes.push_back ({L"Last area", [this] { begin (last, L"Area"); redraw (); }, L"The same box as last time", false});
	if (purpose != For::part) { pick (L"Record", For::record, L"A video or GIF of an area"); pick (L"Scroll", For::scroll, L"A long page, joined while you scroll"); pick (L"Text", For::text, L"Only copies the words"); pick (L"Colour", For::colour, L"Take colours from the screen"); modes.push_back ({L"Timer", [this] { const auto go = out.timer; close (); if (go) go (); }, L"Again in 3 seconds", false}); }
	const std::wstring hint = !asks.empty () ? asks : quick ? L"Drag a box over the words" : purpose == For::scroll ? L"Drag a box over what scrolls, or click its window" : taking ? L"Click any colour" : purpose == For::record ? L"Drag a box over what to record, or click a window" : L"Drag a box, or click a window"; float total = 0; std::vector<float> w; for (const auto& o : modes) { w.push_back (c.width (o.name, 12 * s, true) + 32 * s); total += w.back (); }
	total += c.width (hint, 12 * s) + 32 * s; float x = std::round ((float)m.x + ((float)m.w - total) / 2); const float y = (float)m.y + 22 * s; const auto all = rect (x, y, std::round (total), bar);
	const bool forShapes = purpose == For::shot && !quick; const float sw = std::round (38 * s) * (float)(int)Cut::count, sh = std::round (36 * s); const bool onBar = over (all) || (forShapes && over (rect (std::round (all.left + (all.right - all.left - sw) / 2), all.bottom, sw, sh + 8 * s)));
	if (!onBar && mx >= 0 && !taking)
	{
		c.fill (rect (mx, (float)m.y, 1, (float)m.h), 0xFFFFFF, 0.45f); c.fill (rect ((float)m.x, my, (float)m.w, 1), 0xFFFFFF, 0.45f);
		const std::wstring t = drag == Drag::area ? L"" : name + L" \u00B7 " + sizeOf (b);
		if (!t.empty ()) { const float tw = c.width (t, 12 * s, true) + 18 * s, th = 26 * s; const float ty = r.top - th < (float)m.y ? r.top + 2 * s : r.top - th; const auto q = rect (std::min (r.left, (float)m.right () - tw), ty, tw, th); c.fill (q, colour::text); c.text (t, q, 12 * s, colour::ink, true, Side::middle); }
	}
	c.fill (all, colour::bg);
	for (size_t i = 0; i < modes.size (); i++) { const auto q = rect (x, y, w[i], bar); if (modes[i].on) c.picked (q, s); else if (over (q)) c.fill (q, colour::hover); c.text (modes[i].name, q, 12 * s, modes[i].on ? colour::text : colour::muted, true, Side::middle); x += w[i]; c.fill (rect (x - 1, y, 1, bar), colour::line); hit (q, modes[i].go, modes[i].tip); }
	const auto rest = rect (x, y, all.right - x, bar); c.text (hint, rest, 12 * s, colour::muted, false, Side::middle); hit (rest, nullptr);
	c.frame (all, colour::strong); if (taking) { colours (c, onBar); return; }
	if (forShapes) { const auto q = rect (std::round (all.left + (all.right - all.left - sw) / 2), all.bottom + 8 * s, sw, sh); c.fill (q, colour::bg); hit (q, nullptr); shapes (c, q.left, q.top, sw / (float)(int)Cut::count, sh); c.frame (q, colour::strong); }
	if (look.magnifier && !onBar && mx >= 0) magnifier (c);
}
void Overlay::colours (Canvas& c, bool on) // taking colours: nothing is dimmed, so they're all as they are
{
	const Box m = screenBox (); const float pad = 14 * s, cell = std::round (26 * s), w = cell * 12 + pad * 2, h = std::round (194 * s); const auto all = rect (std::round ((float)m.x + ((float)m.w - w) / 2), std::round ((float)m.bottom () - h - 24 * s), w, h); const float x = all.left + pad; on = on || over (all);
	c.fill (all, colour::bg); hit (all, nullptr); float y = all.top;
	c.text (L"Colours", rect (x, y, w, 40 * s), 13 * s, colour::text, true); c.text (several ? std::to_wstring (several) + L" taken, let go of Shift to finish" : L"Hold Shift to take several", rect (x, y, w - pad * 2, 40 * s), 12 * s, colour::muted, false, Side::right); y += 40 * s;
	static const wchar_t* const names[] = {L"HEX", L"RGB", L"HSL"}; const float third = std::round ((w - pad * 2) / 3), b = std::round (30 * s);
	for (int i = 0; i < 3; i++) { const auto q = rect (x + third * (float)i, y, i == 2 ? w - pad * 2 - third * 2 : third, b); if (look.format == i) c.picked (q, s); else if (over (q)) c.fill (q, colour::hover); c.frame (q, colour::line); c.text (names[i], q, 12 * s, look.format == i ? colour::text : colour::muted, true, Side::middle); hit (q, [this, i] { look.format = i; redraw (); }); }
	y += b + 12 * s;
	const auto row = [&] (const std::vector<uint32_t>& v, const wchar_t* name) { c.text (name, rect (x, y, w, 18 * s), 11 * s, colour::muted); y += 20 * s; const float wide_ = (w - pad * 2) / 12; for (size_t i = 0; i < v.size () && i < 12; i++) { const auto q = rect (std::round (x + wide_ * (float)i), y, std::round (wide_ - 2 * s), cell - 2 * s); c.fill (q, v[i]); c.frame (q, over (q) ? colour::white : colour::strong, over (q) ? 2 * s : 1); if (over (q)) { tip = colourText (v[i], look.format); tipAt = q; } hit (q, [this, k2 = v[i]] { takeColour (k2); }); } y += cell + 6 * s; };
	if (look.taken.empty ()) { c.text (L"Click anywhere to take a colour.", rect (x, y + 14 * s, w - pad * 2, 22 * s), 12 * s, colour::muted, false, Side::middle); c.text (L"The last 12 stay here.", rect (x, y + 36 * s, w - pad * 2, 22 * s), 12 * s, colour::muted, false, Side::middle); }
	else { row (look.taken, L"The last ones"); float hh = 0, ss = 0, vv = 0; toHsv (look.taken[0], hh, ss, vv); std::vector<uint32_t> v; for (int i = 0; i < 12; i++) { const float t = (float)i / 11; const uint32_t f = look.taken[0]; const auto mixd = [&] (int at) { const float a = (float)((f >> at) & 255); return (uint32_t)std::lround (t < 0.5f ? a * (0.16f + t * 1.68f) : a + (255 - a) * (t - 0.5f) * 1.7f) << at; }; v.push_back (mixd (16) | mixd (8) | mixd (0)); } row (v, L"Shades of the newest"); }
	c.frame (all, colour::strong);
	if (!on && mx >= 0) magnifier (c);
}
void Overlay::remake (Canvas& c) // the picture under the ink, when something has changed it
{
	std::vector<Shape> all = list; if (making && making->alters () && making->t != Tool::erase) all.push_back (*making);
	std::string from; const auto add = [&] (const auto& v) { from.append ((const char*)&v, sizeof v); }; add (sel.x); add (sel.y); add (sel.w); add (sel.h); anyAltered = false;
	for (const auto& n : all) if (n.alters ()) { anyAltered = true; add (n.t); add (n.alt); add (n.size); add (n.k); for (const auto& p : n.pts) { add (p.x); add (p.y); } }
	if (!anyAltered) { base = {}; plain = {}; madeFrom.clear (); return; }
	if (from == madeFrom && base) return;
	const Altered o = altered (*shot.desk.image, sel, all, *hidden); base = c.bitmap (o.image); plain = o.lit ? c.bitmap (o.plain) : base; baseAt = sel; madeFrom = std::move (from);
}
void Overlay::paintEdit (Canvas& c)
{
	const auto r = onScreen (sel); const float W = still ? (float)screenBox ().w : (float)view.w, H = still ? (float)screenBox ().h : (float)view.h; const float dim = still ? 0.f : 0.58f;
	if (dim > 0) { c.fill ({0, 0, W, r.top}, 0x060809, dim); c.fill ({0, r.bottom, W, H}, 0x060809, dim); c.fill ({0, r.top, r.left, r.bottom}, 0x060809, dim); c.fill ({r.right, r.top, W, r.bottom}, 0x060809, dim); }
	remake (c); if (anyAltered && base) c.rt->DrawBitmap (base.p, &r, 1, k == 1 ? D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
	c.rt->PushAxisAlignedClip (&r, D2D1_ANTIALIAS_MODE_ALIASED);
	D2D1_MATRIX_3X2_F m {k, 0, 0, k, (float)view.x, (float)view.y}; const D2D1_MATRIX_3X2_F one {1, 0, 0, 1, 0, 0}; c.rt->SetTransform (&m);
	const Under under = anyAltered && plain ? Under {plain.p, {(float)sel.x, (float)sel.y}, sel} : Under {shown.p, {}, sel};
	for (size_t i = 0; i < list.size (); i++) if (list[i].t != Tool::erase) draw (c, list[i], under, (int)i == typing ? (int)caret : -1);
	if (making) draw (c, *making, under);
	if (const Shape* n = chosen ())
	{
		const auto h = n->handles (); const float g = 4 * s / k;
		if (n->t == Tool::sticker && h.size () == 2) { const Pt z = stickerSize (*n), q {n->a ().x + std::sin (n->turn) * z.y / 2, n->a ().y - std::cos (n->turn) * z.y / 2}; c.rt->DrawLine ({q.x, q.y}, {h[1].x, h[1].y}, c.brush (colour::white, 0.9f).p, 1.5f * s / k); }
		if (n->t == Tool::cut) {} else if (h.empty () || typing >= 0) { const auto q = n->bounds (); c.frame ({q.left - g, q.top - g, q.right + g, q.bottom + g}, colour::white, 1 / k, 0.8f); }
		else for (const Pt& p : h) { const D2D1_ELLIPSE e {{p.x, p.y}, 5.5f * s / k, 5.5f * s / k}; c.rt->FillEllipse (&e, c.brush (colour::white).p); c.rt->DrawEllipse (&e, c.brush (colour::text).p, 2 * s / k); }
	}
	c.rt->SetTransform (&one); if (words) paintWords (c);
	const auto line = shot.cut != Cut::box ? cutPath (shot.cut, shot.path, r) : Com<ID2D1PathGeometry> (); if (line) if (const auto g = cutPath (shot.cut, shot.path, r, true)) c.rt->FillGeometry (g.p, c.brush (0x060809, still ? 0.86f : 0.58f).p);
	c.rt->PopAxisAlignedClip (); if (line) c.rt->DrawGeometry (line.p, c.brush (colour::text).p, 1.5f * s, ends (true).p);
	if (line) { const float d = 5 * s; for (float x = r.left; x < r.right; x += d * 2) for (const float y : {r.top - 1, r.bottom}) c.fill (rect (x, y, std::min (d, r.right - x), 1), colour::text, 0.7f); for (float y = r.top; y < r.bottom; y += d * 2) for (const float x : {r.left - 1, r.right}) c.fill (rect (x, y, 1, std::min (d, r.bottom - y)), colour::text, 0.7f); }
	else c.frame ({r.left - 1, r.top - 1, r.right + 1, r.bottom + 1}, colour::text, std::max (1.f, std::floor (s)));
	const Box sb = screenBox (); const auto label = [&] (const std::wstring& t) { const float tw = std::round (c.width (t, 12 * s, true) + 18 * s), th = 26 * s; const auto q = rect (std::round (r.left), std::round (r.top - th - 6 * s < (float)sb.y ? std::max (r.top, (float)sb.y) + 10 * s : r.top - th - 6 * s), tw, th); c.fill (q, colour::bg); c.frame (q, colour::strong); c.text (t, q, 12 * s, colour::text, true, Side::middle); return q; };
	if (quick || handing ()) { label (waiting ? L"Reading\u2026" : sizeOf (sel)); return; }
	if (!still && !words) for (int h = -1; h <= 1; h++) for (int v = -1; v <= 1; v++) if (h || v) { const float g = std::round (11 * s), x = std::round (r.left + (r.right - r.left) * (float)(h + 1) / 2 - g / 2), y = std::round (r.top + (r.bottom - r.top) * (float)(v + 1) / 2 - g / 2); c.fill (rect (x, y, g, g), colour::white); c.frame (rect (x, y, g, g), colour::text, 2 * s); }
	const auto q = label (sizeOf (finishedSize (sel, list)));
	if (dropping) { magnifier (c); return; }
	if (drag == Drag::none || drag == Drag::ink || drag == Drag::shape || drag == Drag::shade || drag == Drag::hue || drag == Drag::handle || drag == Drag::word || drag == Drag::size || drag == Drag::bar) { codeTag (c, q.right + 6 * s, q.top); if (words) wordBar (c); else { toolbar (c); popup (c); } }
}
D2D1_RECT_F barPlace (const Box& m, const D2D1_RECT_F& r, float w, float h, float s) // under the box, over it, or inside
{
	float y = r.bottom + 14 * s; if (y + h > (float)m.bottom () - 6 * s) y = r.top - 14 * s - h - 32 * s >= (float)m.y ? r.top - 40 * s - h : std::min (r.bottom, (float)m.bottom ()) - h - 52 * s;
	return rect (std::round (std::clamp ((r.left + r.right - w) / 2, (float)m.x + 12 * s, std::max ((float)m.x + 12 * s, (float)m.right () - w - 12 * s))), std::round (std::max (y, (float)m.y + 8 * s)), w, h);
}
void Overlay::toolbar (Canvas& c)
{
	const Box m = screenBox (); const auto r = onScreen (sel); const float b = std::round (40 * s), row = std::round (42 * s), h = row * 2 + 1, extra = std::round (40 * s), w = b * 13 + std::round (78 * s); auto all = barPlace (m, r, w, h + extra, s); const bool over_ = all.bottom <= r.top; // (the options go on the side that's away from the shot)
	if (over_) all.top += extra; else all.bottom -= extra; const float x = all.left, y = all.top; const auto more = rect (x, over_ ? y - extra + 1 : all.bottom - 1, w, extra);
	c.fill (all, colour::bg); hit (all, nullptr);
	struct Do { const wchar_t *icon, *tip; bool live, on; std::function<void ()> go; }; int n = 0;
	const auto put = [&] (const Do& d) { const int i = n % 13, down_ = n / 13; const auto q = rect (x + b * (float)i, y + (row + 1) * (float)down_, b, row); button (c, q, d.icon, d.on, d.live, d.go, d.tip); n++; };
	const auto tool = [&] (size_t i) { const ToolInfo& t = TOOLS[i]; const std::wstring name = std::wstring (t.name) + L" (" + t.key + L")" + (*t.hint ? L" \u00B7 " + std::wstring (t.hint) : L""); put ({t.icon, name.c_str (), true, look.tool == t.t, [this, t] { endTyping (); if (mixing) mix (false); if (typingSize) sizeDone (true); pop = Pop::none; look.tool = t.t; picked = -1; if (t.t == Tool::mark && look.follow && marks.empty ()) ask (toMark); if (t.t == Tool::sticker) popUp (Pop::stickers); redraw (); }}); };
	for (size_t i = 0; i < 11; i++) tool (i);
	put ({L"M8 5L4 9l4 4M4 9h10C16.76 9 19 11.24 19 14C19 16.76 16.76 19 14 19H9", L"Undo (Ctrl+Z)", !back.empty (), false, [this] { undo (); }});
	put ({L"M16 5l4 4l-4 4M20 9H10C7.24 9 5 11.24 5 14C5 16.76 7.24 19 10 19h5", L"Redo (Ctrl+Y)", !forth.empty (), false, [this] { redo (); }});
	for (size_t i = 11; i < 17; i++) tool (i);
	put ({L"M4 8V4h4M16 4h4v4M20 16v4h-4M8 20H4v-4M8 9h8M8 12.5h8M8 16h5", L"Copy text (W) \u00B7 Pick words out of the picture", true, false, [this] { setWords (true); }});
	put ({L"M6 11h12v9H6zM8.5 11V8C8.5 6 10 4.5 12 4.5C14 4.5 15.5 6 15.5 8v3M12 14.5v2", L"Hide private details (I) \u00B7 Finds e-mails, phone and card numbers", true, waiting, [this] { ask (toHide); }});
	put ({L"M4 4h16v16H4zM8 8h8v8H8z", L"Backdrop (G) \u00B7 Padding, corners, a shadow and something behind it", true, false, [this] { setOff (true); }});
	put ({L"M9 3h6l-1 7l4 4H6l4-4zM12 14v7", L"Pin on top (F3)", true, false, [this] { finish (Then::pin); }});
	put ({L"M4 4h13l3 3v13H4zM8 4v5h7V4M8 20v-7h8v7", L"Save (Ctrl+S)", true, false, [this] { finish (Then::save); }});
	put ({L"M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5", L"Choose again (right-click)", !still, false, [this] { if (!still) again (); }});
	put ({L"M6 6l12 12M18 6L6 18", L"Close (Esc)", true, false, [this] { close (); }});
	for (const int i : {1, 7, 11}) c.fill (rect (x + b * (float)i, y, 1, row), colour::line); // groups
	for (const int i : {3, 6, 9}) c.fill (rect (x + b * (float)i, y + row + 1, 1, row), colour::line);
	c.fill (rect (x, y + row, b * 13, 1), colour::line);
	const auto go = rect (x + b * 13, y, w - b * 13, h); c.block (go, s, over (go)); c.text (L"Copy", solid (go, s), 13 * s, colour::ink, true, Side::middle); hit (go, [this] { finish (Then::copy); }); if (over (go)) { tip = look.drop.always && !still ? L"Copy (Enter) \u00B7 On its backdrop" : L"Copy (Enter)"; tipAt = go; }
	c.frame (all, colour::strong); options (c, more);

	// Colours stand beside the box: on its left, else its right, else just inside it. Clear of the tools either way.
	const Shape* mine = chosen (); const ToolInfo& t = infoOf (mine ? mine->t : look.tool); if (!t.coloured) { mixing = false; return; } // (something you've drawn and clicked can still be changed)
	const uint32_t rgbNow = mine ? mine->c : look.c;
	const float cell = 30 * s, sw = std::round (22 * s), pad = 5 * s, cw = std::round (cell * 2 + pad * 2), away = 14 * s; const size_t rows = std::size (COLOURS) / 2, own = 1 + look.own.size (), ownRows = (own + 1) / 2;
	const float len = std::round (pad * 2 + cell * (float)(rows + ownRows) + pad * 2 + 1);
	const bool onLeft = r.left - away - cw >= (float)m.x + 6 * s, onRight = !onLeft && r.right + away + cw <= (float)m.right () - 6 * s;
	const float cx = std::round (onLeft ? r.left - away - cw : onRight ? r.right + away : std::max (r.left, (float)m.x) + away); float cy = r.top + (onLeft || onRight ? 0 : 42 * s);
	const float lo = (float)m.y + 8 * s, hi = (float)m.bottom () - 8 * s - len; cy = std::clamp (cy, lo, std::max (lo, hi));
	const float barTop = std::min (y, more.top), barEnd = std::max (all.bottom, more.bottom); if (cx < x + w + pad && cx + cw > x - pad && cy < barEnd + pad && cy + len > barTop - pad) { const float over_ = barTop - pad - len, under_ = barEnd + pad; cy = over_ >= lo ? over_ : under_ <= hi ? under_ : cy; }
	cy = std::round (cy); const auto col = rect (cx, cy, cw, len); c.fill (col, colour::bg); hit (col, nullptr); float oy = cy + pad;
	const auto say = [&] (const std::wstring& n, D2D1_RECT_F q) { tip = n; tipAt = q; tipSide = onLeft ? -1 : 1; }; const auto cellAt = [&] (size_t i) { return rect (cx + pad + cell * (float)(i % 2), oy + cell * (float)(i / 2), cell, cell); }; const auto rule = [&] { oy += pad; c.fill (rect (cx, std::round (oy), cw, 1), colour::line); oy += pad + 1; };
	const auto swatch = [&] (D2D1_RECT_F q, uint32_t rgb, const std::wstring& name)
	{
		const auto in_ = rect (std::round (q.left + (cell - sw) / 2), std::round (q.top + (cell - sw) / 2), sw, sw); const float g = std::round (3 * s); c.fill (in_, rgb); c.frame (in_, colour::strong);
		if (rgbNow == rgb) c.frame ({in_.left - g, in_.top - g, in_.right + g, in_.bottom + g}, colour::white, std::max (1.f, std::round (2 * s)));
		if (over (q)) say (name, q);
		hit (q, [this, rgb] { if (mixing) mix (false); colourIn (rgb); });
	};
	float ownY = oy;
	if (t.coloured)
	{
	for (size_t i = 0; i < std::size (COLOURS); i++) swatch (cellAt (i), COLOURS[i].second, COLOURS[i].first);
	oy += cell * (float)rows; rule ();
	{ const auto q = cellAt (0); if (mixing) c.fill (q, colour::line); else if (over (q)) c.fill (q, colour::hover); c.icon (L"M12 4v16M4 12h16", q, 17 * s, colour::text); if (over (q) && !mixing) say (L"Your own colour", q); hit (q, [this] { mix (!mixing); }); }
	for (size_t i = 0; i < look.own.size (); i++) swatch (cellAt (i + 1), look.own[i], hexOf (look.own[i]));
	ownY = oy; oy += cell * (float)ownRows;
	}
	c.frame (col, colour::strong);
	if (mixing && t.coloured) panel (c, col.left, col.right, ownY, onLeft);
}

// ---------- The row of options under the tools ----------
float Overlay::sizeNow () { const Shape* n = chosen (); return n ? n->size : look.size (look.tool); }
void Overlay::sizeTo (float v, bool step)
{
	Shape* n = chosen (); const Tool t = n ? n->t : look.tool; const auto& z = rangeOf (sizedAs (t)); v = std::clamp (v, z.least, z.most); look.size (t) = v; if (n && n->size != v) { if (step && typing < 0) remember (); chosen ()->size = v; } redraw ();
}
void Overlay::sizeDone (bool take) { if (!typingSize) return; typingSize = false; wchar_t* e = nullptr; const float v = wcstof (sizeText.c_str (), &e); if (take && !sizeText.empty () && e != sizeText.c_str ()) sizeTo (v, true); redraw (); }
void Overlay::shapes (Canvas& c, float x, float y, float cell, float h) // to cut the shot out in
{
	const Cut now = phase == Phase::edit ? shot.cut : look.cut; float at = x; for (int i = 0; i < (int)Cut::count; i++)
	{
		if (phase == Phase::edit && (Cut)i == Cut::free && shot.path.size () < 3) continue; const auto q = rect (at, y, cell, h); at += cell; const bool on = now == (Cut)i; if (on) c.picked (q, s); else if (over (q)) c.fill (q, colour::hover); c.icon (CUTS[i].second, q, 18 * s, on ? colour::text : colour::muted);
		if (over (q)) { tip = std::wstring (CUTS[i].first) + ((Cut)i == Cut::free ? L" \u00B7 Draw around it" : phase == Phase::pick && i ? L" \u00B7 For a box you drag. A window stays as it is" : L""); tipAt = q; } hit (q, [this, i] { setCut ((Cut)i); });
	}
}
void Overlay::options (Canvas& c, D2D1_RECT_F r)
{
	track = {}; popFrom = {}; const Shape* mine = chosen (); const ToolInfo& t = infoOf (mine ? mine->t : look.tool); const bool forShape = t.t == Tool::move && !mine; if (!forShape && !t.sized && !t.one) { typingSize = false; pop = Pop::none; return; } if (!t.sized) typingSize = false;
	c.fill (r, colour::bg); hit (r, nullptr); c.frame (r, colour::strong); const float h = r.bottom - r.top, pad = 14 * s; float x = r.left + pad;
	const auto rule = [&] { x += 10 * s; c.fill (rect (std::round (x), r.top + 1, 1, h - 2), colour::line); x += 10 * s; };
	const auto word = [&] (const std::wstring& n, float size = 12) { const float w = c.width (n, size * s); c.text (n, rect (x, r.top, w + 4, h), size * s, colour::muted); x += w + 12 * s; };
	const auto toggle = [&] (const std::wstring& n, bool on, const std::wstring& about, std::function<void ()> go, float least = 0) { const float w = std::max (least * s, std::round (c.width (n, 12 * s, true) + 20 * s)); const auto q = rect (std::round (x), r.top + 6 * s, w, h - 12 * s); if (on) c.picked (q, s); else if (over (q)) c.fill (q, colour::hover); c.text (n, q, 12 * s, on ? colour::text : colour::muted, true, Side::middle); if (over (q)) { tip = about; tipAt = q; } hit (q, std::move (go)); x += w + 6 * s; };
	if (forShape) { word (L"Shape"); const float cell = std::round (36 * s); shapes (c, std::round (x), r.top + 1, cell, h - 2); return; }
	if (t.sized)
	{
		const auto& z = rangeOf (sizedAs (t.t)); const float v = sizeNow (); word (z.name); track = rect (x - 6 * s, r.top, 126 * s, h); const float a = track.left + 7 * s, w = track.right - track.left - 14 * s, y = std::round (r.top + h / 2), at = a + w * std::pow (std::clamp ((v - z.low) / (z.high - z.low), 0.f, 1.f), 1 / 1.6f);
		c.fill (rect (a, y - 2 * s, w, 4 * s), colour::line); c.fill (rect (a, y - 2 * s, at - a, 4 * s), colour::text); c.fill (rect (at - 4 * s, y - 8 * s, 8 * s, 16 * s), colour::text); hits.push_back ({track, nullptr, {}, true});
		x = track.right + 8 * s; const auto q = rect (std::round (x), r.top + 6 * s, std::round (58 * s), h - 12 * s); wchar_t n[24]; swprintf (n, 24, std::abs (v - std::round (v)) < 0.05f ? L"%.0f" : L"%.1f", (double)v); const std::wstring shown_ = typingSize ? sizeText : std::wstring (n) + (t.t == Tool::spot ? L"%" : L"");
		c.fill (q, typingSize ? colour::hover : colour::panel); c.frame (q, typingSize ? colour::text : over (q) ? colour::strong : colour::line); c.text (shown_, q, 13 * s, colour::text, true, Side::middle); if (typingSize) c.fill (rect ((q.left + q.right + c.width (shown_, 13 * s, true)) / 2 + s, q.top + 6 * s, std::max (1.f, std::floor (s)), q.bottom - q.top - 12 * s), colour::text);
		if (over (q) && !typingSize) { wchar_t m[80]; swprintf (m, 80, L"Click and type it, %g to %g", (double)z.least, (double)z.most); tip = m; tipAt = q; } hit (q, [this] { if (typingSize) return; if (mixing) mix (false); pop = Pop::none; typingSize = true; sizeText.clear (); redraw (); }); x = q.right;
	}
	if (t.t == Tool::pen)
	{
		rule (); const Brush now = mine ? mine->brush : look.brush; const float cell = std::round (32 * s); for (int i = 0; i < (int)Brush::count; i++)
		{
			const auto q = rect (std::round (x), r.top + 1, cell, h - 2); x += cell; const bool on = now == (Brush)i; if (on) c.fill (q, colour::line); else if (over (q)) c.fill (q, colour::hover);
			Shape d; d.brush = (Brush)i; d.c = colour::text; d.k = s; d.size = i == (int)Brush::spray ? 7.f : i == (int)Brush::nib ? 7.f : i == (int)Brush::pencil || i == (int)Brush::brush ? 5.f : i == (int)Brush::glow ? 2.6f : 3.f; const float cx = (q.left + q.right) / 2, cy = (q.top + q.bottom) / 2; for (int n = 0; n <= 12; n++) { const float u = (float)n / 12; d.pts.push_back ({(u - 0.5f) * 20 * s, -std::sin (u * 6.283185f) * 5 * s}); }
			D2D1_MATRIX_3X2_F was_; c.rt->GetTransform (&was_); D2D1_MATRIX_3X2_F to = was_; to._31 += cx * was_._11; to._32 += cy * was_._22; c.rt->SetTransform (&to); stroke (c, d); c.rt->SetTransform (&was_);
			if (over (q)) { tip = std::wstring (BRUSHES[i].first) + (*BRUSHES[i].second ? L" \u00B7 " + std::wstring (BRUSHES[i].second) : L""); tipAt = q; } hit (q, [this, i] { look.brush = (Brush)i; shapeUp ([i] (Shape& n) { n.brush = (Brush)i; if (!followsSpeed (n.brush)) n.fast.clear (); }); redraw (); });
		}
		x += 8 * s; const bool can = followsSpeed (now); toggle (L"Speed", look.speed && can, can ? L"Quick strokes come out thin, slow ones thick" : L"Dashes are always as thick", [this] { look.speed = !look.speed; if (!look.speed && chosen () && !chosen ()->fast.empty ()) shapeUp ([] (Shape& n) { n.fast.clear (); }); redraw (); });
	}
	else if (t.t == Tool::mark) { rule (); toggle (L"Follow words", look.follow, L"Start on a word and it marks the words, not a line. Anywhere else it draws", [this] { look.follow = !look.follow; if (look.follow && marks.empty ()) ask (toMark); redraw (); }); }
	else if (t.t == Tool::text)
	{
		rule (); const std::wstring f = mine ? mine->font : look.font; const bool bold = mine ? mine->bold : look.bold, slant = mine ? mine->slant : look.slant; const float side = 34 * s; const auto q = rect (std::round (x), r.top + 6 * s, std::round (r.right - x - side * 2 - 28 * s), h - 12 * s); popFrom = q; const bool open = pop == Pop::fonts;
		c.fill (q, open || over (q) ? colour::hover : colour::panel); c.frame (q, open ? colour::text : colour::line); { auto n = q; n.left += 10 * s; n.right -= 26 * s; const auto l = c.brush (colour::text); if (IDWriteTextFormat* g = Ui::get ().format (f, 13 * s, false, false)) { g->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_LEADING); const std::wstring name = f.empty () ? L"Space Mono" : f; c.rt->DrawText (name.c_str (), (UINT32)name.size (), g, &n, l.p, D2D1_DRAW_TEXT_OPTIONS_CLIP); } } c.icon (L"M7 10l5 5 5-5", rect (q.right - 26 * s, q.top, 22 * s, q.bottom - q.top), 16 * s, colour::muted);
		if (over (q) && !open) { tip = L"Font"; tipAt = q; } hit (q, [this] { popUp (Pop::fonts); }); x = q.right + 8 * s;
		toggle (L"B", bold, L"Bold", [this, bold] { look.bold = !bold; shapeUp ([bold] (Shape& n) { n.bold = !bold; }); redraw (); }, 34); toggle (L"I", slant, L"Slanted", [this, slant] { look.slant = !slant; shapeUp ([slant] (Shape& n) { n.slant = !slant; }); redraw (); }, 34);
	}
	else if (t.t == Tool::sticker)
	{
		rule (); Shape d; d.t = Tool::sticker; d.text = mine ? mine->text : look.sticker; d.c = mine ? mine->c : look.c; d.k = s; d.size = 24; const float wide = stickerSize (d).x; if (wide > 60 * s) d.size *= 60 * s / wide; d.pts = {{std::round (x + std::min (wide, 60 * s) / 2), r.top + h / 2}}; if (!d.text.empty ()) { sticker (c, d); x += std::min (wide, 60 * s) + 12 * s; } const float from = x; toggle (L"Choose\u2026", pop == Pop::stickers, L"Drawn ones, emoji, and your own pictures", [this] { popUp (Pop::stickers); }); popFrom = rect (from, r.top, x - from, h); word (mine ? L"Shift + wheel turns it" : L"Then click where it goes", 11);
	}
	if (t.one)
	{
		if (t.sized) rule (); const bool alt = mine ? mine->alt : look.alts[t.alt]; static const wchar_t* const names[][2] = {{L"Round", L"Square"}, {L"Round", L"Square"}, {L"Straight edge", L"Torn edge"}};
		for (int i = 0; i < 2; i++) { const auto q = rect (std::round (x), r.top + 1, std::round (38 * s), h - 2); x += 38 * s; const bool on = alt == (i == 1); if (on) c.picked (q, s); else if (over (q)) c.fill (q, colour::hover); c.icon (i ? t.other : t.one, q, 18 * s, on ? colour::text : colour::muted); if (over (q)) { tip = names[t.alt][i]; tipAt = q; } hit (q, [this, i, w2 = t.alt] { look.alts[w2] = i == 1; shapeUp ([i] (Shape& n) { n.alt = i == 1; }); redraw (); }); }
	}
	if (t.t == Tool::zoom)
	{
		rule (); const float z = mine ? mine->zoom : look.zoom, cell = std::round (32 * s); wchar_t text[16]; swprintf (text, 16, z == std::floor (z) ? L"%.0f\u00D7" : L"%.1f\u00D7", (double)z);
		for (int i = 0; i < 3; i++) { const auto q = rect (std::round (x), r.top + 1, i == 1 ? cell * 1.3f : cell, h - 2); x = q.right; if (i == 1) { c.text (text, q, 12 * s, colour::text, true, Side::middle); continue; } if (over (q)) { c.fill (q, colour::hover); tip = i ? L"Closer" : L"Further"; tipAt = q; } c.icon (i ? L"M12 6v12M6 12h12" : L"M6 12h12", q, 14 * s, colour::text); hit (q, [this, i, z] { look.zoom = std::clamp (z + (i ? 0.5f : -0.5f), 1.5f, 8.f); shapeUp ([z2 = look.zoom] (Shape& n) { n.zoom = z2; }); redraw (); }); }
	}
}

// ---------- Fonts and stickers to choose from ----------
static const wchar_t* const EMOJI[] = {L"\U0001F600", L"\U0001F602", L"\U0001F923", L"\U0001F60A", L"\U0001F60D", L"\U0001F60E", L"\U0001F914", L"\U0001F644", L"\U0001F62C", L"\U0001F62D", L"\U0001F631", L"\U0001F621", L"\U0001F92F", L"\U0001F973", L"\U0001F634", L"\U0001F480", L"\U0001F47B", L"\U0001F47D", L"\U0001F916", L"\U0001F4A9", L"\U0001F44D", L"\U0001F44E", L"\U0001F44C", L"\U0001F44F", L"\U0001F64F", L"\U0001F4AA", L"\U0001F91D", L"\u270C\uFE0F", L"\U0001F449", L"\U0001F448", L"\U0001F446", L"\U0001F447", L"\U0001F440", L"\u2764\uFE0F", L"\U0001F494", L"\U0001F525", L"\u2728", L"\U0001F4AF", L"\U0001F4A5", L"\U0001F4AB", L"\u2B50", L"\u26A1", L"\U0001F389", L"\U0001F381", L"\U0001F3C6", L"\U0001F451", L"\U0001F3AF", L"\U0001F4A1", L"\u2705", L"\u274C", L"\u26A0\uFE0F", L"\u2753", L"\u2757", L"\U0001F6AB", L"\U0001F512", L"\U0001F511", L"\U0001F41B", L"\U0001F680", L"\U0001F6E0\uFE0F", L"\U0001F4CC", L"\U0001F4F7", L"\U0001F4BB", L"\U0001F3AE", L"\U0001F3B8", L"\U0001F3B5", L"\U0001F3A7", L"\U0001F355", L"\u2615", L"\U0001F431", L"\U0001F436"};
void Overlay::popUp (Pop p) { endTyping (); typingSize = false; if (mixing) mix (false); pop = pop == p ? Pop::none : p; popAt = 0; sought.clear (); redraw (); }
void Overlay::scrollPop (int by) { popAt = std::clamp (popAt + (float)by, 0.f, (float)std::max (0, popRows - popShown)); redraw (); }
void Overlay::barTo (float y) { popAt = std::round (std::clamp ((y - popBar.top) / std::max (1.f, popBar.bottom - popBar.top), 0.f, 1.f) * (float)std::max (0, popRows - popShown)); redraw (); }
std::vector<std::wstring> Overlay::fontsNow () const
{
	const auto low = [] (std::wstring t) { for (auto& c : t) c = (wchar_t)towlower (c); return t; }; const auto want = low (sought); std::vector<std::wstring> a, b; for (const auto& f : Ui::get ().families ()) { const size_t at = low (f).find (want); if (at == 0) a.push_back (f); else if (at != std::wstring::npos) b.push_back (f); } a.insert (a.end (), b.begin (), b.end ()); return a; // (those that begin with it first)
}
void Overlay::place (const std::wstring& what) { Shape n; n.t = Tool::sticker; n.text = what; n.c = look.c; n.size = look.size (Tool::sticker); n.k = s / std::min (k, 1.f); n.pts = {at ()}; remember (); list.push_back (std::move (n)); picked = (int)list.size () - 1; redraw (); }
void Overlay::popup (Canvas& c)
{
	popBox = popBar = {}; if (pop == Pop::none || popFrom.right <= popFrom.left) return; const Box m = screenBox (); const bool fonts = pop == Pop::fonts; const float line = std::round ((fonts ? 32 : 42) * s), head = fonts ? std::round (38 * s) : 0, edge = std::round (6 * s), w = fonts ? std::round (std::max (300 * s, popFrom.right - popFrom.left)) : std::round (42 * s) * 10 + edge * 2 + std::round (10 * s);
	std::vector<std::wstring> f; struct Row { std::wstring name; std::vector<std::wstring> all; }; std::vector<Row> rows; constexpr size_t across = 10;
	if (fonts) { f = fontsNow (); popRows = (int)f.size (); }
	else
	{
		const auto put = [&] (const std::wstring& name, const std::vector<std::wstring>& v) { rows.push_back ({name, {}}); for (size_t i = 0; i < v.size (); i += across) rows.push_back ({L"", {v.begin () + (ptrdiff_t)i, v.begin () + (ptrdiff_t)std::min (v.size (), i + across)}}); };
		put (L"Drawn, in your colour", {drawnStickers ().begin (), drawnStickers ().end ()}); std::vector<std::wstring> mine {L"+"}; for (const auto& i : look.stickers) mine.push_back (L"@" + i); put (L"Your pictures", mine); put (L"Emoji", {std::begin (EMOJI), std::end (EMOJI)}); popRows = (int)rows.size ();
	}
	const float room = std::max (popFrom.top - (float)m.y, (float)m.bottom () - popFrom.bottom) - 20 * s - head; popShown = std::clamp ((int)(room / line), 2, std::min (fonts ? 9 : 8, std::max (1, popRows))); if (popRows < 2) popShown = std::max (1, popRows); popAt = std::clamp (popAt, 0.f, (float)std::max (0, popRows - popShown)); const float h = head + line * (float)std::max (1, popShown) + edge * 2;
	const bool below = popFrom.bottom + 4 * s + h <= (float)m.bottom () - 6 * s; const float x = std::round (std::clamp (popFrom.left, (float)m.x + 6 * s, std::max ((float)m.x + 6 * s, (float)m.right () - w - 6 * s))), y = std::round (below ? popFrom.bottom + 4 * s : std::max ((float)m.y + 4 * s, popFrom.top - 4 * s - h)); popBox = rect (x, y, w, h);
	tip.clear (); c.fill (popBox, colour::bg); hit (popBox, nullptr); float at = y + edge; const int first = (int)popAt; const bool more = popRows > popShown; const float inner = w - edge * 2 - (more ? 10 * s : 0);
	if (fonts)
	{
		const auto q = rect (x + edge, at, w - edge * 2, head - edge); c.fill (q, colour::panel); c.frame (q, colour::line); c.text (sought.empty () ? L"Type to find one" : sought, {q.left + 10 * s, q.top, q.right - 6 * s, q.bottom}, 12 * s, sought.empty () ? colour::muted : colour::text); c.fill (rect (q.left + 10 * s + (sought.empty () ? 0 : c.width (sought, 12 * s)) + (sought.empty () ? -3 * s : 1), q.top + 7 * s, std::max (1.f, std::floor (s)), q.bottom - q.top - 14 * s), colour::text); at += head;
		const Shape* n = chosen (); const std::wstring now = n && n->t == Tool::text ? n->font : look.font; if (f.empty ()) c.text (L"No font called that", rect (x + edge + 10 * s, at, inner, line), 12 * s, colour::muted);
		for (int i = first; i < popRows && i < first + popShown; i++)
		{
			const auto o = rect (x + edge, at, inner, line); at += line; const std::wstring& name = f[(size_t)i]; const bool on = name == (now.empty () ? L"Space Mono" : now); if (on) c.picked (o, s); else if (over (o)) c.fill (o, colour::hover);
			if (IDWriteTextFormat* g = Ui::get ().format (name, 15 * s, false, false)) { g->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_LEADING); const D2D1_RECT_F to {o.left + 10 * s, o.top, o.right - 6 * s, o.bottom}; c.rt->DrawText (name.c_str (), (UINT32)name.size (), g, &to, c.brush (on ? colour::text : colour::muted).p, D2D1_DRAW_TEXT_OPTIONS_CLIP); }
			hit (o, [this, name] { look.font = name == L"Space Mono" ? L"" : name; if (Shape* z = chosen (); z && z->t == Tool::text) { if (typing < 0) remember (); chosen ()->font = look.font; } pop = Pop::none; redraw (); });
		}
	}
	else for (int i = first; i < popRows && i < first + popShown; i++)
	{
		const Row& row = rows[(size_t)i]; if (row.all.empty ()) { c.text (row.name, rect (x + edge + 8 * s, at + 8 * s, inner, line - 8 * s), 12 * s, colour::muted); at += line; continue; } const float cell = std::round (42 * s);
		for (size_t n = 0; n < row.all.size (); n++)
		{
			const auto o = rect (x + edge + cell * (float)n, at, cell, line); const std::wstring& t = row.all[n]; if (over (o)) c.fill (o, colour::hover); if (t == L"+") { c.frame ({o.left + 5 * s, o.top + 5 * s, o.right - 5 * s, o.bottom - 5 * s}, colour::strong); c.icon (L"M12 5v14M5 12h14", o, 18 * s, colour::text); if (over (o)) { tip = L"Add a picture of yours. A PNG can be see-through"; tipAt = o; } hit (o, [this] { const std::wstring g = browse (); if (g.empty ()) return; std::erase (look.stickers, g); look.stickers.insert (look.stickers.begin (), g); if (look.stickers.size () > 29) look.stickers.resize (29); look.sticker = L"@" + g; pop = Pop::none; redraw (); }); continue; }
			Shape d; d.t = Tool::sticker; d.text = t; d.c = look.c; d.k = s; d.size = 30; if (const float a = stickerSize (d).x; a > 36 * s) d.size *= 36 * s / a; d.pts = {{(o.left + o.right) / 2, (o.top + o.bottom) / 2}}; sticker (c, d); if (over (o) && t[0] == L'@') { tip = fs::path (t.substr (1)).stem ().wstring () + L" \u00B7 Right-click takes it off this list"; tipAt = o; }
			hit (o, [this, t] { look.sticker = t; if (const Shape* z = chosen (); z && z->t == Tool::sticker && z->text != t) shapeUp ([&] (Shape& g) { g.text = t; }); pop = Pop::none; redraw (); });
		}
		at += line;
	}
	if (more) { popBar = rect (x + w - edge - 7 * s, y + edge + head, 7 * s, line * (float)popShown); const float a = (popBar.bottom - popBar.top) * (float)popShown / (float)popRows, b = (popBar.bottom - popBar.top - a) * popAt / (float)(popRows - popShown); c.fill (popBar, colour::panel); c.fill (rect (popBar.left, popBar.top + b, 7 * s, a), colour::strong); popBar.left -= 4 * s; hits.push_back ({popBar, nullptr, {}, true}); }
	c.frame (popBox, colour::strong);
}

// ---------- A highlighter that follows words ----------
static int nearest (const std::vector<Word>& all, Pt p) { int best = -1; float least = 1e9f; for (size_t i = 0; i < all.size (); i++) { const Box& b = all[i].box; const float dx = std::max ({(float)b.x - p.x, p.x - (float)b.right (), 0.f}), dy = std::max ({(float)b.y - p.y, p.y - (float)b.bottom (), 0.f}), d = dx + dy * 6; if (d < least) { least = d; best = (int)i; } } return best; }
bool Overlay::overWord (Pt p) const { const int i = nearest (marks, p); if (i < 0) return false; const Box& b = marks[(size_t)i].box; const float g = (float)b.h * 0.35f; return p.x >= (float)b.x - g && p.x <= (float)b.right () + g && p.y >= (float)b.y - g && p.y <= (float)b.bottom () + g; }
bool Overlay::markWords (Pt a, Pt b)
{
	if (!making || !overWord (a)) return false; const int i = nearest (marks, a), j = nearest (marks, b); if (i < 0 || j < 0) return false; Shape& m = *making; m.alt = true; m.pts.clear ();
	for (size_t n = (size_t)std::min (i, j); n <= (size_t)std::max (i, j);) // one box for each line of them
	{
		Box o = marks[n].box; const int row = marks[n].line; size_t e = n; for (; e <= (size_t)std::max (i, j) && marks[e].line == row; e++) { const Box& q = marks[e].box; if (q.x - o.right () > o.h * 6) break; o = {std::min (o.x, q.x), std::min (o.y, q.y), std::max (o.right (), q.right ()) - std::min (o.x, q.x), std::max (o.bottom (), q.bottom ()) - std::min (o.y, q.y)}; }
		const float g = std::max (1.5f, (float)o.h * 0.14f); m.pts.push_back ({(float)o.x - g, (float)o.y - g}); m.pts.push_back ({(float)o.right () + g, (float)o.bottom () + g}); n = std::max (e, n + 1);
	}
	return true;
}
void Overlay::panel (Canvas& c, float left, float right, float y, bool onLeft) // a colour of your own
{
	const Box m = screenBox (); const float pad = 12 * s, side = std::round (170 * s), strip = std::round (18 * s), line = std::round (32 * s), w = side + strip + pad * 3, h = side + line * 2 + pad * 3 + 6 * s, gap = 6 * s;
	float x = onLeft ? left - gap - w : right + gap; if (x < (float)m.x + gap) x = right + gap; if (x + w > (float)m.right () - gap) x = left - gap - w;
	x = std::round (x); y = std::round (std::clamp (y - 40 * s, (float)m.y + gap, std::max ((float)m.y + gap, (float)m.bottom () - gap - h))); const auto all = rect (x, y, w, h); c.fill (all, colour::bg); hit (all, nullptr);
	shade = rect (x + pad, y + pad, side, side); rainbow = rect (shade.right + pad, y + pad, strip, side);
	c.blend (shade, {{0xFFFFFF, 1.f}, {fromHsv (hue, 1, 1), 1.f}}, false); c.blend (shade, {{0, 0.f}, {0, 1.f}}, true); c.blend (rainbow, {{0xFF0000, 1.f}, {0xFFFF00, 1.f}, {0x00FF00, 1.f}, {0x00FFFF, 1.f}, {0x0000FF, 1.f}, {0xFF00FF, 1.f}, {0xFF0000, 1.f}}, true);
	const D2D1_ELLIPSE e {{shade.left + sat * side, shade.top + (1 - val) * side}, 6 * s, 6 * s}, e2 {e.point, 7.5f * s, 7.5f * s}; c.rt->DrawEllipse (&e2, c.brush (0).p, 1.5f * s); c.rt->DrawEllipse (&e, c.brush (0xFFFFFF).p, 2 * s);
	const float hy = std::round (rainbow.top + hue * side); c.fill ({rainbow.left - 3 * s, hy - 3 * s, rainbow.right + 3 * s, hy + 3 * s}, 0); c.fill ({rainbow.left - 2 * s, hy - 2 * s, rainbow.right + 2 * s, hy + 2 * s}, 0xFFFFFF);
	hits.push_back ({shade, nullptr, {}, true}); hits.push_back ({{rainbow.left - 4 * s, rainbow.top, rainbow.right + 4 * s, rainbow.bottom}, nullptr, {}, true}); rainbow.left -= 4 * s; rainbow.right += 4 * s;
	float ly = shade.bottom + pad; const float in_ = w - pad * 2; const auto sw = rect (x + pad, ly, line, line), box = rect (sw.right - 1, ly, in_ - line + 1, line); c.fill (sw, look.c); c.frame (sw, colour::strong); c.frame (box, colour::strong);
	c.text (L"#" + hex, {box.left + 10 * s, box.top, box.right, box.bottom}, 13 * s, colour::text, true); c.fill (rect (box.left + 11 * s + c.width (L"#" + hex, 13 * s, true), box.top + 8 * s, std::max (1.f, std::floor (s)), line - 16 * s), colour::text, 0.8f); c.text (L"type it", {box.left, box.top, box.right - 10 * s, box.bottom}, 12 * s, colour::muted, false, Side::right);
	ly += line + 6 * s; const float half = std::round ((in_ - 6 * s) * 0.62f); const auto drop = rect (x + pad, ly, half, line), ok = rect (drop.right + 6 * s, ly, in_ - half - 6 * s, line);
	c.fill (drop, over (drop) ? colour::hover : colour::bg); c.frame (drop, colour::strong); c.text (L"From screen", drop, 12 * s, colour::text, true, Side::middle); hit (drop, [this] { dropping = true; redraw (); });
	c.fill (ok, colour::text); c.text (L"Done", ok, 12 * s, colour::bg, true, Side::middle); hit (ok, [this] { mix (false); }); c.frame (all, colour::strong);
}
void Overlay::paint (Canvas& c)
{
	if (!still) s = phase == Phase::pick ? shot.desk.monitorAt ((int)mx, (int)my).scale : shot.desk.monitorAt (sel.x + sel.w / 2, sel.y + sel.h / 2).scale; // (screens can be scaled differently)
	tip.clear (); tipSide = 0; if (!shown) shown = c.bitmap (*shot.desk.image);
	if (phase == Phase::set) { paintSet (c); }
	else
	{
	if (still) { const D2D1_COLOR_F f {0.06f, 0.06f, 0.06f, 1}; c.rt->Clear (&f); }
	if (shown) { const auto r = rect (view); c.rt->DrawBitmap (shown.p, &r, 1, k == 1 ? D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr); }
	if (phase == Phase::pick) paintPick (c); else paintEdit (c);
	}
	if (!toast.empty ()) { const Box m = screenBox (); const float w = std::round (std::min (c.width (toast, 13 * s, true) + 32 * s, (float)m.w - 24 * s)), h = std::round (40 * s); const auto q = rect (std::round ((float)m.x + ((float)m.w - w) / 2), std::round ((float)m.y + 22 * s), w, h); c.fill (q, colour::text); c.text (toast, {q.left + 16 * s, q.top, q.right - 10 * s, q.bottom}, 13 * s, colour::bg, true); }
	if (!tip.empty () && drag == Drag::none) { const float w = c.width (tip, 12 * s) + 16 * s, h = 26 * s; const Box m = screenBox (); float x = std::clamp ((tipAt.left + tipAt.right - w) / 2, (float)m.x + 4, (float)m.right () - w - 4), y = tipAt.top - h - 6 * s; if (tipSide) { x = tipSide < 0 ? tipAt.left - w - 6 * s : tipAt.right + 6 * s; y = (tipAt.top + tipAt.bottom - h) / 2; if (x < (float)m.x) x = tipAt.right + 6 * s; if (x + w > (float)m.right ()) x = tipAt.left - w - 6 * s; } const auto q = rect (std::round (x), std::round (y), std::round (w), std::round (h)); c.fill (q, colour::text); c.text (tip, q, 12 * s, colour::bg, false, Side::middle); }
}
bool Overlay::message (UINT m, WPARAM w, LPARAM l, LRESULT& r)
{
	r = 0;
	switch (m)
	{
		case WM_TIMER: if (w == 7) { KillTimer (hwnd, 7); toast.clear (); redraw (); } return true;
		case WM_APP + 20: { const std::unique_ptr<std::pair<int, Reading>> p ((std::pair<int, Reading>*)l); if ((int)w == serial || p->first == codesOnly) { if ((int)w == serial) heard (p->first, std::move (p->second)); } return true; }
		case WM_APP + 21: { const std::unique_ptr<std::pair<std::vector<std::wstring>, std::wstring>> p ((std::pair<std::vector<std::wstring>, std::wstring>*)l); if ((int)w == serial) translated (std::move (p->first), p->second); return true; }
		case WM_KEYUP: if (w == VK_SHIFT && (drag == Drag::area || drag == Drag::ink || drag == Drag::grip)) { moved (); redraw (); } if (w == VK_SHIFT && several && phase == Phase::pick) { close (); return true; } return false;
		case WM_RBUTTONDOWN: if (pop != Pop::none) { for (auto i = look.stickers.begin (); i != look.stickers.end (); ++i) if (pop == Pop::stickers && !tip.empty () && over (tipAt) && tip.rfind (fs::path (*i).stem ().wstring (), 0) == 0) { look.stickers.erase (i); redraw (); return true; } pop = Pop::none; redraw (); return true; } if (phase == Phase::set) setOff (false); else if (words) setWords (false); else if (dropping) { dropping = false; redraw (); } else if (phase == Phase::pick || still || quick) close (); else again (); return true;
		case WM_MBUTTONDOWN: return true;
		case WM_MOUSEWHEEL: wheel (GET_WHEEL_DELTA_WPARAM (w) > 0 ? 1 : -1); return true;
		case WM_KEYDOWN: if (w == VK_SHIFT && !(l & 0x40000000) && (drag == Drag::area || drag == Drag::ink || drag == Drag::grip)) { moved (); redraw (); } key ((UINT)w, GetKeyState (VK_CONTROL) < 0, shiftDown ()); return true;
		case WM_CHAR: if (GetKeyState (VK_CONTROL) >= 0 || GetKeyState (VK_MENU) < 0) type ((wchar_t)w); return true; // (Ctrl and Alt together type some letters)
		case WM_LBUTTONDBLCLK: if (phase == Phase::edit && look.tool == Tool::move && !words && !quick && !under () && !mixing && picked < 0 && in (onScreen (sel), mx, my)) { finish (Then::copy); return true; } return false;
		case WM_ACTIVATE: if (LOWORD (w) != WA_INACTIVE) SetFocus (hwnd); return false;
		case WM_DISPLAYCHANGE: if (hwnd) close (); return true;
		case WM_SETCURSOR:
			if (LOWORD (l) == HTCLIENT)
			{
				LPCWSTR id = IDC_CROSS;
				if (const Hit* q = under (); q && !q->drag) id = IDC_ARROW;
				else if (phase == Phase::set) id = IDC_ARROW;
				else if (words) id = IDC_IBEAM;
				else if (phase == Phase::edit)
				{
					const auto q = onScreen (sel); const float g = 9 * s, cx = (q.left + q.right) / 2, cy = (q.top + q.bottom) / 2; const bool inside = in (q, mx, my);
					const int h = std::abs (mx - q.left) <= g ? -1 : std::abs (mx - q.right) <= g ? 1 : 0, v = std::abs (my - q.top) <= g ? -1 : std::abs (my - q.bottom) <= g ? 1 : 0;
					if (!still && h && v) id = h == v ? IDC_SIZENWSE : IDC_SIZENESW;
					else if (!still && h && std::abs (my - cy) <= g) id = IDC_SIZEWE;
					else if (!still && v && std::abs (mx - cx) <= g) id = IDC_SIZENS;
					else if (inside && look.tool == Tool::move) id = IDC_SIZEALL;
					else if (inside && (look.tool == Tool::text || (look.tool == Tool::mark && look.follow && overWord (at ())))) id = IDC_IBEAM;
				}
				SetCursor (LoadCursorW (nullptr, id)); r = TRUE; return true;
			}
			return false;
		default: return false;
	}
}
} // namespace nabbshot
