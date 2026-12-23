// What changes the picture itself, worked out pixel by pixel so it's the same while you draw and at the end.
#include "ink.h"
#include <cstring>

namespace nabbshot
{
static uint32_t mixed (uint32_t a, uint32_t b, int t) // t: 0 (a) to 256 (b)
{
	const uint32_t rb = ((a & 0xFF00FF) * (uint32_t)(256 - t) + (b & 0xFF00FF) * (uint32_t)t) >> 8, g = ((a & 0x00FF00) * (uint32_t)(256 - t) + (b & 0x00FF00) * (uint32_t)t) >> 8;
	return 0xFF000000u | (rb & 0xFF00FF) | (g & 0x00FF00);
}

// Smooth filling: first from smaller and smaller copies of what's around, then evened out until nothing sticks out.
void heal (Image& i, const std::vector<uint8_t>& mask)
{
	int x0 = i.w, y0 = i.h, x1 = -1, y1 = -1; for (int y = 0; y < i.h; y++) for (int x = 0; x < i.w; x++) if (mask[(size_t)y * i.w + x]) { x0 = std::min (x0, x); x1 = std::max (x1, x); y0 = std::min (y0, y); y1 = std::max (y1, y); }
	if (x1 < 0) return;
	x0 = std::max (0, x0 - 2); y0 = std::max (0, y0 - 2); x1 = std::min (i.w - 1, x1 + 2); y1 = std::min (i.h - 1, y1 + 2);
	struct Level { int w, h; std::vector<float> v; std::vector<float> a; }; std::vector<Level> up (1); { auto& l = up[0]; l.w = x1 - x0 + 1; l.h = y1 - y0 + 1; l.v.assign ((size_t)l.w * l.h * 3, 0); l.a.assign ((size_t)l.w * l.h, 0); bool any = false;
		for (int y = 0; y < l.h; y++) for (int x = 0; x < l.w; x++) if (!mask[(size_t)(y0 + y) * i.w + x0 + x]) { const uint32_t p = i.at (x0 + x, y0 + y); const size_t n = (size_t)y * l.w + x; l.a[n] = 1; any = true; for (int c = 0; c < 3; c++) l.v[n * 3 + (size_t)c] = (float)((p >> (8 * c)) & 255); }
		if (!any) return; }
	while (up.back ().w > 1 || up.back ().h > 1)
	{
		const Level& f = up.back (); Level t {(f.w + 1) / 2, (f.h + 1) / 2, {}, {}}; t.v.assign ((size_t)t.w * t.h * 3, 0); t.a.assign ((size_t)t.w * t.h, 0);
		for (int y = 0; y < f.h; y++) for (int x = 0; x < f.w; x++) { const size_t n = (size_t)y * f.w + x, m = (size_t)(y / 2) * t.w + x / 2; if (f.a[n] > 0) { t.a[m] += 1; for (size_t c = 0; c < 3; c++) t.v[m * 3 + c] += f.v[n * 3 + c]; } }
		for (size_t m = 0; m < t.a.size (); m++) if (t.a[m] > 0) { for (size_t c = 0; c < 3; c++) t.v[m * 3 + c] /= t.a[m]; t.a[m] = 1; }
		up.push_back (std::move (t));
	}
	for (size_t l = up.size () - 1; l-- > 0;)
	{
		const Level& f = up[l + 1]; Level& t = up[l]; std::vector<uint8_t> free (t.a.size ());
		for (int y = 0; y < t.h; y++) for (int x = 0; x < t.w; x++)
		{
			const size_t n = (size_t)y * t.w + x; if (t.a[n] > 0) continue;
			free[n] = 1; const float sx = std::clamp (((float)x - 0.5f) / 2, 0.f, (float)f.w - 1), sy = std::clamp (((float)y - 0.5f) / 2, 0.f, (float)f.h - 1); const int ax = (int)sx, ay = (int)sy, bx = std::min (ax + 1, f.w - 1), by = std::min (ay + 1, f.h - 1); const float tx = sx - (float)ax, ty = sy - (float)ay;
			const auto at = [&] (int a, int b, size_t c) { return f.v[((size_t)b * f.w + a) * 3 + c]; }; for (size_t c = 0; c < 3; c++) t.v[n * 3 + c] = (at (ax, ay, c) * (1 - tx) + at (bx, ay, c) * tx) * (1 - ty) + (at (ax, by, c) * (1 - tx) + at (bx, by, c) * tx) * ty;
		}
		for (int pass = 0; pass < (l ? 24 : 40); pass++) for (int odd = 0; odd < 2; odd++) for (int y = 0; y < t.h; y++) for (int x = (y + odd) & 1; x < t.w; x += 2)
		{
			const size_t n = (size_t)y * t.w + x; if (!free[n]) continue;
			float s[3] {}, k = 0; const auto add = [&] (size_t m) { k += 1; for (size_t c = 0; c < 3; c++) s[c] += t.v[m * 3 + c]; }; if (x) add (n - 1); if (x + 1 < t.w) add (n + 1); if (y) add (n - (size_t)t.w); if (y + 1 < t.h) add (n + (size_t)t.w);
			if (k > 0) for (size_t c = 0; c < 3; c++) { const float want = s[c] / k; t.v[n * 3 + c] += (want - t.v[n * 3 + c]) * 1.5f; } // (a little further than the average, which settles sooner)
		}
	}
	const Level& t = up[0]; uint32_t seed = 9; // a little noise, so a wide gradient has no steps
	for (int y = 0; y < t.h; y++) for (int x = 0; x < t.w; x++) if (mask[(size_t)(y0 + y) * i.w + x0 + x]) { const size_t n = ((size_t)y * t.w + x) * 3; uint32_t p = 0xFF000000u; for (size_t c = 0; c < 3; c++) { seed = seed * 1664525 + 1013904223; const float v = t.v[n + c], whole = std::round (v); p |= (uint32_t)std::clamp ((int)std::floor (std::abs (v - whole) < 0.1f ? whole : v + (float)(seed >> 24) / 256), 0, 255) << (8 * c); } i.at (x0 + x, y0 + y) = p; }
}

Altered altered (const Image& from, Box part, const std::vector<Shape>& all, Hidden& hidden)
{
	part = part.cut ({0, 0, from.w, from.h}); Altered o; o.image = crop (from, part); if (!o.image) return o;
	Image& i = o.image; std::vector<uint8_t> light; float dark = 0; // how lit each pixel is, by the brightest spotlight on it
	for (const auto& s : all)
	{
		if (!s.alters () || s.pts.empty ()) continue;
		const float ox = (float)part.x, oy = (float)part.y; const Pt a {s.a ().x - ox, s.a ().y - oy}, b {s.b ().x - ox, s.b ().y - oy}; const int l = (int)std::lround (std::min (a.x, b.x)), t = (int)std::lround (std::min (a.y, b.y)), r = (int)std::lround (std::max (a.x, b.x)), d = (int)std::lround (std::max (a.y, b.y));
		if (s.t == Tool::blur || s.t == Tool::pix)
		{
			const Image& h = s.t == Tool::blur ? hidden.blur () : hidden.pix (); const Box q = Box {l, t, r - l, d - t}.cut ({0, 0, i.w, i.h});
			for (int y = q.y; y < q.bottom (); y++) std::copy_n (&h.px[(size_t)(part.y + y) * h.w + part.x + q.x], q.w, &i.px[(size_t)y * i.w + q.x]);
		}
		else if (s.t == Tool::erase)
		{
			std::vector<uint8_t> mask (i.px.size ()); const float w = s.stroke () / 2;
			for (size_t n = 0; n < s.pts.size (); n++)
			{
				const Pt p {s.pts[n].x - ox, s.pts[n].y - oy}, q = n ? Pt {s.pts[n - 1].x - ox, s.pts[n - 1].y - oy} : p; const float dx = q.x - p.x, dy = q.y - p.y, len = dx * dx + dy * dy;
				for (int y = std::max (0, (int)(std::min (p.y, q.y) - w)); y <= std::min (i.h - 1, (int)(std::max (p.y, q.y) + w)); y++) for (int x = std::max (0, (int)(std::min (p.x, q.x) - w)); x <= std::min (i.w - 1, (int)(std::max (p.x, q.x) + w)); x++) { const float px = (float)x + 0.5f - p.x, py = (float)y + 0.5f - p.y, k = len > 0 ? std::clamp ((px * dx + py * dy) / len, 0.f, 1.f) : 0; const float ex = px - k * dx, ey = py - k * dy; if (ex * ex + ey * ey <= w * w) mask[(size_t)y * i.w + x] = 1; }
			}
			heal (i, mask);
		}
		else
		{
			if (light.empty ()) light.assign (i.px.size (), 0);
			constexpr float D[] = {0.45f, 0.62f, 0.8f}; dark = std::max (dark, D[s.size]); const float cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2, rx = std::max (0.5f, std::abs (b.x - a.x) / 2), ry = std::max (0.5f, std::abs (b.y - a.y) / 2);
			for (int y = std::max (0, t - 1); y <= std::min (i.h - 1, d + 1); y++) for (int x = std::max (0, l - 1); x <= std::min (i.w - 1, r + 1); x++)
			{
				float v; if (s.alt) v = std::min (rx - std::abs ((float)x + 0.5f - cx), ry - std::abs ((float)y + 0.5f - cy)) + 0.5f; else { const float u = ((float)x + 0.5f - cx) / rx, w = ((float)y + 0.5f - cy) / ry, q = std::sqrt (u * u + w * w); v = (1 - q) * std::min (rx, ry) + 0.5f; }
				auto& p = light[(size_t)y * i.w + x]; p = std::max (p, (uint8_t)std::lround (std::clamp (v, 0.f, 1.f) * 255));
			}
		}
	}
	if (!light.empty ()) { o.plain = i; o.lit = true; const int deep = (int)std::lround (dark * 256); for (size_t n = 0; n < i.px.size (); n++) if (light[n] < 255) i.px[n] = mixed (i.px[n], 0xFF08090A, deep * (255 - light[n]) / 255); }
	return o;
}

static std::vector<std::pair<int, int>> bands (const std::vector<Shape>& all, float corner, int size, bool sides, std::vector<std::pair<int, float>>* torn = nullptr) // what goes, joined up and in order
{
	std::vector<std::pair<int, int>> v; std::vector<std::pair<int, float>> edges;
	for (const auto& s : all) if (s.t == Tool::cut && !s.pts.empty () && s.sides () == sides) { const float a = (sides ? s.a ().x : s.a ().y) - corner, b = (sides ? s.b ().x : s.b ().y) - corner; const int l = std::clamp ((int)std::lround (std::min (a, b)), 0, size), r = std::clamp ((int)std::lround (std::max (a, b)), 0, size); if (r > l) { v.push_back ({l, r}); if (s.alt) edges.push_back ({l, s.k}); } }
	std::sort (v.begin (), v.end ()); std::vector<std::pair<int, int>> o; for (const auto& b : v) if (!o.empty () && b.first <= o.back ().second) o.back ().second = std::max (o.back ().second, b.second); else o.push_back (b);
	if (o.size () == 1 && o[0].first == 0 && o[0].second == size) o.clear (); // (never all of it)
	if (torn) for (const auto& [at, k] : edges) { int gone = 0; bool inside = false; for (const auto& b : o) { if (b.second <= at) gone += b.second - b.first; else if (b.first <= at) { gone += at - b.first; inside = b.first > 0 && b.second < size; } } if (inside) torn->push_back ({at - gone, k}); }
	return o;
}
Image without (const Image& from, Pt corner, const std::vector<Shape>& cuts)
{
	Image i = from;
	for (const bool sides : {false, true})
	{
		std::vector<std::pair<int, float>> torn; const int size = sides ? i.w : i.h; const auto gone = bands (cuts, sides ? corner.x : corner.y, size, sides, &torn); if (gone.empty ()) continue;
		std::vector<int> keep; size_t g = 0; for (int n = 0; n < size; n++) { while (g < gone.size () && n >= gone[g].second) g++; if (g == gone.size () || n < gone[g].first) keep.push_back (n); }
		if (keep.empty ()) continue;
		Image o (sides ? (int)keep.size () : i.w, sides ? i.h : (int)keep.size ()); for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) o.at (x, y) = sides ? i.at (keep[(size_t)x], y) : i.at (x, keep[(size_t)y]);
		for (const auto& [at, k] : torn) // a torn edge where the two sides meet: a pale zigzag with a little shade under it
		{
			const float tooth = 9 * k, deep = 3 * k; const int along = sides ? o.h : o.w, across = sides ? o.w : o.h;
			for (int n = 0; n < along; n++) { const float f = std::fmod ((float)n / tooth, 2.f), z = (float)at + (f < 1 ? f * 2 - 1 : 3 - f * 2) * deep; for (int m = std::max (0, (int)(z - 3 * k)); m < std::min (across, (int)(z + 8 * k)); m++) { const float e = (float)m + 0.5f - z; const int white = (int)(std::clamp (1.2f * k + 0.5f - std::abs (e), 0.f, 1.f) * 235), shade = e > 0 ? (int)(std::clamp (1 - e / (7 * k), 0.f, 1.f) * 90) : 0; uint32_t& p = sides ? o.at (m, n) : o.at (n, m); p = mixed (mixed (p, 0xFF000000u, shade), 0xFFFFFFFFu, white); } }
		}
		i = std::move (o);
	}
	return i;
}
Box finishedSize (Box part, const std::vector<Shape>& all) { int w = part.w, h = part.h; for (const auto& [a, b] : bands (all, (float)part.x, part.w, true)) w -= b - a; for (const auto& [a, b] : bands (all, (float)part.y, part.h, false)) h -= b - a; return {part.x, part.y, w, h}; }

Image finished (const Image& i, Box part, const std::vector<Shape>& all, Hidden& hidden)
{
	part = part.cut ({0, 0, i.w, i.h}); const Altered a = altered (i, part, all, hidden); if (!a.image) return {};
	bool ink = false, cut = false; for (const auto& s : all) { cut = cut || s.t == Tool::cut; ink = ink || (!s.alters () && s.t != Tool::cut); }
	Image o = !ink ? a.image : picture (part.w, part.h, [&] (Canvas& c) { const auto under = c.bitmap (a.lit ? a.plain : a.image); D2D1_MATRIX_3X2_F m {1, 0, 0, 1, (float)-part.x, (float)-part.y}; c.rt->SetTransform (&m); for (const auto& s : all) if (!s.alters () && s.t != Tool::cut) draw (c, s, {under.p, {(float)part.x, (float)part.y}, part}); }, &a.image);
	return cut ? without (o, {(float)part.x, (float)part.y}, all) : o;
}
} // namespace nabbshot
