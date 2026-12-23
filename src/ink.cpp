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
	const float w = t == Tool::blur || t == Tool::pix ? 0 : stroke () / 2 + 3 * k;
	return {r.left - w, r.top - w, r.right + w, r.bottom + w};
}

static Com<ID2D1StrokeStyle> ends (bool round)
{
	static auto* const s = new Com<ID2D1StrokeStyle>[2]; auto& r = s[round]; // (never let go, like Ui)
	if (!r) { D2D1_STROKE_STYLE_PROPERTIES p {}; p.startCap = p.endCap = p.dashCap = round ? D2D1_CAP_STYLE_ROUND : D2D1_CAP_STYLE_FLAT; p.lineJoin = D2D1_LINE_JOIN_ROUND; p.miterLimit = 10; Ui::get ().d2d->CreateStrokeStyle (&p, nullptr, 0, r.put ()); }
	return r;
}
void draw (Canvas& c, const Shape& s, Hidden& hidden, int caret)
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
		case Tool::line: c.rt->DrawLine ({p.x, p.y}, {q.x, q.y}, b.p, w, ends (true).p); return;
		case Tool::arrow:
		{
			const float dx = q.x - p.x, dy = q.y - p.y, l = std::hypot (dx, dy); if (l < 1) return;
			const float u = dx / l, v = dy / l, h = std::min (l, w * 3 + 7 * s.k), x = q.x - u * h, y = q.y - v * h, e = h * 0.55f;
			c.rt->DrawLine ({p.x, p.y}, {x + u, y + v}, b.p, w, ends (false).p);
			Com<ID2D1PathGeometry> g; Com<ID2D1GeometrySink> k; if (FAILED (Ui::get ().d2d->CreatePathGeometry (g.put ())) || FAILED (g->Open (k.put ()))) return;
			k->BeginFigure ({q.x, q.y}, D2D1_FIGURE_BEGIN_FILLED); k->AddLine ({x - v * e, y + u * e}); k->AddLine ({x + v * e, y - u * e}); k->EndFigure (D2D1_FIGURE_END_CLOSED); k->Close (); c.rt->FillGeometry (g.p, b.p); return;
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
		case Tool::blur: case Tool::pix:
		{
			const Box part {(int)std::lround (r.left), (int)std::lround (r.top), (int)std::lround (r.right) - (int)std::lround (r.left), (int)std::lround (r.bottom) - (int)std::lround (r.top)};
			const Image& i = s.t == Tool::blur ? hidden.blur () : hidden.pix (); const Box q2 = part.cut ({0, 0, i.w, i.h}); if (!q2.w || !q2.h) return;
			if (const auto m = c.bitmap (i, q2)) { const auto to = rect (q2); c.rt->DrawBitmap (m.p, &to, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr); }
			return;
		}
		case Tool::move: return;
	}
}
Image finished (const Image& i, Box part, const std::vector<Shape>& all, Hidden& hidden)
{
	part = part.cut ({0, 0, i.w, i.h}); const Image cut = crop (i, part); if (all.empty () || !cut) return cut;
	return picture (part.w, part.h, [&] (Canvas& c) { D2D1_MATRIX_3X2_F m {1, 0, 0, 1, (float)-part.x, (float)-part.y}; c.rt->SetTransform (&m); for (const auto& s : all) draw (c, s, hidden); }, &cut);
}
} // namespace nabbshot
