#include "overlay.h"
#include <cwctype>

namespace nabbshot
{
struct ToolInfo { Tool t; const wchar_t *name, *icon, *hint; wchar_t key; bool coloured, sized, gap; };
static const ToolInfo TOOLS[] = {
	{Tool::move, L"Move", L"M12 3v18M3 12h18M9 6l3-3 3 3M9 18l3 3 3-3M6 9l-3 3 3 3M18 9l3 3-3 3", L"Drag the box, or something you drew. Delete removes it", 'V', false, false, false},
	{Tool::pen, L"Pen", L"M4 20l1-5L16 4l4 4L9 19zM13 7l4 4", L"Hold Shift for a straight line", 'P', true, true, true},
	{Tool::line, L"Line", L"M5 19L19 5", L"Hold Shift to keep it level", 'L', true, true, false},
	{Tool::arrow, L"Arrow", L"M5 19L19 5M10 5h9v9", L"Hold Shift to keep it level", 'A', true, true, false},
	{Tool::box, L"Box", L"M4 5h16v14H4z", L"Hold Shift for a square", 'R', true, true, false},
	{Tool::circle, L"Circle", L"M12 4C16.42 4 20 7.58 20 12C20 16.42 16.42 20 12 20C7.58 20 4 16.42 4 12C4 7.58 7.58 4 12 4z", L"Hold Shift for a round one", 'O', true, true, false},
	{Tool::mark, L"Highlighter", L"M4 20h16M8 15l-1-4l8-8l5 5l-8 8z", L"Hold Shift to draw freely", 'H', true, true, false},
	{Tool::text, L"Text", L"M5 7V4h14v3M12 4v16M9 20h6", L"Click where it should go", 'T', true, true, false},
	{Tool::step, L"Numbers", L"M12 3C16.97 3 21 7.03 21 12C21 16.97 16.97 21 12 21C7.03 21 3 16.97 3 12C3 7.03 7.03 3 12 3zM10 9l2.5-1.5V17", L"Each click adds the next number", 'N', true, false, false},
	{Tool::blur, L"Blur", L"M12 3c4 5 6 8 6 11C18 17.31 15.31 20 12 20C8.69 20 6 17.31 6 14c0-3 2-6 6-11z", L"Drag over what to soften", 'B', false, false, true},
	{Tool::pix, L"Pixelate", L"M4 4h16v16H4zM4 9.3h16M4 14.7h16M9.3 4v16M14.7 4v16", L"Drag over what to hide", 'X', false, false, false},
};
static const std::pair<const wchar_t*, uint32_t> COLOURS[] = {{L"Red", 0xFF2A1F}, {L"Orange", 0xFF8A1F}, {L"Yellow", 0xFFD23F}, {L"Green", 0x3FD07A}, {L"Teal", 0x2CC9C0}, {L"Blue", 0x39A0FF}, {L"Purple", 0x9B5CFF}, {L"Pink", 0xFF5CB8}, {L"Brown", 0x9A6238}, {L"Grey", 0x8E8E8A}, {L"White", 0xFFFFFF}, {L"Black", 0x0C0C0C}};
static const ToolInfo& infoOf (Tool t) { for (const auto& i : TOOLS) if (i.t == t) return i; return TOOLS[0]; }
std::wstring hexOf (uint32_t c) { wchar_t t[8]; swprintf (t, 8, L"#%06X", (unsigned)(c & 0xFFFFFF)); return t; }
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
static std::wstring sizeOf (const Box& b) { return std::to_wstring (b.w) + L" \u00D7 " + std::to_wstring (b.h); }
static std::wstring cutTo (std::wstring s, size_t n) { if (s.size () > n) { s.resize (n - 1); s += L'\u2026'; } return s; }

Overlay::Overlay (Look& l, Out o) : look (l), out (std::move (o)) {}
void Overlay::setUp (Desk d, Box l, float scale)
{
	shot = {}; shot.desk = std::move (d); last = l; s = scale; k = 1; view = {0, 0, shot.desk.image->w, shot.desk.image->h}; phase = Phase::pick; still = false;
	hidden = std::make_shared<Hidden> (shot.desk.image, scale);
}
void Overlay::setUp (Shot x, Box v, float scale)
{
	shot = std::move (x); s = scale; view = v; k = (float)v.w / (float)shot.desk.image->w; still = k != 1 || v.x || v.y;
	sel = last = shot.area; list = shot.ink; phase = Phase::edit; hidden = std::make_shared<Hidden> (shot.desk.image, scale / std::min (k, 1.f));
}
bool Overlay::choose (Desk d, Box l)
{
	const Box where {d.x, d.y, d.image->w, d.image->h}; const float scale = [&] { POINT p; GetCursorPos (&p); return d.monitorAt (p.x - d.x, p.y - d.y).scale; } ();
	setUp (std::move (d), l, scale);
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
		const Box mb = m->box; scale = m->scale; const float roomW = (float)mb.w - 80 * scale, roomH = (float)mb.h - 230 * scale;
		const float f = std::min ({1.f, roomW / (float)where.w, roomH / (float)where.h}); v.w = std::max (1, (int)((float)where.w * f)); v.h = std::max (1, (int)((float)where.h * f));
		v.x = (mb.w - v.w) / 2; v.y = (int)(50 * scale) + std::max (0, (int)(roomH - (float)v.h) / 2); where = mb;
		x.desk.monitors = {{{0, 0, mb.w, mb.h}, scale, true}};
	}
	setUp (std::move (x), v, scale); still = !here;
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
	shot.kind = std::move (kind); shot.title = w && shot.kind != L"Screen" ? w->title : L""; shot.app = w && shot.kind != L"Screen" ? w->app : L"";
	list.clear (); back.clear (); forth.clear (); picked = typing = -1; phase = Phase::edit;
}
void Overlay::colourIn (uint32_t c, bool step)
{
	look.c = c; if (Shape* n = chosen ()) if (n->t != Tool::blur && n->t != Tool::pix && n->c != c) { if (step && typing < 0) remember (); n = chosen (); n->c = c; }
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
void Overlay::again () { if (still) { close (); return; } mixing = dropping = false; phase = Phase::pick; drag = Drag::none; list.clear (); back.clear (); forth.clear (); picked = typing = -1; whole = false; depth = 0; redraw (); }
void Overlay::undo () { endTyping (); if (back.empty ()) return; forth.push_back (list); list = back.back (); back.pop_back (); picked = -1; redraw (); }
void Overlay::redo () { endTyping (); if (forth.empty ()) return; back.push_back (list); list = forth.back (); forth.pop_back (); picked = -1; redraw (); }
void Overlay::endTyping () { if (typing < 0) return; if (list[(size_t)typing].text.empty ()) { list.erase (list.begin () + typing); if (!back.empty ()) back.pop_back (); } typing = -1; }
void Overlay::finish (Then t)
{
	endTyping (); shot.area = sel; shot.ink = list;
	Image i = finished (*shot.desk.image, sel, list, *hidden); if (!i) return;
	Shot x = shot; if (still) x.desk.monitors.clear ();
	const auto done = out.done; close (); if (done) done (std::move (x), std::move (i), t);
}

static bool shiftDown () { return GetKeyState (VK_SHIFT) < 0; }
void Overlay::down ()
{
	const Pt p = at (); px = p.x; py = p.y; sx = mx; sy = my; note.clear ();
	if (phase == Phase::pick) { drag = Drag::area; return; }
	if (dropping) { const Image& i = *shot.desk.image; const uint32_t c = i.at (std::clamp ((int)p.x, 0, i.w - 1), std::clamp ((int)p.y, 0, i.h - 1)) & 0xFFFFFF; dropping = false; toHsv (c, hue, sat, val); hex = hexOf (c).substr (1); colourIn (c, false); return; }
	if (mixing && in (shade, mx, my)) { drag = Drag::shade; moved (); return; }
	if (mixing && in (rainbow, mx, my)) { drag = Drag::hue; moved (); return; }
	if (mixing) mix (false); // a click elsewhere takes the colour
	const D2D1_RECT_F r = onScreen (sel);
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
	if (look.tool == Tool::move)
	{
		picked = -1; for (int i = (int)list.size () - 1; i >= 0; i--) if (in (list[(size_t)i].bounds (), p.x, p.y)) { picked = i; break; }
		if (picked >= 0) { remember (); drag = Drag::shape; } else if (!still) { drag = Drag::sel; was = sel; }
		return;
	}
	Shape n; n.t = look.tool; n.c = look.c; n.size = look.size; n.k = s / std::min (k, 1.f); n.pts = {p};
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
		case Drag::shade: sat = std::clamp ((mx - shade.left) / (shade.right - shade.left), 0.f, 1.f); val = 1 - std::clamp ((my - shade.top) / (shade.bottom - shade.top), 0.f, 1.f); mixed (); return;
		case Drag::hue: hue = std::clamp ((my - rainbow.top) / (rainbow.bottom - rainbow.top), 0.f, 0.9999f); mixed (); return;
		case Drag::area:
		{
			if (std::abs (mx - sx) + std::abs (my - sy) < 6 * s) return;
			const Box b = Box::between ((int)px, (int)py, (int)p.x, (int)p.y).cut (all); if (b.w < 1 || b.h < 1) return;
			const Tool keep = look.tool; begin (b, L"Area"); look.tool = keep; drag = Drag::area; return;
		}
		case Drag::sel: sel.x = std::clamp (was.x + (int)(p.x - px), 0, all.w - was.w); sel.y = std::clamp (was.y + (int)(p.y - py), 0, all.h - was.h); return;
		case Drag::grip:
		{
			int a = was.x, b = was.y, c = was.right (), d = was.bottom (); const int x = std::clamp ((int)std::lround (p.x), 0, all.w), y = std::clamp ((int)std::lround (p.y), 0, all.h);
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
			Shape& m = *making; const bool shift = shiftDown (); Pt q = p; const Pt a = m.a ();
			if (m.t == Tool::pen || m.t == Tool::mark)
			{
				if (m.t == Tool::mark && !shift) { m.pts = {a, std::abs (q.x - a.x) >= std::abs (q.y - a.y) ? Pt {q.x, a.y} : Pt {a.x, q.y}}; return; }
				if (m.t == Tool::pen && shift) { m.pts = {a, q}; return; }
				if (std::hypot (q.x - m.b ().x, q.y - m.b ().y) >= 1.5f / k) m.pts.push_back (q);
				return;
			}
			if (shift)
			{
				const float dx = q.x - a.x, dy = q.y - a.y;
				if (m.t == Tool::line || m.t == Tool::arrow) { const float l = std::hypot (dx, dy), t = std::round (std::atan2 (dy, dx) / 0.785398f) * 0.785398f; q = {a.x + l * std::cos (t), a.y + l * std::sin (t)}; }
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
	else if (d == Drag::ink && making) { const auto r = making->bounds (); const bool big = making->t == Tool::pen || std::hypot (making->b ().x - making->a ().x, making->b ().y - making->a ().y) > 4 || (r.right - r.left > 40 * s && making->pts.size () > 2); if (big) { remember (); list.push_back (*making); } making.reset (); }
	else if (d == Drag::shape && !back.empty () && back.back ().size () == list.size () && back.back ()[(size_t)picked].a ().x == list[(size_t)picked].a ().x && back.back ()[(size_t)picked].a ().y == list[(size_t)picked].a ().y) back.pop_back (); // (only clicked)
}
void Overlay::wheel (int by)
{
	if (phase == Phase::pick) { const Window* w = shot.desk.windowAt ((int)mx, (int)my); int n = 0; if (w) { std::vector<Box> v; for (const auto& p : w->parts) if (p.has ((int)mx, (int)my) && std::find (v.begin (), v.end (), p) == v.end ()) { v.push_back (p); n++; } } depth = std::clamp (depth - by, 0, n); }
	else { look.size = std::clamp (look.size + by, 0, 2); if (Shape* n = chosen ()) n->size = look.size; }
	redraw ();
}
void Overlay::type (wchar_t c)
{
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
			case 'C': { const int x = std::clamp ((int)mx, 0, view.w - 1), y = std::clamp ((int)my, 0, view.h - 1); const auto t = hexOf (shot.desk.image->at (x, y)); note = t + L" copied"; if (out.copyText) out.copyText (t); return true; }
			case VK_RETURN: case VK_SPACE: begin (snap (), !whole && shot.desk.windowAt ((int)mx, (int)my) ? L"Window" : L"Screen"); return true;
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
	const int by = shift ? 10 : 1; const auto nudge = [&] (int x, int y) { if (picked >= 0 && look.tool == Tool::move) { remember (); list[(size_t)picked].shift ((float)(x * by), (float)(y * by)); } else if (!still) { sel.x = std::clamp (sel.x + x * by, 0, view.w - sel.w); sel.y = std::clamp (sel.y + y * by, 0, view.h - sel.h); } };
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
		default: for (const auto& t : TOOLS) if ((UINT)t.key == v) { look.tool = t.t; picked = -1; return true; } return false;
	}
}

bool Overlay::button (Canvas& c, D2D1_RECT_F r, const wchar_t* icon, bool on, bool live, std::function<void ()> go, std::wstring t)
{
	const bool here = over (r) && drag == Drag::none; if (on) c.fill (r, colour::text); else if (here && live) c.fill (r, 0x2A2A28);
	c.icon (icon, r, 19 * s, on ? colour::bg : live ? colour::text : colour::strong);
	if (here) { tip = t; tipAt = r; }
	hit (r, std::move (go), std::move (t));
	return here;
}
void Overlay::magnifier (Canvas& c)
{
	const Image& i = *shot.desk.image; const Pt here = at (); const int x = std::clamp ((int)here.x, 0, i.w - 1), y = std::clamp ((int)here.y, 0, i.h - 1), n = 19; const float z = std::round (8 * s), side = z * n, foot = 32 * s;
	const Box m = screenBox (); float l = mx + 22 * s, t = my + 22 * s;
	if (l + side + 2 > (float)m.right ()) l = mx - 22 * s - side;
	if (t + side + foot + 2 > (float)m.bottom ()) t = my - 22 * s - side - foot;
	l = std::round (l); t = std::round (t);
	c.fill (rect (l - 1, t - 1, side + 2, side + foot + 2), colour::bg);
	if (shown) { const auto to = rect (l, t, side, side); D2D1_RECT_F from = rect ((float)(x - n / 2), (float)(y - n / 2), (float)n, (float)n); const D2D1_RECT_F ok {std::max (0.f, from.left), std::max (0.f, from.top), std::min ((float)i.w, from.right), std::min ((float)i.h, from.bottom)}; const D2D1_RECT_F at {to.left + (ok.left - from.left) * z, to.top + (ok.top - from.top) * z, to.right - (from.right - ok.right) * z, to.bottom - (from.bottom - ok.bottom) * z}; c.rt->DrawBitmap (shown.p, &at, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, &ok); }
	for (int j = 1; j < n; j++) { c.fill (rect (l + (float)j * z, t, 1, side), 0, 0.22f); c.fill (rect (l, t + (float)j * z, side, 1), 0, 0.22f); }
	c.frame (rect (l + (float)(n / 2) * z - s, t + (float)(n / 2) * z - s, z + 1 + 2 * s, z + 1 + 2 * s), colour::red, 2 * s);
	c.frame (rect (l - 1, t - 1, side + 2, side + foot + 2), colour::strong); c.fill (rect (l, t + side, side, 1), colour::line);
	const uint32_t p = i.at (x, y); const auto sw = rect (l + 8 * s, t + side + 9 * s, 14 * s, 14 * s); c.fill (sw, p & 0xFFFFFF); c.frame (sw, colour::strong);
	const auto line = rect (l + 29 * s, t + side, side - 37 * s, foot); c.text (note.empty () ? hexOf (p) : note, line, 12 * s, colour::text, true);
	if (note.empty ()) c.text (dropping ? L"Click" : L"C: copy", line, 12 * s, colour::muted, false, Side::right);
}
void Overlay::paintPick (Canvas& c)
{
	std::wstring name; const Box b = snap (&name); const auto r = rect (b); const float W = (float)view.w, H = (float)view.h;
	c.fill ({0, 0, W, r.top}, 0x060809, 0.58f); c.fill ({0, r.bottom, W, H}, 0x060809, 0.58f); c.fill ({0, r.top, r.left, r.bottom}, 0x060809, 0.58f); c.fill ({r.right, r.top, W, r.bottom}, 0x060809, 0.58f);
	c.frame (r, colour::red, 2 * s);
	const Box m = screenBox (); const float bar = 42 * s;
	struct Mode { const wchar_t* name; std::function<void ()> go; const wchar_t* tip; bool on; };
	std::vector<Mode> modes {{L"Area", [this] { whole = false; redraw (); }, L"Drag a box, or click a window", !whole}, {L"Screen", [this] { whole = true; begin (screenBox (), L"Screen"); redraw (); }, L"All of this screen", false}};
	if (last.w > 0) modes.push_back ({L"Last area", [this] { begin (last, L"Area"); redraw (); }, L"The same box as last time", false});
	modes.push_back ({L"Timer", [this] { const auto go = out.timer; close (); if (go) go (); }, L"Again in 3 seconds", false});
	const std::wstring hint = L"Drag a box, or click a window"; float total = 0; std::vector<float> w; for (const auto& o : modes) { w.push_back (c.width (o.name, 12 * s, true) + 32 * s); total += w.back (); }
	total += c.width (hint, 12 * s) + 32 * s; float x = std::round ((float)m.x + ((float)m.w - total) / 2); const float y = (float)m.y + 22 * s; const auto all = rect (x, y, std::round (total), bar);
	const bool onBar = over (all);
	if (!onBar && mx >= 0)
	{
		c.fill (rect (mx, (float)m.y, 1, (float)m.h), 0xFFFFFF, 0.45f); c.fill (rect ((float)m.x, my, (float)m.w, 1), 0xFFFFFF, 0.45f);
		const std::wstring t = drag == Drag::area ? L"" : name + L" \u00B7 " + sizeOf (b);
		if (!t.empty ()) { const float tw = c.width (t, 12 * s, true) + 18 * s, th = 26 * s; const float ty = r.top - th < (float)m.y ? r.top + 2 * s : r.top - th; const auto q = rect (std::min (r.left, (float)m.right () - tw), ty, tw, th); c.fill (q, colour::red); c.text (t, q, 12 * s, colour::bg, true, Side::middle); }
	}
	c.fill (all, colour::bg);
	for (size_t i = 0; i < modes.size (); i++) { const auto q = rect (x, y, w[i], bar); if (modes[i].on) c.fill (q, colour::text); else if (over (q)) c.fill (q, 0x2A2A28); c.text (modes[i].name, q, 12 * s, modes[i].on ? colour::bg : colour::text, true, Side::middle); x += w[i]; c.fill (rect (x - 1, y, 1, bar), colour::line); hit (q, modes[i].go, modes[i].tip); }
	const auto rest = rect (x, y, all.right - x, bar); c.text (hint, rest, 12 * s, colour::muted, false, Side::middle); hit (rest, nullptr);
	c.frame (all, colour::strong);
	if (look.magnifier && !onBar && mx >= 0) magnifier (c);
}
void Overlay::paintEdit (Canvas& c)
{
	const auto r = onScreen (sel); const float W = still ? (float)screenBox ().w : (float)view.w, H = still ? (float)screenBox ().h : (float)view.h; const float dim = still ? 0.f : 0.58f;
	if (dim > 0) { c.fill ({0, 0, W, r.top}, 0x060809, dim); c.fill ({0, r.bottom, W, H}, 0x060809, dim); c.fill ({0, r.top, r.left, r.bottom}, 0x060809, dim); c.fill ({r.right, r.top, W, r.bottom}, 0x060809, dim); }
	c.rt->PushAxisAlignedClip (&r, D2D1_ANTIALIAS_MODE_ALIASED);
	D2D1_MATRIX_3X2_F m {k, 0, 0, k, (float)view.x, (float)view.y}; const D2D1_MATRIX_3X2_F one {1, 0, 0, 1, 0, 0}; c.rt->SetTransform (&m);
	for (size_t i = 0; i < list.size (); i++) draw (c, list[i], *hidden, (int)i == typing ? (int)caret : -1);
	if (making) draw (c, *making, *hidden);
	if (typing >= 0 || (picked >= 0 && look.tool == Tool::move && picked < (int)list.size ())) { auto q = list[(size_t)(typing >= 0 ? typing : picked)].bounds (); const float g = 4 * s / k; c.frame ({q.left - g, q.top - g, q.right + g, q.bottom + g}, colour::white, 1 / k, 0.8f); }
	c.rt->SetTransform (&one); c.rt->PopAxisAlignedClip ();
	c.frame ({r.left - 1, r.top - 1, r.right + 1, r.bottom + 1}, colour::red, std::max (1.f, std::floor (s)));
	if (!still) for (int h = -1; h <= 1; h++) for (int v = -1; v <= 1; v++) if (h || v) { const float g = std::round (11 * s), x = std::round (r.left + (r.right - r.left) * (float)(h + 1) / 2 - g / 2), y = std::round (r.top + (r.bottom - r.top) * (float)(v + 1) / 2 - g / 2); c.fill (rect (x, y, g, g), colour::white); c.frame (rect (x, y, g, g), colour::red, 2 * s); }
	const Box sb = screenBox (); const std::wstring t = sizeOf (sel); const float tw = c.width (t, 12 * s, true) + 18 * s, th = 26 * s; const auto q = rect (r.left, r.top - th - 6 * s < (float)sb.y ? r.top + 10 * s : r.top - th - 6 * s, tw, th);
	c.fill (q, colour::bg); c.frame (q, colour::strong); c.text (t, q, 12 * s, colour::text, true, Side::middle);
	if (dropping) { magnifier (c); return; }
	if (drag == Drag::none || drag == Drag::ink || drag == Drag::shape || drag == Drag::shade || drag == Drag::hue) toolbar (c);
}
void Overlay::toolbar (Canvas& c)
{
	const Box m = screenBox (); const auto r = onScreen (sel); const float b = std::round (40 * s), h = std::round (46 * s), copy = std::round (76 * s);
	const float w = b * 16 + copy, full = h; float y = r.bottom + 14 * s;
	if (y + full > (float)m.bottom () - 6 * s) y = r.top - 14 * s - full - 32 * s >= (float)m.y ? r.top - 40 * s - full : std::min (r.bottom, (float)m.bottom ()) - full - 52 * s; // under it, over it, or inside
	const float x = std::round (std::clamp ((r.left + r.right - w) / 2, (float)m.x + 12 * s, std::max ((float)m.x + 12 * s, (float)m.right () - w - 12 * s))); y = std::round (std::max (y, (float)m.y + 8 * s));
	const auto all = rect (x, y, w, h); c.fill (all, colour::bg); hit (all, nullptr);
	float at = x; const auto line = [&] { c.fill (rect (at, y, 1, h), colour::line); };
	for (const auto& t : TOOLS) { button (c, rect (at, y, b, h), t.icon, look.tool == t.t, true, [this, t] { endTyping (); if (mixing) mix (false); look.tool = t.t; picked = -1; redraw (); }, std::wstring (t.name) + L" (" + t.key + L")" + (*t.hint ? L" \u00B7 " + std::wstring (t.hint) : L"")); if (t.gap) line (); at += b; }
	button (c, rect (at, y, b, h), L"M8 5L4 9l4 4M4 9h10C16.76 9 19 11.24 19 14C19 16.76 16.76 19 14 19H9", false, !back.empty (), [this] { undo (); }, L"Undo (Ctrl+Z)"); line (); at += b;
	button (c, rect (at, y, b, h), L"M16 5l4 4l-4 4M20 9H10C7.24 9 5 11.24 5 14C5 16.76 7.24 19 10 19h5", false, !forth.empty (), [this] { redo (); }, L"Redo (Ctrl+Y)"); at += b;
	button (c, rect (at, y, b, h), L"M9 3h6l-1 7l4 4H6l4-4zM12 14v7", false, true, [this] { finish (Then::pin); }, L"Pin on top (F3)"); line (); at += b;
	button (c, rect (at, y, b, h), L"M4 4h13l3 3v13H4zM8 4v5h7V4M8 20v-7h8v7", false, true, [this] { finish (Then::save); }, L"Save (Ctrl+S)"); at += b;
	button (c, rect (at, y, b, h), L"M6 6l12 12M18 6L6 18", false, true, [this] { close (); }, L"Close (Esc)"); at += b;
	const auto go = rect (at, y, x + w - at, h); c.fill (go, over (go) ? 0xFF5046 : colour::red); c.text (L"COPY", go, 13 * s, colour::bg, true, Side::middle); hit (go, [this] { finish (Then::copy); }); if (over (go)) { tip = L"Copy (Enter)"; tipAt = go; }
	c.frame (all, colour::strong);

	// Colours and thickness stand beside the box: on its left, else its right, else just inside it. Clear of the tools either way.
	const Shape* mine = chosen (); const ToolInfo& t = infoOf (mine ? mine->t : look.tool); if (!t.coloured && !t.sized) { mixing = false; return; } // (something you've drawn and clicked can still be changed)
	const uint32_t rgbNow = mine ? mine->c : look.c; const int sizeNow = mine ? mine->size : look.size;
	const float cell = 30 * s, sw = std::round (22 * s), pad = 5 * s, cw = std::round (cell * 2 + pad * 2), away = 14 * s, third = (cw - 2) / 3; const size_t rows = std::size (COLOURS) / 2, own = 1 + look.own.size (), ownRows = (own + 1) / 2;
	const float len = std::round (pad * 2 + cell * (float)(rows + ownRows) + pad * 2 + 1 + (t.sized ? pad * 2 + 1 + cell : 0));
	const bool onLeft = r.left - away - cw >= (float)m.x + 6 * s, onRight = !onLeft && r.right + away + cw <= (float)m.right () - 6 * s;
	const float cx = std::round (onLeft ? r.left - away - cw : onRight ? r.right + away : std::max (r.left, (float)m.x) + away); float cy = r.top + (onLeft || onRight ? 0 : 42 * s);
	const float lo = (float)m.y + 8 * s, hi = (float)m.bottom () - 8 * s - len; cy = std::clamp (cy, lo, std::max (lo, hi));
	if (cx < x + w + pad && cx + cw > x - pad && cy < y + h + pad && cy + len > y - pad) { const float over_ = y - pad - len, under_ = y + h + pad; cy = over_ >= lo ? over_ : under_ <= hi ? under_ : cy; }
	cy = std::round (cy); const auto col = rect (cx, cy, cw, len); c.fill (col, colour::bg); hit (col, nullptr); float oy = cy + pad;
	const auto say = [&] (const std::wstring& n, D2D1_RECT_F q) { tip = n; tipAt = q; tipSide = onLeft ? -1 : 1; }; const auto cellAt = [&] (size_t i) { return rect (cx + pad + cell * (float)(i % 2), oy + cell * (float)(i / 2), cell, cell); }; const auto rule = [&] { oy += pad; c.fill (rect (cx, std::round (oy), cw, 1), colour::line); oy += pad + 1; };
	const auto swatch = [&] (D2D1_RECT_F q, uint32_t rgb, const std::wstring& name)
	{
		const auto in_ = rect (std::round (q.left + (cell - sw) / 2), std::round (q.top + (cell - sw) / 2), sw, sw); const float g = std::round (3 * s); c.fill (in_, rgb); c.frame (in_, colour::strong);
		if (rgbNow == rgb) c.frame ({in_.left - g, in_.top - g, in_.right + g, in_.bottom + g}, colour::white, std::max (1.f, std::round (2 * s)));
		if (over (q)) say (name, q);
		hit (q, [this, rgb] { if (mixing) mix (false); colourIn (rgb); });
	};
	for (size_t i = 0; i < std::size (COLOURS); i++) swatch (cellAt (i), COLOURS[i].second, COLOURS[i].first);
	oy += cell * (float)rows; rule ();
	{ const auto q = cellAt (0); if (mixing) c.fill (q, colour::line); else if (over (q)) c.fill (q, 0x2A2A28); c.icon (L"M12 4v16M4 12h16", q, 17 * s, colour::text); if (over (q) && !mixing) say (L"Your own colour", q); hit (q, [this] { mix (!mixing); }); }
	for (size_t i = 0; i < look.own.size (); i++) swatch (cellAt (i + 1), look.own[i], hexOf (look.own[i]));
	const float ownY = oy; oy += cell * (float)ownRows;
	if (t.sized)
	{
		rule ();
		for (int i = 0; i < 3; i++)
		{
			const auto q = rect (cx + 1 + third * (float)i, oy, third, cell); if (sizeNow == i) c.fill (q, colour::line); else if (over (q)) c.fill (q, 0x2A2A28);
			const float d = (i == 0 ? 4.f : i == 1 ? 8.f : 13.f) * s / 2; const D2D1_ELLIPSE e {{(q.left + q.right) / 2, (q.top + q.bottom) / 2}, d, d}; c.rt->FillEllipse (&e, c.brush (colour::text).p);
			if (over (q)) say (i == 0 ? L"Thin" : i == 1 ? L"Medium" : L"Thick", q);
			hit (q, [this, i] { look.size = i; if (Shape* n = chosen ()) if (n->size != i) { if (typing < 0) remember (); chosen ()->size = i; } redraw (); });
		}
	}
	c.frame (col, colour::strong);
	if (mixing) panel (c, col.left, col.right, ownY, onLeft);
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
	c.fill (drop, over (drop) ? 0x2A2A28 : colour::bg); c.frame (drop, colour::strong); c.text (L"From the screen", drop, 12 * s, colour::text, true, Side::middle); hit (drop, [this] { dropping = true; redraw (); });
	c.fill (ok, colour::text); c.text (L"Done", ok, 12 * s, colour::bg, true, Side::middle); hit (ok, [this] { mix (false); }); c.frame (all, colour::strong);
}
void Overlay::paint (Canvas& c)
{
	if (!still) s = phase == Phase::pick ? shot.desk.monitorAt ((int)mx, (int)my).scale : shot.desk.monitorAt (sel.x + sel.w / 2, sel.y + sel.h / 2).scale; // (screens can be scaled differently)
	tip.clear (); tipSide = 0; if (!shown) shown = c.bitmap (*shot.desk.image);
	if (still) { const D2D1_COLOR_F f {0.06f, 0.06f, 0.06f, 1}; c.rt->Clear (&f); }
	if (shown) { const auto r = rect (view); c.rt->DrawBitmap (shown.p, &r, 1, k == 1 ? D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr); }
	if (phase == Phase::pick) paintPick (c); else paintEdit (c);
	if (!tip.empty () && drag == Drag::none) { const float w = c.width (tip, 12 * s) + 16 * s, h = 26 * s; const Box m = screenBox (); float x = std::clamp ((tipAt.left + tipAt.right - w) / 2, (float)m.x + 4, (float)m.right () - w - 4), y = tipAt.top - h - 6 * s; if (tipSide) { x = tipSide < 0 ? tipAt.left - w - 6 * s : tipAt.right + 6 * s; y = (tipAt.top + tipAt.bottom - h) / 2; if (x < (float)m.x) x = tipAt.right + 6 * s; if (x + w > (float)m.right ()) x = tipAt.left - w - 6 * s; } const auto q = rect (std::round (x), std::round (y), std::round (w), std::round (h)); c.fill (q, colour::text); c.text (tip, q, 12 * s, colour::bg, false, Side::middle); }
}
bool Overlay::message (UINT m, WPARAM w, LPARAM l, LRESULT& r)
{
	r = 0;
	switch (m)
	{
		case WM_RBUTTONDOWN: if (dropping) { dropping = false; redraw (); } else if (phase == Phase::pick || still) close (); else again (); return true;
		case WM_MBUTTONDOWN: return true;
		case WM_MOUSEWHEEL: wheel (GET_WHEEL_DELTA_WPARAM (w) > 0 ? 1 : -1); return true;
		case WM_KEYDOWN: key ((UINT)w, GetKeyState (VK_CONTROL) < 0, shiftDown ()); return true;
		case WM_CHAR: if (GetKeyState (VK_CONTROL) >= 0 || GetKeyState (VK_MENU) < 0) type ((wchar_t)w); return true; // (Ctrl and Alt together type some letters)
		case WM_LBUTTONDBLCLK: if (phase == Phase::edit && look.tool == Tool::move && !under () && !mixing && picked < 0 && in (onScreen (sel), mx, my)) { finish (Then::copy); return true; } return false;
		case WM_ACTIVATE: if (LOWORD (w) != WA_INACTIVE) SetFocus (hwnd); return false;
		case WM_DISPLAYCHANGE: if (hwnd) close (); return true;
		case WM_SETCURSOR:
			if (LOWORD (l) == HTCLIENT)
			{
				LPCWSTR id = IDC_CROSS;
				if (const Hit* q = under (); q && !q->drag) id = IDC_ARROW;
				else if (phase == Phase::edit)
				{
					const auto q = onScreen (sel); const float g = 9 * s, cx = (q.left + q.right) / 2, cy = (q.top + q.bottom) / 2; const bool inside = in (q, mx, my);
					const int h = std::abs (mx - q.left) <= g ? -1 : std::abs (mx - q.right) <= g ? 1 : 0, v = std::abs (my - q.top) <= g ? -1 : std::abs (my - q.bottom) <= g ? 1 : 0;
					if (!still && h && v) id = h == v ? IDC_SIZENWSE : IDC_SIZENESW;
					else if (!still && h && std::abs (my - cy) <= g) id = IDC_SIZEWE;
					else if (!still && v && std::abs (mx - cx) <= g) id = IDC_SIZENS;
					else if (inside && look.tool == Tool::move) id = IDC_SIZEALL;
					else if (inside && look.tool == Tool::text) id = IDC_IBEAM;
				}
				SetCursor (LoadCursorW (nullptr, id)); r = TRUE; return true;
			}
			return false;
		default: return false;
	}
}
} // namespace nabbshot
