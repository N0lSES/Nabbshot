#include "backdrop.h"
#include "overlay.h"

namespace nabbshot
{
nlohmann::json Backdrop::toJson () const { return {{"fill", fill}, {"colour", colour}, {"blend", blend}, {"picture", utf8 (picture)}, {"pad", pad}, {"round", round}, {"shadow", shadow}, {"size", size}, {"w", w}, {"h", h}, {"bar", bar}, {"two", two}, {"mark", mark}, {"always", always}, {"name", utf8 (name)}, {"logo", utf8 (logo)}}; }
void Backdrop::fromJson (const nlohmann::json& j)
{
	if (!j.is_object ()) return;
	const auto num = [&] (const char* n, int lo, int hi, int& v) { if (const auto i = j.find (n); i != j.end () && i->is_number_integer ()) { const auto x = i->get<int64_t> (); if (x >= lo && x <= hi) v = (int)x; } }; const auto flag = [&] (const char* n, bool& b) { if (const auto i = j.find (n); i != j.end () && i->is_boolean ()) b = i->get<bool> (); }; const auto text = [&] (const char* n, std::wstring& s, size_t most) { if (const auto i = j.find (n); i != j.end () && i->is_string ()) { s = nabbshot::wide (i->get<std::string> ()); if (s.size () > most) s.resize (most); } };
	int c = (int)colour; num ("fill", 0, 3, fill); num ("colour", 0, 0xFFFFFF, c); colour = (uint32_t)c; num ("blend", 0, (int)std::size (BLENDS) - 1, blend); num ("pad", 0, 40, pad); num ("round", 0, 100, round); num ("shadow", 0, 100, shadow); num ("size", 0, 5, size); num ("w", 16, 8000, w); num ("h", 16, 8000, h);
	flag ("bar", bar); flag ("two", two); flag ("mark", mark); flag ("always", always); text ("picture", picture, 1000); text ("logo", logo, 1000); text ("name", name, 60);
}

Image resized (const Image& i, int w, int h)
{
	w = std::max (1, w); h = std::max (1, h); if (!i || (w == i.w && h == i.h)) return i;
	if (seeThrough (i)) // how solid it is, on its own, and the colours without what isn't there
	{
		Image a = i, c = i; for (auto& p : a.px) p = 0xFF000000u | (p >> 24) * 0x010101u; for (auto& p : c.px) { const uint32_t t = p >> 24; p = 0xFF000000u | ((p >> 16 & 255) * t / 255) << 16 | ((p >> 8 & 255) * t / 255) << 8 | (p & 255) * t / 255; } a = resized (a, w, h); c = resized (c, w, h);
		for (size_t n = 0; n < c.px.size (); n++) { const uint32_t t = a.px[n] & 255; uint32_t q = t << 24; if (t) for (int k = 0; k < 24; k += 8) q |= std::min (255u, ((c.px[n] >> k) & 255) * 255 / t) << k; c.px[n] = q; } return c;
	}
	Image o (w, h); const float kx = (float)i.w / (float)w, ky = (float)i.h / (float)h;
	const auto steps = [] (int from, int to, float k) { std::vector<std::vector<std::pair<int, float>>> v ((size_t)to); for (int n = 0; n < to; n++) { if (k > 1) { const float a = (float)n * k, b = std::min ((float)from, a + k); for (int m = (int)a; m < from && (float)m < b; m++) { const float c = std::min (b, (float)m + 1) - std::max (a, (float)m); if (c > 0.001f) v[(size_t)n].push_back ({m, c / (b - a)}); } } else { const float a = std::clamp (((float)n + 0.5f) * k - 0.5f, 0.f, (float)from - 1); const int m = (int)a; v[(size_t)n].push_back ({m, 1 - (a - (float)m)}); if (m + 1 < from) v[(size_t)n].push_back ({m + 1, a - (float)m}); } } return v; };
	const auto sx = steps (i.w, w, kx), sy = steps (i.h, h, ky); std::vector<float> mid ((size_t)w * 3); // one row at a time: across, then down
	std::vector<std::vector<float>> rows; std::vector<int> which; const auto row = [&] (int y) -> const std::vector<float>& { for (size_t n = 0; n < which.size (); n++) if (which[n] == y) return rows[n]; size_t at = which.size (); if (at < 3) { which.push_back (y); rows.emplace_back ((size_t)w * 3); } else { at = 0; for (size_t n = 1; n < 3; n++) if (which[n] < which[at]) at = n; which[at] = y; } auto& r = rows[at]; const uint32_t* p = &i.px[(size_t)y * i.w]; for (int x = 0; x < w; x++) { float c[3] {}; for (const auto& [m, f] : sx[(size_t)x]) { const uint32_t q = p[m]; c[0] += (float)(q & 255) * f; c[1] += (float)((q >> 8) & 255) * f; c[2] += (float)((q >> 16) & 255) * f; } for (size_t n = 0; n < 3; n++) r[(size_t)x * 3 + n] = c[n]; } return r; };
	for (int y = 0; y < h; y++) { std::fill (mid.begin (), mid.end (), 0.f); for (const auto& [m, f] : sy[(size_t)y]) { const auto& r = row (m); for (size_t n = 0; n < mid.size (); n++) mid[n] += r[n] * f; } for (int x = 0; x < w; x++) { const float* c = &mid[(size_t)x * 3]; o.at (x, y) = 0xFF000000u | (uint32_t)(std::min (c[2], 255.f) + 0.5f) << 16 | (uint32_t)(std::min (c[1], 255.f) + 0.5f) << 8 | (uint32_t)(std::min (c[0], 255.f) + 0.5f); } }
	return o;
}

std::pair<uint32_t, uint32_t> coloursOf (const Image& i)
{
	struct Bin { float n = 0, h = 0, s = 0, v = 0; } bins[24]; float all = 0, grey = 0, lum = 0; const int step = std::max (1, (int)std::sqrt ((double)i.px.size () / 40000));
	for (int y = step / 2; y < i.h; y += step) for (int x = step / 2; x < i.w; x += step) { float h = 0, s = 0, v = 0; toHsv (i.at (x, y) & 0xFFFFFF, h, s, v); all++; lum += v; if (s < 0.22f || v < 0.2f) { grey++; continue; } const float w = s * v; auto& b = bins[std::min (23, (int)(h * 24))]; b.n += w; b.h += h * w; b.s += s * w; b.v += v * w; }
	const Bin* best = &bins[0]; for (const auto& b : bins) if (b.n > best->n) best = &b;
	if (best->n < all * 0.004f) return lum / std::max (1.f, all) > 0.55f ? std::pair<uint32_t, uint32_t> {0x8E9AA6, 0x4C5661} : std::pair<uint32_t, uint32_t> {0x4C5661, 0x1C2126}; // nothing colourful in it
	const float h = best->h / best->n, s = std::clamp (best->s / best->n, 0.45f, 0.8f), v = std::clamp (best->v / best->n, 0.6f, 0.92f);
	return {fromHsv (h, s, v), fromHsv (std::fmod (h + 0.08f, 1.f), std::min (1.f, s + 0.1f), v * 0.5f)};
}

struct Plan { int w, h; float f; std::vector<Box> cards; int bar; }; // f: how much smaller the shots are, to fit
static Plan plan (Box shot, const Backdrop& b, const Beside& x, float k)
{
	Plan p {}; const float bar = b.bar ? 34 * k : 0; float w1 = (float)shot.w, h1 = (float)shot.h, w2 = 0; const bool two = b.two && x.second && *x.second; if (two) w2 = (float)x.second->w * h1 / (float)x.second->h;
	const float pad = std::max (0.f, (float)b.pad / 100 * (w1 + w2 + h1) * 0.6f), gap = two ? std::max (12 * k, pad * 0.5f) : 0; const float tw = w1 + w2 + gap + pad * 2, th = h1 + bar + pad * 2;
	float W = tw, H = th; static constexpr float R[] = {0, 1, 16.f / 9, 4.f / 3, 9.f / 16}; if (b.size > Backdrop::fit && b.size < Backdrop::typed) { const float r = R[b.size]; if (W / H < r) W = H * r; else H = W / r; }
	p.f = 1; if (b.size == Backdrop::typed) { W = (float)b.w * k; H = (float)b.h * k; p.f = std::min ({1.f, W / tw, H / th}); }
	p.w = std::max (1, (int)std::lround (W)); p.h = std::max (1, (int)std::lround (H)); p.bar = (int)std::lround (bar * p.f); const int a = std::max (1, (int)std::lround (w1 * p.f)), c = two ? std::max (1, (int)std::lround (w2 * p.f)) : 0, h = std::max (1, (int)std::lround (h1 * p.f)) + p.bar, g = (int)std::lround (gap * p.f), left = (p.w - a - c - g) / 2, top = (p.h - h) / 2;
	if (two) p.cards = {{left, top, c, h}, {left + c + g, top, a, h}}; else p.cards = {{left, top, a, h}}; // (the earlier shot first)
	return p;
}
Box backdropSize (Box shot, const Backdrop& b, const Beside& x, float k) { const Plan p = plan (shot, b, x, k); return {0, 0, p.w, p.h}; }

static float corner (float x, float y, const Box& b, float r) // how much of a pixel is inside a box with round corners
{
	const float dx = std::abs (x - (float)b.x - (float)b.w / 2) - ((float)b.w / 2 - r), dy = std::abs (y - (float)b.y - (float)b.h / 2) - ((float)b.h / 2 - r);
	return std::clamp (r - std::hypot (std::max (dx, 0.f), std::max (dy, 0.f)) - std::min (std::max (dx, dy), 0.f) + 0.5f, 0.f, 1.f);
}
static uint32_t over (uint32_t a, uint32_t b, float t) { uint32_t o = 0xFF000000u; for (int c = 0; c < 24; c += 8) o |= (uint32_t)std::lround ((float)((a >> c) & 255) * (1 - t) + (float)((b >> c) & 255) * t) << c; return o; }
Image sideBySide (const Image& a, const Image& b)
{
	if (seeThrough (a) || seeThrough (b)) return sideBySide (solid (a, 0x0C0C0C), solid (b, 0x0C0C0C));
	const bool over = std::max (a.w, b.w) > std::max (a.h, b.h) * 2; const int gap = 16; Image o (over ? std::max (a.w, b.w) : a.w + gap + b.w, over ? a.h + gap + b.h : std::max (a.h, b.h), 0xFF0C0C0C); // (wide ones go under each other)
	const auto put = [&] (const Image& i, int x, int y) { for (int r = 0; r < i.h; r++) std::copy_n (&i.px[(size_t)r * i.w], i.w, &o.px[(size_t)(y + r) * o.w + x]); }; put (a, 0, 0); put (b, over ? 0 : a.w + gap, over ? a.h + gap : 0); return o;
}
Image onBackdrop (const Image& shot, const Backdrop& b, const Beside& x, float k)
{
	if (!shot) return {};
	if (const bool cut = seeThrough (shot); cut && b.bar) { Backdrop q = b; q.bar = false; return onBackdrop (shot, q, x, k); } // (a star has no window around it)
	const bool cut = seeThrough (shot);
	const Plan p = plan ({0, 0, shot.w, shot.h}, b, x, k); if ((int64_t)p.w * p.h > 200000000) return shot;
	Image o (p.w, p.h);
	if (b.fill == Backdrop::own && x.picture && *x.picture) { const Image& i = *x.picture; const float f = std::max ((float)p.w / (float)i.w, (float)p.h / (float)i.h); const int cw = std::min (i.w, (int)std::ceil ((float)p.w / f)), ch = std::min (i.h, (int)std::ceil ((float)p.h / f)); o = resized (crop (i, {(i.w - cw) / 2, (i.h - ch) / 2, cw, ch}), p.w, p.h); }
	else if (b.fill == Backdrop::plain) std::fill (o.px.begin (), o.px.end (), 0xFF000000u | b.colour);
	else
	{
		const auto [from, to] = b.fill == Backdrop::gradient ? BLENDS[std::clamp (b.blend, 0, (int)std::size (BLENDS) - 1)] : coloursOf (x.bare && *x.bare ? *x.bare : shot); uint32_t seed = 5; const float len = (float)(p.w + p.h);
		for (int y = 0; y < p.h; y++) for (int n = 0; n < p.w; n++) { const float t = (float)(n + y) / len; seed = seed * 1664525 + 1013904223; const float grain = (float)(seed >> 24) / 256; uint32_t q = 0xFF000000u; for (int c = 0; c < 24; c += 8) q |= (uint32_t)std::min (255, (int)((float)((from >> c) & 255) * (1 - t) + (float)((to >> c) & 255) * t + grain)) << c; o.at (n, y) = q; } // (the grain keeps it from showing steps)
	}
	const float r = cut && !(b.two && x.second) ? 0 : std::min ({(float)b.round * 0.5f * k * p.f, (float)p.cards[0].w / 2, (float)p.cards[0].h / 2});
	if (b.shadow > 0)
	{
		const float reach = (10 + 0.55f * (float)b.shadow) * k * p.f, strong = 0.25f + 0.4f * (float)b.shadow / 100; const int q = std::max (1, (int)(reach / 8)), w = p.w / q + 2, h = p.h / q + 2; Image m (w, h, 0xFF000000u); // (worked out small, as it's soft)
		const Image form = cut ? resized (shot, p.cards.back ().w, p.cards.back ().h) : Image (); for (const Box& c : p.cards) { const Box low {c.x, c.y + (int)(reach * 0.35f), c.w, c.h}; for (int y = 0; y < h; y++) for (int n = 0; n < w; n++) if (corner (((float)n + 0.5f) * (float)q, ((float)y + 0.5f) * (float)q, low, r) > 0.5f) { if (cut && &c == &p.cards.back ()) { const int e = std::clamp ((int)(((float)n + 0.5f) * (float)q) - low.x, 0, form.w - 1), f = std::clamp ((int)(((float)y + 0.5f) * (float)q) - low.y, 0, form.h - 1); if (form.at (e, f) >> 24 < 128) continue; } m.at (n, y) = 0xFFFFFFFFu; } }
		m = blurred (m, std::max (1, (int)std::lround (reach / (float)q / 3)));
		for (int y = 0; y < p.h; y++) for (int n = 0; n < p.w; n++) { const float a = std::clamp (((float)n + 0.5f) / (float)q - 0.5f, 0.f, (float)w - 1), e = std::clamp (((float)y + 0.5f) / (float)q - 0.5f, 0.f, (float)h - 1); const int i = (int)a, j = (int)e, i2 = std::min (i + 1, w - 1), j2 = std::min (j + 1, h - 1); const float tx = a - (float)i, ty = e - (float)j; const auto v = [&] (int g, int f) { return (float)(m.at (g, f) & 255); }; const float s = ((v (i, j) * (1 - tx) + v (i2, j) * tx) * (1 - ty) + (v (i, j2) * (1 - tx) + v (i2, j2) * tx) * ty) / 255; if (s > 0.004f) o.at (n, y) = over (o.at (n, y), 0xFF000000u, s * strong); }
	}
	for (size_t n = 0; n < p.cards.size (); n++)
	{
		const Box& c = p.cards[n]; const Image card = resized (p.cards.size () == 2 && !n ? *x.second : shot, c.w, c.h - p.bar);
		for (int y = 0; y < c.h; y++) for (int m = 0; m < c.w; m++)
		{
			const int a = c.x + m, e = c.y + y; if (a < 0 || e < 0 || a >= o.w || e >= o.h) continue;
			uint32_t v; if (y < p.bar) { const float u = (float)p.bar / 34, cy = 17 * u; float dot = 0; for (int i = 0; i < 3; i++) dot = std::max (dot, std::clamp (5 * u - std::hypot ((float)m + 0.5f - (18 + 17 * (float)i) * u, (float)y + 0.5f - cy) + 0.5f, 0.f, 1.f)); v = over (0xFF1B1B1A, 0xFF6A6A66, dot); } else v = card.at (m, y - p.bar);
			const float in = (r > 0 && !(cut && n + 1 == p.cards.size ()) ? corner ((float)a + 0.5f, (float)e + 0.5f, c, r) : 1) * (float)(v >> 24) / 255; v |= 0xFF000000u; if (in > 0) o.at (a, e) = in >= 1 ? v : over (o.at (a, e), v, in);
		}
	}
	if (b.mark && (!b.name.empty () || x.logo))
	{
		float lum = 0; int n = 0; for (int y = std::max (0, o.h - (int)(40 * k)); y < o.h; y += 3) for (int m = std::max (0, o.w - (int)(200 * k)); m < o.w; m += 3) { const uint32_t q = o.at (m, y); lum += (float)(((q >> 16) & 255) * 3 + ((q >> 8) & 255) * 6 + (q & 255)); n++; }
		const uint32_t ink = lum / (float)std::max (1, n) > 1300 ? colour::bg : colour::white; const float edge = 14 * k, tall = 24 * k; float from = 0; const Image base = o;
		o = picture (o.w, o.h, [&] (Canvas& c) { float at = (float)o.w - edge; if (!b.name.empty ()) { const float w = c.width (b.name, 14 * k, true); c.text (b.name, rect (at - w - 2, (float)o.h - edge - tall, w + 4, tall), 14 * k, ink, true); at -= w + 10 * k; } if (x.logo && *x.logo) at -= (float)x.logo->w * tall / (float)x.logo->h; from = at; }, &base);
		if (x.logo && *x.logo) // (it can be see-through)
		{
			const Image& l = *x.logo; const int h2 = std::max (1, (int)tall), w2 = std::max (1, (int)((float)l.w * tall / (float)l.h)), left = (int)from, top = (int)((float)o.h - edge - tall);
			for (int y = 0; y < h2; y++) for (int m = 0; m < w2; m++)
			{
				const int a = left + m, e = top + y, x0 = m * l.w / w2, x1 = std::max (x0 + 1, (m + 1) * l.w / w2), y0 = y * l.h / h2, y1 = std::max (y0 + 1, (y + 1) * l.h / h2); if (a < 0 || e < 0 || a >= o.w || e >= o.h) continue;
				float s[4] {}; for (int j = y0; j < std::min (y1, l.h); j++) for (int i = x0; i < std::min (x1, l.w); i++) { const uint32_t q = l.at (i, j); const float t = (float)(q >> 24); s[3] += t; for (int c2 = 0; c2 < 3; c2++) s[c2] += (float)((q >> (8 * c2)) & 255) * t; }
				if (s[3] > 0) { uint32_t q = 0xFF000000u; for (int c2 = 0; c2 < 3; c2++) q |= (uint32_t)(s[c2] / s[3] + 0.5f) << (8 * c2); o.at (a, e) = over (o.at (a, e), q, s[3] / 255 / (float)((x1 - x0) * (y1 - y0))); }
			}
		}
	}
	return o;
}
} // namespace nabbshot
