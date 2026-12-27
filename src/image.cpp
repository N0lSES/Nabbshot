#include "image.h"
#include "ui.h"
#include <cstring>
#include <fstream>
#include <webp/decode.h>
#include <webp/encode.h>

namespace nabbshot
{
Image crop (const Image& i, Box b)
{
	b = b.cut ({0, 0, i.w, i.h});
	Image o (b.w, b.h);
	for (int y = 0; y < b.h; y++) std::copy_n (&i.px[(size_t)(b.y + y) * i.w + b.x], b.w, &o.px[(size_t)y * b.w]);
	return o;
}

// Three sliding averages, which come out as a smooth blur whatever its size.
static void slide (const uint32_t* in, uint32_t* out, int n, int step, int r)
{
	uint32_t s[3] = {}; const uint32_t full = (uint32_t)(2 * r + 1);
	const auto add = [&] (int k, int sign) { const uint32_t p = in[(ptrdiff_t)std::clamp (k, 0, n - 1) * step]; for (int c = 0; c < 3; c++) s[c] += (uint32_t)sign * ((p >> (8 * c)) & 255); };
	for (int k = -r; k <= r; k++) add (k, 1);
	for (int k = 0; k < n; k++)
	{
		out[(ptrdiff_t)k * step] = 0xFF000000u | (s[2] / full) << 16 | (s[1] / full) << 8 | (s[0] / full);
		add (k + r + 1, 1); add (k - r, -1);
	}
}
Image blurred (const Image& i, int r)
{
	Image a = i, b (i.w, i.h);
	if (!i || r < 1) return a;
	for (int pass = 0; pass < 3; pass++)
	{
		for (int y = 0; y < i.h; y++) slide (&a.px[(size_t)y * i.w], &b.px[(size_t)y * i.w], i.w, 1, r);
		for (int x = 0; x < i.w; x++) slide (&b.px[x], &a.px[x], i.h, i.w, r);
	}
	return a;
}
Image pixelated (const Image& i, int n)
{
	Image o (i.w, i.h); n = std::max (2, n);
	for (int y = 0; y < i.h; y += n) for (int x = 0; x < i.w; x += n)
	{
		const int w = std::min (n, i.w - x), h = std::min (n, i.h - y); uint32_t s[3] = {};
		for (int b = 0; b < h; b++) for (int a = 0; a < w; a++) { const uint32_t p = i.at (x + a, y + b); for (int c = 0; c < 3; c++) s[c] += (p >> (8 * c)) & 255; }
		const uint32_t k = (uint32_t)(w * h), p = 0xFF000000u | (s[2] / k) << 16 | (s[1] / k) << 8 | (s[0] / k);
		for (int b = 0; b < h; b++) std::fill_n (&o.at (x, y + b), w, p);
	}
	return o;
}

bool seeThrough (const Image& i) { for (const auto p : i.px) if (p < 0xFF000000u) return true; return false; }
Image solid (const Image& i, uint32_t behind)
{
	Image o = i; for (auto& p : o.px) if (const uint32_t t = p >> 24; t < 255) { uint32_t q = 0xFF000000u; for (int c = 0; c < 24; c += 8) q |= ((((p >> c) & 255) * t + ((behind >> c) & 255) * (255 - t) + 127) / 255) << c; p = q; } return o;
}
static std::vector<uint8_t> toWebp (const Image& i)
{
	WebPConfig c; WebPPicture p;
	if (!WebPConfigInit (&c) || !WebPPictureInit (&p) || !WebPConfigLosslessPreset (&c, 4)) return {};
	c.thread_level = 1; p.use_argb = 1; p.width = i.w; p.height = i.h;
	WebPMemoryWriter w; WebPMemoryWriterInit (&w); p.writer = WebPMemoryWrite; p.custom_ptr = &w;
	std::vector<uint8_t> out;
	if ((seeThrough (i) ? WebPPictureImportBGRA : WebPPictureImportBGRX) (&p, (const uint8_t*)i.px.data (), i.w * 4) && WebPEncode (&c, &p)) out.assign (w.mem, w.mem + w.size);
	WebPPictureFree (&p); WebPMemoryWriterClear (&w);
	return out;
}
std::vector<uint8_t> encode (const Image& i, Kind k)
{
	if (!i) return {};
	if (k == Kind::webp && i.w <= WEBP_MAX_DIMENSION && i.h <= WEBP_MAX_DIMENSION) return toWebp (i);
	const bool clear = seeThrough (i); if (clear && k == Kind::jpg) return encode (solid (i), k); // (a JPG has nothing to show through)
	IWICImagingFactory* wic = Ui::get ().wic.p;
	Com<IStream> s; Com<IWICBitmapEncoder> e; Com<IWICBitmapFrameEncode> f; Com<IPropertyBag2> bag; Com<IWICBitmap> b; Com<IWICFormatConverter> to;
	if (FAILED (CreateStreamOnHGlobal (nullptr, TRUE, s.put ())) || FAILED (wic->CreateEncoder (k == Kind::jpg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng, nullptr, e.put ()))) return {};
	e->Initialize (s.p, WICBitmapEncoderNoCache);
	if (FAILED (e->CreateNewFrame (f.put (), bag.put ()))) return {};
	if (k == Kind::jpg)
	{
		PROPBAG2 o[2] {}; VARIANT v[2]; wchar_t q[] = L"ImageQuality", sub[] = L"JpegYCrCbSubsampling";
		o[0].pstrName = q; VariantInit (&v[0]); v[0].vt = VT_R4; v[0].fltVal = 0.92f;
		o[1].pstrName = sub; VariantInit (&v[1]); v[1].vt = VT_UI1; v[1].bVal = WICJpegYCrCbSubsampling444; // red text stays sharp
		bag->Write (2, o, v);
	}
	f->Initialize (bag.p); f->SetSize ((UINT)i.w, (UINT)i.h);
	WICPixelFormatGUID g = clear ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR; f->SetPixelFormat (&g);
	if (FAILED (wic->CreateBitmapFromMemory ((UINT)i.w, (UINT)i.h, clear ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat32bppBGR, (UINT)i.w * 4, (UINT)(i.px.size () * 4), (BYTE*)i.px.data (), b.put ()))) return {};
	if (FAILED (wic->CreateFormatConverter (to.put ())) || FAILED (to->Initialize (b.p, g, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return {};
	if (FAILED (f->WriteSource (to.p, nullptr)) || FAILED (f->Commit ()) || FAILED (e->Commit ())) return {};
	STATSTG st {}; LARGE_INTEGER zero {}; ULONG got = 0; s->Stat (&st, STATFLAG_NONAME); s->Seek (zero, STREAM_SEEK_SET, nullptr);
	std::vector<uint8_t> out ((size_t)st.cbSize.QuadPart); s->Read (out.data (), (ULONG)out.size (), &got); out.resize (got);
	return out;
}
Image decode (const std::vector<uint8_t>& d, bool clear)
{
	int w = 0, h = 0;
	if (d.empty ()) return {};
	if (WebPGetInfo (d.data (), d.size (), &w, &h))
	{
		if (w <= 0 || h <= 0 || (int64_t)w * h > 400000000) return {};
		Image i (w, h);
		if (!WebPDecodeBGRAInto (d.data (), d.size (), (uint8_t*)i.px.data (), i.px.size () * 4, w * 4)) return {};
		if (!clear) for (auto& p : i.px) p |= 0xFF000000u;
		return i;
	}
	IWICImagingFactory* wic = Ui::get ().wic.p;
	Com<IWICStream> s; Com<IWICBitmapDecoder> e; Com<IWICBitmapFrameDecode> f; Com<IWICFormatConverter> to; UINT a = 0, b = 0;
	if (FAILED (wic->CreateStream (s.put ())) || FAILED (s->InitializeFromMemory ((BYTE*)d.data (), (DWORD)d.size ())) || FAILED (wic->CreateDecoderFromStream (s.p, nullptr, WICDecodeMetadataCacheOnDemand, e.put ()))) return {};
	if (FAILED (e->GetFrame (0, f.put ())) || FAILED (wic->CreateFormatConverter (to.put ())) || FAILED (to->Initialize (f.p, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return {};
	to->GetSize (&a, &b);
	if (!a || !b || (uint64_t)a * b > 400000000) return {};
	Image i ((int)a, (int)b);
	if (FAILED (to->CopyPixels (nullptr, a * 4, (UINT)(i.px.size () * 4), (BYTE*)i.px.data ()))) return {};
	if (!clear) for (auto& p : i.px) p |= 0xFF000000u;
	return i;
}

std::vector<uint8_t> readFile (const fs::path& p) { std::ifstream f (p, std::ios::binary); return {std::istreambuf_iterator<char> (f), {}}; }
bool writeFile (const fs::path& p, const std::vector<uint8_t>& d)
{
	std::error_code no; fs::create_directories (p.parent_path (), no);
	const fs::path part = p.wstring () + L".part"; // whole or not at all
	{ std::ofstream f (part, std::ios::binary | std::ios::trunc); f.write ((const char*)d.data (), (std::streamsize)d.size ()); if (!f.flush ()) { f.close (); fs::remove (part, no); return false; } }
	if (MoveFileExW (part.c_str (), p.c_str (), MOVEFILE_REPLACE_EXISTING)) return true;
	fs::remove (part, no); return false;
}

static HGLOBAL block (const void* a, size_t n, const void* b = nullptr, size_t m = 0)
{
	HGLOBAL g = GlobalAlloc (GMEM_MOVEABLE, n + m); if (!g) return nullptr;
	char* p = (char*)GlobalLock (g); memcpy (p, a, n); if (m) memcpy (p + n, b, m); GlobalUnlock (g);
	return g;
}
static bool openBoard (HWND h) { for (int i = 0; i < 12; i++) { if (OpenClipboard (h)) return true; Sleep (15); } return false; } // (another program may be looking at it)
static UINT pngFormat () { static const UINT f = RegisterClipboardFormatW (L"PNG"); return f; }
void givePng (const Image& i) { const auto d = encode (i, Kind::png); if (!d.empty ()) SetClipboardData (pngFormat (), block (d.data (), d.size ())); }
bool copyPicture (HWND h, const Image& i, bool later)
{
	if (!i) return false;
	BITMAPV5HEADER v {}; v.bV5Size = sizeof v; v.bV5Width = i.w; v.bV5Height = i.h; v.bV5Planes = 1; v.bV5BitCount = 32; v.bV5Compression = BI_RGB; v.bV5SizeImage = (DWORD)(i.px.size () * 4); v.bV5CSType = LCS_sRGB; v.bV5Intent = LCS_GM_IMAGES;
	std::vector<uint32_t> up (i.px.size ()); const Image flat = seeThrough (i) ? solid (i) : Image (); const Image& from = flat ? flat : i; // (these are kept bottom row first. On white, where it's been cut out: the PNG beside it shows through)
	for (int y = 0; y < i.h; y++) std::copy_n (&from.px[(size_t)y * i.w], i.w, &up[(size_t)(i.h - 1 - y) * i.w]);
	const auto png = later ? std::vector<uint8_t> () : encode (i, Kind::png);
	if (!openBoard (h)) return false;
	EmptyClipboard ();
	bool ok = false;
	if (later) SetClipboardData (pngFormat (), nullptr);
	else if (!png.empty ()) ok = SetClipboardData (pngFormat (), block (png.data (), png.size ())) != nullptr;
	ok = SetClipboardData (CF_DIBV5, block (&v, sizeof v, up.data (), up.size () * 4)) != nullptr || ok;
	CloseClipboard ();
	return ok;
}
bool copyText (HWND h, const std::wstring& t)
{
	if (!openBoard (h)) return false;
	EmptyClipboard (); const bool ok = SetClipboardData (CF_UNICODETEXT, block (t.c_str (), (t.size () + 1) * 2)) != nullptr; CloseClipboard ();
	return ok;
}

Tone::Tone () : curve (65537)
{
	for (int k = 0; k <= 65536; k++) { const double v = k / 65536.0; curve[k] = (uint8_t)std::lround (255 * (v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow (v, 1 / 2.4) - 0.055)); }
}
float Tone::half (uint16_t h)
{
	const int e = (h >> 10) & 31, m = h & 1023; const float s = h & 0x8000 ? -1.f : 1.f;
	return e == 31 ? (m ? 0.f : s * 65504.f) : s * (e ? std::ldexp ((float)(m + 1024), e - 25) : std::ldexp ((float)m, -24));
}
uint32_t Tone::operator() (float r, float g, float b, float top) const
{
	r = std::max (r, 0.f); g = std::max (g, 0.f); b = std::max (b, 0.f);
	const float m = std::max ({r, g, b});
	if (top > 1 && m > 0.6f) // Everything up to 0.6 stays as it is; what's brighter is folded in below white, keeping its colour.
	{
		const float k = 0.6f, x = (m - k) / (1 - k), t = (top - k) / (1 - k), y = x * (1 + x / (t * t)) / (1 + x), to = k + (1 - k) * std::min (y, 1.f);
		r *= to / m; g *= to / m; b *= to / m;
	}
	const auto c = [this] (float v) { return (uint32_t)curve[(size_t)(std::min (v, 1.f) * 65536.f)]; };
	return 0xFF000000u | c (r) << 16 | c (g) << 8 | c (b);
}
} // namespace nabbshot
