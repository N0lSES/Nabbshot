#include "ink.h"

namespace nabbshot
{
Com<IDWriteTextLayout> layout (const Shape& s)
{
	Com<IDWriteTextLayout> l; auto& u = Ui::get (); IDWriteTextFormat* f = u.format (false, s.letters (), true); if (!f) return l;
	f->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_LEADING);
	if (SUCCEEDED (u.dw->CreateTextLayout (s.text.c_str (), (UINT32)s.text.size (), f, 1e5f, 1e5f, l.put ()))) l->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
	return l;
}
D2D1_RECT_F Shape::bounds () const
{
	if (t == Tool::step) return rect (a ().x - 14 * k, a ().y - 14 * k, 28 * k, 28 * k);
	if (t == Tool::text) { DWRITE_TEXT_METRICS m {}; if (const auto l = layout (*this)) l->GetMetrics (&m); return rect (a ().x, a ().y, std::max (m.widthIncludingTrailingWhitespace, 10 * k), std::max (m.height, letters () * 1.4f)); }
	D2D1_RECT_F r {a ().x, a ().y, a ().x, a ().y};
	for (const auto& p : pts) { r.left = std::min (r.left, p.x); r.top = std::min (r.top, p.y); r.right = std::max (r.right, p.x); r.bottom = std::max (r.bottom, p.y); }
	if (t == Tool::zoom) { const float z = bubble (), q = z / zoom; return {std::min (a ().x - q, b ().x - z), std::min (a ().y - q, b ().y - z), std::max (a ().x + q, b ().x + z), std::max (a ().y + q, b ().y + z)}; }
	if (bend.x || bend.y) { const Pt m = middle (); r.left = std::min (r.left, m.x); r.top = std::min (r.top, m.y); r.right = std::max (r.right, m.x); r.bottom = std::max (r.bottom, m.y); }
	const float w = t == Tool::blur || t == Tool::pix || t == Tool::spot || t == Tool::cut || t == Tool::said ? 0 : stroke () / 2 + (t == Tool::ruler ? 9 : 3) * k;
	return {r.left - w, r.top - w, r.right + w, r.bottom + w};
}

static float away (Pt p, Pt a, Pt b) { const float dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy, t = l > 0 ? std::clamp (((p.x - a.x) * dx + (p.y - a.y) * dy) / l, 0.f, 1.f) : 0; return std::hypot (p.x - a.x - dx * t, p.y - a.y - dy * t); }
static std::vector<Pt> curve (const Shape& s) // an arrow or line, pulled aside
{
	const Pt a = s.a (), b = s.b (), m {(a.x + b.x) / 2 + s.bend.x * 2, (a.y + b.y) / 2 + s.bend.y * 2}; if (!s.bend.x && !s.bend.y) return {a, b};
	std::vector<Pt> v; for (int i = 0; i <= 48; i++) { const float t = (float)i / 48, u = 1 - t; v.push_back ({u * u * a.x + 2 * u * t * m.x + t * t * b.x, u * u * a.y + 2 * u * t * m.y + t * t * b.y}); }
	return v;
}
bool Shape::touches (Pt p, float g) const
{
	const float w = stroke () / 2 + g; const auto r = bounds (); const float cx = (a ().x + b ().x) / 2, cy = (a ().y + b ().y) / 2, rx = std::abs (b ().x - a ().x) / 2, ry = std::abs (b ().y - a ().y) / 2;
	switch (t)
	{
		case Tool::line: case Tool::arrow: case Tool::pen: case Tool::mark: case Tool::erase: case Tool::ruler: { const auto v = t == Tool::line || t == Tool::arrow ? curve (*this) : pts; if (v.size () == 1) return away (p, v[0], v[0]) <= w; for (size_t i = 1; i < v.size (); i++) if (away (p, v[i - 1], v[i]) <= w) return true; return false; }
		case Tool::box: { const float dx = std::abs (p.x - cx) - rx, dy = std::abs (p.y - cy) - ry; return dx <= w && dy <= w && (dx >= -w || dy >= -w); } // its edge: what's inside can be clicked past it
		case Tool::circle: { const float q = std::hypot ((p.x - cx) / std::max (1.f, rx), (p.y - cy) / std::max (1.f, ry)); return std::abs (q - 1) * std::min (rx, ry) <= w; }
		case Tool::spot: return alt ? in (r, p.x, p.y) : std::hypot ((p.x - cx) / std::max (1.f, rx), (p.y - cy) / std::max (1.f, ry)) <= 1;
		case Tool::zoom: return std::hypot (p.x - b ().x, p.y - b ().y) <= bubble () + g || std::hypot (p.x - a ().x, p.y - a ().y) <= bubble () / zoom + g;
		case Tool::cut: return sides () ? p.x >= r.left && p.x <= r.right : p.y >= r.top && p.y <= r.bottom;
		default: return in (r, p.x, p.y);
	}
}
std::vector<Pt> Shape::handles () const { if (pts.size () != 2 || t == Tool::pen || t == Tool::mark || t == Tool::erase || t == Tool::zoom || t == Tool::cut || t == Tool::said) return {}; std::vector<Pt> v {a (), b ()}; if (t == Tool::line || t == Tool::arrow) v.push_back (middle ()); return v; }
void Shape::pull (size_t h, Pt to) { if (h < 2) pts[h] = to; else { bend = {to.x - (a ().x + b ().x) / 2, to.y - (a ().y + b ().y) / 2}; const float dx = b ().x - a ().x, dy = b ().y - a ().y, l = std::max (1.f, std::hypot (dx, dy)); if (std::abs (bend.x * dy - bend.y * dx) / l < 5 * k) bend = {}; } } // (nearly straight is straight)

static Com<ID2D1StrokeStyle> ends (bool round)
{
	static auto* const s = new Com<ID2D1StrokeStyle>[2]; auto& r = s[round]; // (never let go, like Ui)
	if (!r) { D2D1_STROKE_STYLE_PROPERTIES p {}; p.startCap = p.endCap = p.dashCap = round ? D2D1_CAP_STYLE_ROUND : D2D1_CAP_STYLE_FLAT; p.lineJoin = D2D1_LINE_JOIN_ROUND; p.miterLimit = 10; Ui::get ().d2d->CreateStrokeStyle (&p, nullptr, 0, r.put ()); }
	return r;
}
static Com<ID2D1PathGeometry> path (const std::vector<Pt>& v, bool closed)
{
	Com<ID2D1PathGeometry> g; Com<ID2D1GeometrySink> k; if (v.size () < 2 || FAILED (Ui::get ().d2d->CreatePathGeometry (g.put ())) || FAILED (g->Open (k.put ()))) return {};
	k->BeginFigure ({v[0].x, v[0].y}, closed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW); for (size_t i = 1; i < v.size (); i++) k->AddLine ({v[i].x, v[i].y});
	k->EndFigure (closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN); k->Close (); return g;
}
void draw (Canvas& c, const Shape& s, const Under& under, int caret)
{
	const auto b = c.brush (s.c, s.t == Tool::mark ? 0.42f : 1); if (!b || s.pts.empty ()) return;
	const Pt p = s.a (), q = s.b (); const float w = s.stroke ();
	const D2D1_RECT_F r {std::min (p.x, q.x), std::min (p.y, q.y), std::max (p.x, q.x), std::max (p.y, q.y)};
	switch (s.t)
	{
		case Tool::pen: case Tool::mark:
		{
			Com<ID2D1PathGeometry> g; Com<ID2D1GeometrySink> k; if (FAILED (Ui::get ().d2d->CreatePathGeometry (g.put ())) || FAILED (g->Open (k.put ()))) return;
			k->BeginFigure ({p.x, p.y}, D2D1_FIGURE_BEGIN_HOLLOW);
			if (s.pts.size () < 3) k->AddLine ({q.x + (s.pts.size () == 1 ? 0.01f : 0), q.y});
			else // smoothed: through the middle between each two points
			{
				Pt o = p; for (size_t i = 1; i + 1 < s.pts.size (); i++) { const Pt a = s.pts[i], n = s.pts[i + 1], e {(a.x + n.x) / 2, (a.y + n.y) / 2}; const int steps = std::clamp ((int)(std::hypot (e.x - o.x, e.y - o.y) / 3), 1, 24); for (int j = 1; j <= steps; j++) { const float t = (float)j / (float)steps, u = 1 - t; k->AddLine ({u * u * o.x + 2 * u * t * a.x + t * t * e.x, u * u * o.y + 2 * u * t * a.y + t * t * e.y}); } o = e; }
				k->AddLine ({q.x, q.y});
			}
			k->EndFigure (D2D1_FIGURE_END_OPEN); k->Close (); c.rt->DrawGeometry (g.p, b.p, w, ends (s.t == Tool::pen).p); return;
		}
		case Tool::line: if (const auto g = path (curve (s), false)) c.rt->DrawGeometry (g.p, b.p, w, ends (true).p); return;
		case Tool::arrow:
		{
			auto v = curve (s); float whole = 0; for (size_t i = 1; i < v.size (); i++) whole += std::hypot (v[i].x - v[i - 1].x, v[i].y - v[i - 1].y); if (whole < 1) return;
			const float h = std::min (whole, w * 3 + 7 * s.k), e = h * 0.55f; Pt from = v.front (); // the head points along the last stretch
			while (v.size () > 1 && std::hypot (v.back ().x - q.x, v.back ().y - q.y) < h) { from = v.back (); v.pop_back (); if (std::hypot (v.back ().x - q.x, v.back ().y - q.y) >= h) { const Pt o = v.back (); float lo = 0, hi = 1; for (int i = 0; i < 20; i++) { const float t = (lo + hi) / 2; (std::hypot (o.x + (from.x - o.x) * t - q.x, o.y + (from.y - o.y) * t - q.y) >= h ? lo : hi) = t; } from = {o.x + (from.x - o.x) * lo, o.y + (from.y - o.y) * lo}; v.push_back (from); break; } }
			const float l = std::max (0.01f, std::hypot (q.x - from.x, q.y - from.y)), u = (q.x - from.x) / l, n = (q.y - from.y) / l; v.push_back ({from.x + u, from.y + n});
			if (const auto g = path (v, false)) c.rt->DrawGeometry (g.p, b.p, w, ends (false).p);
			if (const auto g = path ({q, {from.x - n * e, from.y + u * e}, {from.x + n * e, from.y - u * e}}, true)) c.rt->FillGeometry (g.p, b.p);
			return;
		}
		case Tool::box: c.rt->DrawRectangle (&r, b.p, w, ends (true).p); return;
		case Tool::circle: { const D2D1_ELLIPSE e {{(r.left + r.right) / 2, (r.top + r.bottom) / 2}, (r.right - r.left) / 2, (r.bottom - r.top) / 2}; c.rt->DrawEllipse (&e, b.p, w); return; }
		case Tool::step:
		{
			const D2D1_ELLIPSE e {{p.x, p.y}, 14 * s.k, 14 * s.k}; c.rt->FillEllipse (&e, b.p);
			const int bright = (int)((s.c >> 16) & 255) * 3 + (int)((s.c >> 8) & 255) * 6 + (int)(s.c & 255);
			c.text (std::to_wstring (s.n), rect (p.x - 14 * s.k, p.y - 14 * s.k, 28 * s.k, 28 * s.k), (s.n > 99 ? 10.f : 14.f) * s.k, bright > 1250 ? colour::bg : colour::white, true, Side::middle); return;
		}
		case Tool::text:
		{
			const auto l = layout (s); if (!l) return;
			c.rt->DrawTextLayout ({p.x, p.y}, l.p, b.p, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
			if (caret >= 0) { FLOAT x = 0, y = 0; DWRITE_HIT_TEST_METRICS m {}; l->HitTestTextPosition ((UINT32)std::min ((size_t)caret, s.text.size ()), FALSE, &x, &y, &m); c.fill (rect (p.x + x, p.y + y, std::max (1.f, 2 * s.k), m.height > 0 ? m.height : s.letters () * 1.4f), s.c); }
			return;
		}
		case Tool::said:
		{
			c.fill (r, (uint32_t)s.n); const float h = s.zoom * 1.25f; const auto lines = 1 + std::count (s.text.begin (), s.text.end (), L'\n'); float y = (r.top + r.bottom - h * (float)lines) / 2;
			for (size_t i = 0; i <= s.text.size ();) { const size_t e = std::min (s.text.find (L'\n', i), s.text.size ()); c.text (s.text.substr (i, e - i), {r.left, y, r.right + 1000, y + h}, s.zoom, s.c); y += h; i = e + 1; }
			return;
		}
		case Tool::ruler:
		{
			const float dx = q.x - p.x, dy = q.y - p.y, l = std::hypot (dx, dy); if (l < 1) return;
			const float u = dx / l, v = dy / l, e = 8 * s.k, t = std::max (1.5f, w * 0.6f); c.rt->DrawLine ({p.x, p.y}, {q.x, q.y}, b.p, t, ends (false).p);
			for (const Pt& z : {p, q}) c.rt->DrawLine ({z.x - v * e, z.y + u * e}, {z.x + v * e, z.y - u * e}, b.p, t, ends (false).p);
			const std::wstring n = std::to_wstring (std::lround (l)) + L" px"; const float f = 13 * s.k, tw = c.width (n, f, true) + 12 * s.k, th = 22 * s.k; const bool flat = std::abs (dx) >= std::abs (dy);
			const float x = (p.x + q.x) / 2 - tw / 2 + (flat ? 0 : tw / 2 + 12 * s.k), y = (p.y + q.y) / 2 - th / 2 - (flat ? th / 2 + 9 * s.k : 0); const int bright = (int)((s.c >> 16) & 255) * 3 + (int)((s.c >> 8) & 255) * 6 + (int)(s.c & 255);
			c.fill (rect (x, y, tw, th), s.c); c.text (n, rect (x, y, tw, th), f, bright > 1250 ? colour::bg : colour::white, true, Side::middle); return;
		}
		case Tool::zoom:
		{
			const float z = s.bubble (), g = z / s.zoom, l = std::hypot (q.x - p.x, q.y - p.y), t = std::max (1.5f, 2.5f * s.k); const D2D1_ELLIPSE small_ {{p.x, p.y}, g, g}, big {{q.x, q.y}, z, z}; const auto sq = rect (p.x - g, p.y - g, g * 2, g * 2), bq = rect (q.x - z, q.y - z, z * 2, z * 2);
			if (l > g + z * 0.9f) { const float u = (q.x - p.x) / l, v = (q.y - p.y) / l; const auto out = [&] (float r2) { return s.alt ? r2 / std::max (std::abs (u), std::abs (v)) : r2; }; c.rt->DrawLine ({p.x + u * out (g), p.y + v * out (g)}, {q.x - u * out (z), q.y - v * out (z)}, b.p, t); }
			if (s.alt) c.rt->DrawRectangle (&sq, b.p, t); else c.rt->DrawEllipse (&small_, b.p, t);
			c.fill (bq, 0, s.alt ? 1.f : 0.f);
			if (under.bitmap)
			{
				Com<ID2D1BitmapBrush> i; D2D1_BITMAP_BRUSH_PROPERTIES bp {D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, s.zoom >= 4 ? D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_BITMAP_INTERPOLATION_MODE_LINEAR}; D2D1_BRUSH_PROPERTIES br {1, {s.zoom, 0, 0, s.zoom, q.x - (p.x - under.at.x) * s.zoom, q.y - (p.y - under.at.y) * s.zoom}};
				if (SUCCEEDED (c.rt->CreateBitmapBrush (under.bitmap, &bp, &br, i.put ()))) { if (s.alt) c.rt->FillRectangle (&bq, i.p); else c.rt->FillEllipse (&big, i.p); }
			}
			if (s.alt) c.rt->DrawRectangle (&bq, b.p, t * 1.4f); else c.rt->DrawEllipse (&big, b.p, t * 1.4f);
			return;
		}
		case Tool::cut: // (closed up at the end: until then, what goes is crossed out)
		{
			const Box& z = under.area; const bool sides = s.sides (); const D2D1_RECT_F band = sides ? D2D1_RECT_F {r.left, (float)z.y, r.right, (float)z.bottom ()} : D2D1_RECT_F {(float)z.x, r.top, (float)z.right (), r.bottom};
			c.fill (band, 0x0C0C0C, 0.72f); c.rt->PushAxisAlignedClip (&band, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE); const auto pale = c.brush (colour::white, 0.22f); const float wide = band.right - band.left, tall = band.bottom - band.top, step = 14 * s.k;
			for (float i = -tall; i < wide; i += step) c.rt->DrawLine ({band.left + i, band.bottom}, {band.left + i + tall, band.top}, pale.p, std::max (1.f, 1.5f * s.k));
			c.rt->PopAxisAlignedClip (); const float t = std::max (1.f, 1.5f * s.k); const auto edge = c.brush (colour::red);
			for (const bool far_ : {false, true})
			{
				std::vector<Pt> v; const float len = sides ? tall : wide, at = sides ? (far_ ? band.right : band.left) : far_ ? band.bottom : band.top, tooth = 9 * s.k; if (s.alt) for (int i = 0; (float)i * tooth <= len + tooth; i++) { const float o = std::min (len, (float)i * tooth), j = at + (i % 2 ? 3.f : -3.f) * s.k; v.push_back (sides ? Pt {j, band.top + o} : Pt {band.left + o, j}); } else v = sides ? std::vector<Pt> {{at, band.top}, {at, band.bottom}} : std::vector<Pt> {{band.left, at}, {band.right, at}};
				if (const auto g = path (v, false)) c.rt->DrawGeometry (g.p, edge.p, t);
			}
			return;
		}
		case Tool::erase: { if (const auto g = path (s.pts.size () > 1 ? s.pts : std::vector<Pt> {p, {p.x + 0.01f, p.y}}, false)) c.rt->DrawGeometry (g.p, c.brush (colour::red, 0.45f).p, w, ends (true).p); return; } // (only while it's being painted)
		case Tool::blur: case Tool::pix: case Tool::spot: return; // (altered)
		case Tool::move: return;
	}
}
} // namespace nabbshot
