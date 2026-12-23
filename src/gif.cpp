// Animated GIFs: one set of 255 colours for all of it, and only what changed from frame to frame.
#include "clip.h"

namespace nabbshot
{
static std::vector<uint32_t> choose (const std::vector<Image>& like) // splits the box of colours that's widest for how much it's used, until there are 255
{
	std::vector<uint32_t> count (32768); std::vector<uint64_t> sum (32768 * 3); size_t all = 0; for (const auto& i : like) all += i.px.size (); const size_t step = std::max<size_t> (1, all / 400000);
	for (const auto& i : like) for (size_t n = 0; n < i.px.size (); n += step) { const uint32_t p = i.px[n]; const size_t k = ((p >> 9) & 0x7C00) | ((p >> 6) & 0x3E0) | ((p >> 3) & 31); count[k]++; sum[k * 3] += (p >> 16) & 255; sum[k * 3 + 1] += (p >> 8) & 255; sum[k * 3 + 2] += p & 255; }
	struct Bin { uint8_t c[3]; uint32_t n; }; struct Part { size_t a, b; int wide, way; double worth; }; std::vector<Bin> v; for (size_t k = 0; k < 32768; k++) if (count[k]) v.push_back ({{(uint8_t)(sum[k * 3] / count[k]), (uint8_t)(sum[k * 3 + 1] / count[k]), (uint8_t)(sum[k * 3 + 2] / count[k])}, count[k]});
	if (v.empty ()) return {0};
	const auto part = [&] (size_t a, size_t b) { Part p {a, b, 0, 0, 0}; uint64_t n = 0; for (size_t i = a; i < b; i++) n += v[i].n; for (int w = 0; w < 3; w++) { int lo = 255, hi = 0; for (size_t i = a; i < b; i++) { lo = std::min (lo, (int)v[i].c[w]); hi = std::max (hi, (int)v[i].c[w]); } if (hi - lo > p.wide) { p.wide = hi - lo; p.way = w; } } p.worth = p.wide * std::pow ((double)n, 0.35); return p; };
	std::vector<Part> parts {part (0, v.size ())};
	while (parts.size () < 255)
	{
		const auto best = std::max_element (parts.begin (), parts.end (), [] (const Part& x, const Part& y) { return (x.b - x.a > 1 ? x.worth : -1) < (y.b - y.a > 1 ? y.worth : -1); }); if (best->b - best->a < 2 || !best->wide) break;
		const Part p = *best; std::sort (v.begin () + (ptrdiff_t)p.a, v.begin () + (ptrdiff_t)p.b, [w = p.way] (const Bin& x, const Bin& y) { return x.c[w] < y.c[w]; });
		const int mid = (v[p.a].c[p.way] + v[p.b - 1].c[p.way]) / 2; size_t cut = p.a + 1; while (cut < p.b - 1 && v[cut].c[p.way] <= mid) cut++;
		*best = part (p.a, cut); parts.push_back (part (cut, p.b));
	}
	std::vector<uint32_t> r; for (const auto& p : parts) { uint64_t c[3] {}, n = 0; for (size_t i = p.a; i < p.b; i++) { for (int w = 0; w < 3; w++) c[w] += (uint64_t)v[i].c[w] * v[i].n; n += v[i].n; } r.push_back ((uint32_t)(c[0] / n) << 16 | (uint32_t)(c[1] / n) << 8 | (uint32_t)(c[2] / n)); }
	return r;
}
static void word (std::vector<uint8_t>& o, int v) { o.push_back ((uint8_t)v); o.push_back ((uint8_t)(v >> 8)); }
Gif::Gif (int a, int b, const std::vector<Image>& like) : w (a), h (b), colours (choose (like))
{
	look.resize (32768); for (size_t k = 0; k < 32768; k++) { const int r = (int)((k >> 10) * 255 / 31), g = (int)(((k >> 5) & 31) * 255 / 31), u = (int)((k & 31) * 255 / 31); int best = 1 << 30; for (size_t i = 0; i < colours.size (); i++) { const int dr = r - (int)(colours[i] >> 16), dg = g - (int)((colours[i] >> 8) & 255), db = u - (int)(colours[i] & 255), d = dr * dr * 3 + dg * dg * 6 + db * db; if (d < best) { best = d; look[k] = (uint8_t)i; } } }
	for (const char c : std::string ("GIF89a")) out.push_back ((uint8_t)c);
	word (out, w); word (out, h); out.push_back (0xF7); out.push_back (0); out.push_back (0); for (size_t i = 0; i < 256; i++) { const uint32_t c = i < colours.size () ? colours[i] : 0; out.push_back ((uint8_t)(c >> 16)); out.push_back ((uint8_t)(c >> 8)); out.push_back ((uint8_t)c); }
	for (const uint8_t c : {0x21, 0xFF, 0x0B}) out.push_back (c); for (const char c : std::string ("NETSCAPE2.0")) out.push_back ((uint8_t)c); for (const uint8_t c : {3, 1, 0, 0, 0}) out.push_back (c); // (again and again)
}
void Gif::add (const Image& i, int t)
{
	std::vector<uint8_t> now ((size_t)w * h); for (size_t n = 0; n < now.size (); n++) { const uint32_t p = i.px[n]; now[n] = look[((p >> 9) & 0x7C00) | ((p >> 6) & 0x3E0) | ((p >> 3) & 31)]; }
	if (!first && now == before) { wait += t; return; }
	frame (now, t); before = std::move (now); first = false;
}
void Gif::stay () { if (wait && last) { const int d = std::min (65535, (out[last] | out[last + 1] << 8) + wait); out[last] = (uint8_t)d; out[last + 1] = (uint8_t)(d >> 8); } wait = 0; } // (nothing had changed: the last one stays longer)
void Gif::frame (const std::vector<uint8_t>& now, int t)
{
	int x0 = 0, y0 = 0, x1 = w, y1 = h;
	if (!first)
	{
		const auto row = [&] (int y) { return std::equal (&now[(size_t)y * w], &now[(size_t)y * w] + w, &before[(size_t)y * w]); }; while (y0 < y1 - 1 && row (y0)) y0++; while (y1 > y0 + 1 && row (y1 - 1)) y1--;
		const auto column = [&] (int x) { for (int y = y0; y < y1; y++) if (now[(size_t)y * w + x] != before[(size_t)y * w + x]) return false; return true; }; while (x0 < x1 - 1 && column (x0)) x0++; while (x1 > x0 + 1 && column (x1 - 1)) x1--;
	}
	stay (); for (const uint8_t c : {0x21, 0xF9, 0x04, first ? 0x04 : 0x05}) out.push_back (c); last = out.size (); word (out, t); out.push_back (255); out.push_back (0);
	out.push_back (0x2C); word (out, x0); word (out, y0); word (out, x1 - x0); word (out, y1 - y0); out.push_back (0); out.push_back (8);
	uint8_t block[255]; int have = 0, bits = 0; uint32_t hold = 0; const auto byte = [&] (uint8_t b) { block[have++] = b; if (have == 255) { out.push_back (255); out.insert (out.end (), block, block + 255); have = 0; } }; int size = 9; const auto put = [&] (int code) { hold |= (uint32_t)code << bits; bits += size; while (bits >= 8) { byte ((uint8_t)hold); hold >>= 8; bits -= 8; } };
	static thread_local std::vector<int32_t> key, val; key.assign (1 << 14, -1); val.resize (1 << 14); int next = 258, run = -1; put (256);
	for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++)
	{
		const size_t n = (size_t)y * w + x; const int c = !first && now[n] == before[n] ? 255 : now[n]; if (run < 0) { run = c; continue; }
		const int32_t k = run << 8 | c; uint32_t s = ((uint32_t)k * 2654435761u) >> 18; while (key[s] >= 0 && key[s] != k) s = (s + 1) & 16383;
		if (key[s] == k) { run = val[s]; continue; }
		put (run); run = c; if (next < 4096) { key[s] = k; val[s] = next++; if (next - 1 == 1 << size && size < 12) size++; } else { put (256); key.assign (1 << 14, -1); next = 258; size = 9; }
	}
	put (run); put (257); if (bits) byte ((uint8_t)hold); if (have) { out.push_back ((uint8_t)have); out.insert (out.end (), block, block + have); } out.push_back (0);
}
std::vector<uint8_t> Gif::done () { stay (); out.push_back (0x3B); return std::move (out); }
} // namespace nabbshot
