// Stickers: Windows' emoji, a few drawn ones in any colour, and your own pictures. And the shapes a shot can be cut out in.
#include "ink.h"
#include <map>

namespace nabbshot
{
// ---------- Stickers ----------
static const Image& pictureOf (const std::wstring& file) // your own, read once and not kept bigger than it needs to be
{
	static auto& all = *new std::map<std::wstring, Image>; const auto i = all.find (file); if (i != all.end ()) return i->second; if (all.size () > 40) all.clear ();
	Image p = decode (readFile (file), true); const int most = std::max (p.w, p.h); if (most > 900) { const int n = (most + 899) / 900; Image o (p.w / n, p.h / n); for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) { uint32_t s[4] {}; for (int b = 0; b < n; b++) for (int a = 0; a < n; a++) { const uint32_t q = p.at (x * n + a, y * n + b), t = q >> 24; s[3] += t; for (int c = 0; c < 3; c++) s[c] += ((q >> (8 * c)) & 255) * t; } uint32_t q = (s[3] / (uint32_t)(n * n)) << 24; if (s[3]) for (int c = 0; c < 3; c++) q |= (s[c] / s[3]) << (8 * c); o.at (x, y) = q; } p = std::move (o); }
	for (auto& q : p.px) { const uint32_t t = q >> 24; uint32_t o = t << 24; for (int c = 0; c < 24; c += 8) o |= ((q >> c) & 255) * t / 255 << c; q = o; } // (how the graphics card wants see-through ones)
	return all[file] = std::move (p);
}
Pt stickerSize (const Shape& s)
{
	const float h = s.size * s.k; if (s.text.size () > 1 && s.text[0] == L'@') { const Image& p = pictureOf (s.text.substr (1)); return p ? Pt {h * (float)p.w / (float)p.h, h} : Pt {h, h}; }
	if (s.text == L"*new" || s.text == L"*wow" || s.text == L"*fix" || s.text == L"*done" || s.text == L"*line") return {h * 1.6f, h};
	return {h, h};
}
const std::vector<const wchar_t*>& drawnStickers () { static const std::vector<const wchar_t*> v {L"*tick", L"*cross", L"*bang", L"*query", L"*star", L"*heart", L"*bolt", L"*point", L"*ring", L"*line", L"*new", L"*wow", L"*fix", L"*done"}; return v; }
static std::vector<Pt> round_ (float r, int n, float in = 1, float from = -1.570796f) { std::vector<Pt> v; for (int i = 0; i < n; i++) { const float t = from + 6.283185f * (float)i / (float)n, q = i % 2 ? r * in : r; v.push_back ({q * std::cos (t), q * std::sin (t)}); } return v; }
void sticker (Canvas& c, const Shape& s)
{
	const Pt z = stickerSize (s); const float u = z.y / 24; D2D1_MATRIX_3X2_F was; c.rt->GetTransform (&was); const float C = std::cos (s.turn), S = std::sin (s.turn), x = s.a ().x, y = s.a ().y; // drawn around the middle, then turned and put in its place
	const D2D1_MATRIX_3X2_F m {C * was._11 + S * was._21, C * was._12 + S * was._22, -S * was._11 + C * was._21, -S * was._12 + C * was._22, x * was._11 + y * was._21 + was._31, x * was._12 + y * was._22 + was._32}; c.rt->SetTransform (&m);
	const auto full = rect (-z.x / 2, -z.y / 2, z.x, z.y);
	if (s.text.size () > 1 && s.text[0] == L'@')
	{
		const Image& p = pictureOf (s.text.substr (1)); if (p) { Com<ID2D1Bitmap> b; D2D1_BITMAP_PROPERTIES q {}; q.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}; q.dpiX = q.dpiY = 96; if (SUCCEEDED (c.rt->CreateBitmap ({(UINT32)p.w, (UINT32)p.h}, p.px.data (), (UINT32)p.w * 4, &q, b.put ()))) c.rt->DrawBitmap (b.p, &full, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr); }
		else { c.frame (full, colour::text, 2 * u); c.icon (L"M5 5l14 14M19 5L5 19", full, z.y * 0.6f, colour::text); } // (it's been moved or deleted)
	}
	else if (!s.text.empty () && s.text[0] == L'*')
	{
		const int bright = (int)((s.c >> 16) & 255) * 3 + (int)((s.c >> 8) & 255) * 6 + (int)(s.c & 255); const uint32_t on = bright > 1250 ? colour::ink : colour::white; const auto ink = c.brush (s.c), top = c.brush (on), rim = c.brush (colour::white), dark = c.brush (0, 0.28f); const std::wstring n = s.text.substr (1);
		static auto* const e = new Com<ID2D1StrokeStyle>; if (!*e) { D2D1_STROKE_STYLE_PROPERTIES p {}; p.startCap = p.endCap = p.dashCap = D2D1_CAP_STYLE_ROUND; p.lineJoin = D2D1_LINE_JOIN_ROUND; p.miterLimit = 10; Ui::get ().d2d->CreateStrokeStyle (&p, nullptr, 0, e->put ()); }
		const auto body = [&] (std::vector<Pt> v) { for (auto& p : v) { p.x *= u; p.y *= u; } if (const auto g = path (v, true)) { D2D1_MATRIX_3X2_F low = m; low._31 += 0.7f * u * was._11; low._32 += 0.9f * u * was._11; c.rt->SetTransform (&low); c.rt->DrawGeometry (g.p, dark.p, 2.6f * u, e->p); c.rt->FillGeometry (g.p, dark.p); c.rt->SetTransform (&m); c.rt->DrawGeometry (g.p, rim.p, 2.4f * u, e->p); c.rt->FillGeometry (g.p, ink.p); } };
		const auto line = [&] (const std::vector<std::vector<Pt>>& all, ID2D1Brush* b, float w) { for (auto v : all) { for (auto& p : v) { p.x *= u; p.y *= u; } if (const auto g = path (v, false)) c.rt->DrawGeometry (g.p, b, w * u, e->p); } };
		const auto say = [&] (const wchar_t* t, float size, uint32_t col) { c.text (t, {full.left - z.x, full.top, full.right + z.x, full.bottom}, size * u, col, true, Side::middle, true); };
		const auto box = [] (float w, float h) { return std::vector<Pt> {{-w, -h}, {w, -h}, {w, h}, {-w, h}}; };
		if (n == L"tick") { body (round_ (10, 48)); line ({{{-4.6f, 0.4f}, {-1.4f, 3.8f}, {5, -3.6f}}}, top.p, 2.6f); }
		else if (n == L"cross") { body (round_ (10, 48)); line ({{{-3.7f, -3.7f}, {3.7f, 3.7f}}, {{3.7f, -3.7f}, {-3.7f, 3.7f}}}, top.p, 2.6f); }
		else if (n == L"bang") { body ({{0, -10}, {10.6f, 8.8f}, {-10.6f, 8.8f}}); line ({{{0, -3.4f}, {0, 2.2f}}, {{0, 5.6f}, {0.01f, 5.6f}}}, top.p, 2.4f); }
		else if (n == L"query") { body (round_ (10, 48)); say (L"?", 13, on); }
		else if (n == L"star") { auto v = round_ (10.6f, 10, 0.46f); for (auto& p : v) p.y += 0.8f; body (v); }
		else if (n == L"heart") { std::vector<Pt> v; for (int i = 0; i < 60; i++) { const float t = 6.283185f * (float)i / 60, q = std::sin (t); v.push_back ({q * q * q * 10.4f, -(13 * std::cos (t) - 5 * std::cos (2 * t) - 2 * std::cos (3 * t) - std::cos (4 * t)) * 0.65f - 0.6f}); } body (v); }
		else if (n == L"bolt") body ({{2.6f, -10.4f}, {-7, 1.6f}, {-1, 1.6f}, {-2.8f, 10.4f}, {7, -2.6f}, {0.9f, -2.6f}});
		else if (n == L"point") body ({{10.4f, 0}, {1.4f, -8.4f}, {1.4f, -3.6f}, {-10.2f, -3.6f}, {-10.2f, 3.6f}, {1.4f, 3.6f}, {1.4f, 8.4f}});
		else if (n == L"ring") { std::vector<Pt> v; for (int i = 0; i <= 80; i++) { const float t = -2.1f + 7.1f * (float)i / 80, r = 9.2f + 0.9f * std::sin (t * 1.7f + 1) + (float)i * 0.012f; v.push_back ({r * 1.06f * std::cos (t), r * 0.92f * std::sin (t)}); } line ({v}, ink.p, 1.9f); } // (as if by hand)
		else if (n == L"line") { std::vector<Pt> v; for (int i = 0; i <= 60; i++) { const float t = (float)i / 60; v.push_back ({-17 + 34 * t, 1.6f * std::sin (t * 5.2f) - 2.4f * t}); } std::vector<Pt> w; for (int i = 0; i <= 40; i++) { const float t = (float)i / 40; w.push_back ({15 - 26 * t, 3.8f + 1.1f * std::sin (t * 4) + 1.4f * t}); } line ({v, w}, ink.p, 2); }
		else if (n == L"new") { auto v = round_ (11, 36, 0.86f); for (auto& p : v) p.x *= 1.58f; body (v); say (L"NEW", 6.4f, on); }
		else if (n == L"wow") { std::vector<Pt> v; for (int i = 0; i < 56; i++) { const float t = 1.95f + 6.283185f * (float)i / 56 * 0.93f; v.push_back ({17.2f * std::cos (t), -1.6f + 8.6f * std::sin (t)}); } v.push_back ({-9.6f, 11}); body (v); say (L"WOW", 5.8f, on); }
		else if (n == L"fix") { body ({{-10, -7.4f}, {17, -7.4f}, {17, 7.4f}, {-10, 7.4f}, {-17, 0}}); const D2D1_ELLIPSE e {{-10.4f * u, 0}, 1.7f * u, 1.7f * u}; c.rt->FillEllipse (&e, top.p); c.text (L"FIX", {full.left + 12.4f * u, full.top, full.right + z.x, full.bottom}, 7 * u, on, true, Side::left, true); }
		else if (n == L"done") { for (const float i : {0.f, 2.f}) { auto v = box (17.4f - i, 8.6f - i); v.push_back (v[0]); line ({v}, ink.p, i > 0 ? 0.6f : 1.5f); } say (L"Done", 6.2f, s.c); }
	}
	else // an emoji, as Windows draws it
	{
		auto& ui = Ui::get (); Com<IDWriteTextLayout> l; if (IDWriteTextFormat* f = ui.format (L"Segoe UI Emoji", z.y * 0.74f, false, false)) if (SUCCEEDED (ui.dw->CreateTextLayout (s.text.c_str (), (UINT32)s.text.size (), f, 1e4f, 1e4f, l.put ())))
		{
			l->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_LEADING); l->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_NEAR); DWRITE_TEXT_METRICS q {}; l->GetMetrics (&q); const auto b = c.brush (s.c); c.rt->DrawTextLayout ({-q.widthIncludingTrailingWhitespace / 2, -q.height / 2}, l.p, b.p, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
		}
	}
	c.rt->SetTransform (&was);
}

// ---------- Shapes to cut a shot out in ----------
static std::vector<Pt> corners (Cut cut, const std::vector<Pt>& free, float w, float h) // each 0 to 1
{
	std::vector<Pt> v; const auto fill = [&] { float l = 9, t = 9, r = -9, b = -9; for (const auto& p : v) { l = std::min (l, p.x); r = std::max (r, p.x); t = std::min (t, p.y); b = std::max (b, p.y); } for (auto& p : v) p = {(p.x - l) / (r - l), (p.y - t) / (b - t)}; }; // (it reaches every side of the box)
	switch (cut)
	{
		case Cut::round: { const float r = std::min (w, h) * 0.12f; for (int k = 0; k < 4; k++) for (int i = 0; i <= 12; i++) { const float t = 1.570796f * ((float)k + 2 + (float)i / 12), cx = k == 1 || k == 2 ? w - r : r, cy = k > 1 ? h - r : r; v.push_back ({(cx + r * std::cos (t)) / w, (cy + r * std::sin (t)) / h}); } return v; }
		case Cut::circle: for (int i = 0; i < 180; i++) { const float t = 6.283185f * (float)i / 180; v.push_back ({0.5f + 0.5f * std::cos (t), 0.5f + 0.5f * std::sin (t)}); } return v;
		case Cut::star: v = round_ (1, 10, 0.45f); fill (); return v;
		case Cut::heart: for (int i = 0; i < 160; i++) { const float t = 6.283185f * (float)i / 160, q = std::sin (t); v.push_back ({16 * q * q * q, -(13 * std::cos (t) - 5 * std::cos (2 * t) - 2 * std::cos (3 * t) - std::cos (4 * t))}); } fill (); return v;
		case Cut::hexagon: return {{0.25f, 0}, {0.75f, 0}, {1, 0.5f}, {0.75f, 1}, {0.25f, 1}, {0, 0.5f}};
		case Cut::triangle: return {{0.5f, 0}, {1, 1}, {0, 1}};
		case Cut::diamond: return {{0.5f, 0}, {1, 0.5f}, {0.5f, 1}, {0, 0.5f}};
		case Cut::free: return free;
		default: return {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
	}
}
Com<ID2D1PathGeometry> cutPath (Cut cut, const std::vector<Pt>& free, D2D1_RECT_F r, bool around)
{
	Com<ID2D1PathGeometry> g; Com<ID2D1GeometrySink> k; auto v = corners (cut, free, std::max (1.f, r.right - r.left), std::max (1.f, r.bottom - r.top)); if (v.size () < 3 || FAILED (Ui::get ().d2d->CreatePathGeometry (g.put ())) || FAILED (g->Open (k.put ()))) return {}; k->SetFillMode (around ? D2D1_FILL_MODE_ALTERNATE : D2D1_FILL_MODE_WINDING);
	const auto put = [&] (const std::vector<Pt>& q) { for (size_t i = 0; i < q.size (); i++) { const D2D1_POINT_2F p {r.left + q[i].x * (r.right - r.left), r.top + q[i].y * (r.bottom - r.top)}; if (i) k->AddLine (p); else k->BeginFigure (p, D2D1_FIGURE_BEGIN_FILLED); } k->EndFigure (D2D1_FIGURE_END_CLOSED); }; if (around) put ({{0, 0}, {1, 0}, {1, 1}, {0, 1}}); put (v); k->Close (); return g;
}
Mask maskOf (Cut cut, const std::vector<Pt>& free, int w, int h)
{
	Mask m {w, h, std::vector<uint8_t> ((size_t)w * h, 255)}; if (cut == Cut::box) return m; const Image i = picture (w, h, [&] (Canvas& c) { if (const auto g = cutPath (cut, free, rect (0, 0, (float)w, (float)h))) c.rt->FillGeometry (g.p, c.brush (0xFFFFFF).p); }); if ((int64_t)i.px.size () == (int64_t)w * h) for (size_t n = 0; n < m.a.size (); n++) m.a[n] = (uint8_t)(i.px[n] & 255); return m;
}
void cutOut (Image& i, const Mask& m) { if (m.w != i.w || m.h != i.h) return; for (size_t n = 0; n < i.px.size (); n++) i.px[n] = m.a[n] ? (i.px[n] & 0xFFFFFF) | (uint32_t)m.a[n] << 24 : 0; }
} // namespace nabbshot
