// The pen's brushes. A stroke is a row of points; here it becomes something that looks like ink, chalk or light.
#include "ink.h"
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace nabbshot
{
bool followsSpeed (Brush b) { return b != Brush::dashes; }
struct Dab { Pt p; float w; }; // a point on the line, and how wide it is there

class Blob // many small pieces, filled as one: they can lie over each other without showing it
{
public:
	Com<ID2D1PathGeometry> g; Com<ID2D1GeometrySink> k;
	Blob () { if (SUCCEEDED (Ui::get ().d2d->CreatePathGeometry (g.put ())) && SUCCEEDED (g->Open (k.put ()))) k->SetFillMode (D2D1_FILL_MODE_WINDING); }
	void add (std::vector<Pt> v) // (all the same way round, or two would cancel out)
	{
		if (!k || v.size () < 3) return; float a = 0; for (size_t i = 0; i < v.size (); i++) { const Pt &p = v[i], &q = v[(i + 1) % v.size ()]; a += p.x * q.y - q.x * p.y; } if (std::abs (a) < 1e-4f) return; if (a < 0) std::reverse (v.begin (), v.end ());
		k->BeginFigure ({v[0].x, v[0].y}, D2D1_FIGURE_BEGIN_FILLED); for (size_t i = 1; i < v.size (); i++) k->AddLine ({v[i].x, v[i].y}); k->EndFigure (D2D1_FIGURE_END_CLOSED);
	}
	void dot (Pt p, float r) { if (r < 0.05f) return; const int n = std::clamp ((int)(r * 1.6f) + 6, 7, 40); std::vector<Pt> v; for (int i = 0; i < n; i++) { const float t = 6.283185f * (float)i / (float)n; v.push_back ({p.x + r * std::cos (t), p.y + r * std::sin (t)}); } add (std::move (v)); }
	void link (const Dab& a, const Dab& b, float by) // from one circle to the next
	{
		const float dx = b.p.x - a.p.x, dy = b.p.y - a.p.y, l = std::hypot (dx, dy); if (l < 1e-3f) return; const float x = -dy / l * by / 2, y = dx / l * by / 2; add ({{a.p.x + x * a.w, a.p.y + y * a.w}, {b.p.x + x * b.w, b.p.y + y * b.w}, {b.p.x - x * b.w, b.p.y - y * b.w}, {a.p.x - x * a.w, a.p.y - y * a.w}});
	}
	Com<ID2D1PathGeometry> done () { if (!k || FAILED (k->Close ())) return {}; k = {}; return g; }
};
static float chance (uint32_t& n) { n = n * 1664525 + 1013904223; n ^= n >> 15; return (float)(n & 0xFFFFFF) / 16777216.f; }

static std::vector<Dab> dabs (const Shape& s) // the line, smoothed, with how wide it is all along
{
	const auto v = smooth (s.pts); std::vector<Dab> d; const float w = s.stroke (); if (v.empty ()) return d;
	std::vector<float> at (s.pts.size ()); for (size_t i = 1; i < s.pts.size (); i++) at[i] = at[i - 1] + std::hypot (s.pts[i].x - s.pts[i - 1].x, s.pts[i].y - s.pts[i - 1].y); std::vector<float> along (v.size ()); for (size_t i = 1; i < v.size (); i++) along[i] = along[i - 1] + std::hypot (v[i].x - v[i - 1].x, v[i].y - v[i - 1].y);
	const float all = at.empty () ? 0 : at.back (), mine = along.back (); size_t n = 0; const bool quick = s.fast.size () == s.pts.size () && s.pts.size () > 2;
	for (size_t i = 0; i < v.size (); i++)
	{
		float f = 1; if (quick && mine > 0) { const float t = along[i] / mine * all; while (n + 2 < at.size () && at[n + 1] < t) n++; const float gap = at[n + 1] - at[n], u = gap > 0 ? std::clamp ((t - at[n]) / gap, 0.f, 1.f) : 0; f = s.fast[n] * (1 - u) + s.fast[n + 1] * u; }
		if (s.brush == Brush::brush) { const float edge = std::min (along[i], mine - along[i]) / std::max (1.f, std::min (w * 4, mine / 2)); f *= 0.12f + 0.88f * std::sqrt (std::clamp (edge, 0.f, 1.f)); }
		if (!d.empty () && i + 1 < v.size () && std::hypot (v[i].x - d.back ().p.x, v[i].y - d.back ().p.y) < std::max (0.6f, w * f * 0.12f)) continue; d.push_back ({v[i], w * f});
	}
	if (d.size () == 1) d.push_back ({{d[0].p.x + 0.01f, d[0].p.y}, d[0].w});
	return d;
}
static Com<ID2D1PathGeometry> strip (const std::vector<Dab>& d, float by) { Blob b; for (size_t i = 0; i < d.size (); i++) { b.dot (d[i].p, d[i].w * by / 2); if (i) b.link (d[i - 1], d[i], by); } return b.done (); }
static Com<ID2D1PathGeometry> slanted (const std::vector<Dab>& d) // a flat nib, held at an angle
{
	Blob b; constexpr float X = 0.7660f, Y = -0.6428f; for (size_t i = 0; i < d.size (); i++) { const float w = d[i].w * 0.62f, thin = std::max (0.45f, d[i].w * 0.11f); const auto nib = [&] (const Dab& q, float side) { const float h = q.w * 0.62f; return Pt {q.p.x + X * h * side, q.p.y + Y * h * side}; }; b.dot ({d[i].p.x + X * w, d[i].p.y + Y * w}, thin); b.dot ({d[i].p.x - X * w, d[i].p.y - Y * w}, thin); { const float px = -Y * thin, py = X * thin; const Pt a = nib (d[i], 1), c = nib (d[i], -1); b.add ({{a.x + px, a.y + py}, {c.x + px, c.y + py}, {c.x - px, c.y - py}, {a.x - px, a.y - py}}); } if (i) { b.add ({nib (d[i - 1], 1), nib (d[i], 1), nib (d[i], -1), nib (d[i - 1], -1)}); for (const float side : {1.f, -1.f}) { const Dab o {nib (d[i - 1], side), thin * 2}, e {nib (d[i], side), thin * 2}; b.link (o, e, 1); } } } return b.done ();
}
static Com<ID2D1PathGeometry> grain (const std::vector<Dab>& d, uint32_t seed) // a pencil: short scratches that leave some of the paper bare
{
	Blob b; float left = 0; for (size_t i = 1; i < d.size (); i++)
	{
		const float dx = d[i].p.x - d[i - 1].p.x, dy = d[i].p.y - d[i - 1].p.y, l = std::hypot (dx, dy); if (l < 1e-3f) continue; const float ux = dx / l, uy = dy / l, w = (d[i].w + d[i - 1].w) / 2, fine = std::clamp (w * 0.13f, 0.5f, 3.f), step = fine * 1.15f; left += l;
		for (; left > 0; left -= step) { const int n = std::clamp ((int)(w / fine * 0.62f), 1, 40); for (int j = 0; j < n; j++) { const float side = (chance (seed) + chance (seed) - 1) * w * 0.62f, t = chance (seed) * l, len = fine * (1.2f + chance (seed) * 3), wide = fine * (0.35f + chance (seed) * 0.5f); const Pt p {d[i - 1].p.x + ux * t - uy * side, d[i - 1].p.y + uy * t + ux * side}; b.add ({{p.x - uy * wide, p.y + ux * wide}, {p.x + ux * len, p.y + uy * len}, {p.x + uy * wide, p.y - ux * wide}}); } }
	}
	return b.done ();
}
static Com<ID2D1PathGeometry> mist (const std::vector<Dab>& d, uint32_t seed) // a spray can: thick in the middle, a few drops further out
{
	Blob b; float left = 1; int most = 24000; for (size_t i = 0; i < d.size () && most > 0; i++)
	{
		const Pt from = i ? d[i - 1].p : d[i].p; const float l = std::hypot (d[i].p.x - from.x, d[i].p.y - from.y), w = d[i].w, step = std::max (1.f, w * 0.16f); left += l; if (!i) left = step * 1.5f;
		for (; left > 0 && most > 0; left -= step) { const int n = std::clamp ((int)(9 + w * 0.8f), 10, 60); for (int j = 0; j < n; j++, most--) { const float a = chance (seed) * 6.283185f, r = std::pow (chance (seed), 0.72f) * w * 1.15f, t = chance (seed), q = std::max (0.45f, w * 0.022f) * (0.6f + chance (seed)); const Pt p {from.x + (d[i].p.x - from.x) * t + r * std::cos (a), from.y + (d[i].p.y - from.y) * t + r * std::sin (a)}; b.add ({{p.x - q, p.y}, {p.x, p.y - q}, {p.x + q, p.y}, {p.x, p.y + q}}); } }
	}
	return b.done ();
}

// Working one out takes a moment, and the same ones are drawn again and again
static Com<ID2D1PathGeometry> kept (const Shape& s, int part, const std::function<Com<ID2D1PathGeometry> ()>& make)
{
	static auto& all = *new std::unordered_map<uint64_t, Com<ID2D1PathGeometry>>; static auto& lock = *new std::mutex;
	uint64_t h = 1469598103934665603ull; const auto add = [&] (const void* p, size_t n) { for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t*)p)[i]) * 1099511628211ull; }; const float w = s.stroke (); add (&w, sizeof w); add (&s.brush, sizeof s.brush); add (&part, sizeof part); add (s.pts.data (), s.pts.size () * sizeof (Pt)); add (s.fast.data (), s.fast.size () * sizeof (float));
	std::lock_guard l (lock); if (const auto i = all.find (h); i != all.end ()) return i->second; if (all.size () > 300) all.clear (); return all[h] = make ();
}
static uint32_t paler (uint32_t c, float t) { uint32_t o = 0; for (int k = 0; k < 24; k += 8) o |= (uint32_t)std::lround ((float)((c >> k) & 255) * (1 - t) + 255 * t) << k; return o; }

void stroke (Canvas& c, const Shape& s)
{
	if (s.pts.empty ()) return; const auto b = c.brush (s.c); const uint32_t seed = 77 + (uint32_t)std::lround (s.a ().x * 31 + s.a ().y * 17);
	const auto put = [&] (int part, const std::function<Com<ID2D1PathGeometry> ()>& make, ID2D1Brush* with) { if (const auto g = kept (s, part, make)) c.rt->FillGeometry (g.p, with); };
	switch (s.brush)
	{
		case Brush::nib: put (0, [&] { return slanted (dabs (s)); }, b.p); return;
		case Brush::pencil: put (0, [&] { return grain (dabs (s), seed); }, c.brush (s.c, 0.88f).p); return;
		case Brush::spray: put (0, [&] { return mist (dabs (s), seed); }, c.brush (s.c, 0.9f).p); return;
		case Brush::glow:
			for (const auto& [by, a] : {std::pair {5.2f, 0.06f}, {3.8f, 0.09f}, {2.7f, 0.15f}, {1.8f, 0.3f}, {1.15f, 0.9f}}) put ((int)(by * 10), [&, by = by] { return strip (dabs (s), by); }, c.brush (s.c, a).p);
			put (1, [&] { return strip (dabs (s), 0.55f); }, c.brush (paler (s.c, 0.82f)).p); return;
		case Brush::dashes:
		{
			static auto* const st = new Com<ID2D1StrokeStyle>; if (!*st) { const float d[] = {2.2f, 2.4f}; D2D1_STROKE_STYLE_PROPERTIES p {}; p.startCap = p.endCap = p.dashCap = D2D1_CAP_STYLE_ROUND; p.lineJoin = D2D1_LINE_JOIN_ROUND; p.miterLimit = 10; p.dashStyle = D2D1_DASH_STYLE_CUSTOM; Ui::get ().d2d->CreateStrokeStyle (&p, d, 2, st->put ()); }
			if (const auto g = kept (s, 0, [&] { return path (smooth (s.pts), false); })) c.rt->DrawGeometry (g.p, b.p, s.stroke (), st->p); return;
		}
		default: put (0, [&] { return strip (dabs (s), 1); }, b.p); return;
	}
}
} // namespace nabbshot
