#include "clip.h"
#include "image.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <codecapi.h>
#include <cstdio>
#include <thread>

namespace nabbshot
{
static bool ready () { static const bool ok = SUCCEEDED (MFStartup (MF_VERSION, MFSTARTUP_LITE)); return ok; }
static constexpr int64_t SECOND = 10000000;

// ---------- Colours: pictures are RGB, video is brightness with colour at half the size (BT.709) ----------
void toNv12 (const uint32_t* px, size_t stride, int w, int h, std::vector<uint8_t>& out)
{
	out.resize ((size_t)w * h * 3 / 2); uint8_t *const Y = out.data (), *const C = Y + (size_t)w * h;
	const auto rows = [=] (int from, int to)
	{
		for (int y = from; y < to; y++) { const uint32_t* p = px + (size_t)y * stride; uint8_t* o = Y + (size_t)y * w; for (int x = 0; x < w; x++) { const uint32_t q = p[x]; o[x] = (uint8_t)((((q >> 16) & 255) * 47 + ((q >> 8) & 255) * 157 + (q & 255) * 16 + 128 + (16 << 8)) >> 8); } }
		for (int y = from; y < to; y += 2)
		{
			const uint32_t *p = px + (size_t)y * stride, *n = p + stride; uint8_t* o = C + (size_t)(y / 2) * w;
			for (int x = 0; x < w; x += 2) { const uint32_t a = p[x], b = p[x + 1], c = n[x], d = n[x + 1]; const int r = (int)(((a >> 16) & 255) + ((b >> 16) & 255) + ((c >> 16) & 255) + ((d >> 16) & 255)), g = (int)(((a >> 8) & 255) + ((b >> 8) & 255) + ((c >> 8) & 255) + ((d >> 8) & 255)), u = (int)((a & 255) + (b & 255) + (c & 255) + (d & 255)); o[x] = (uint8_t)((-26 * r - 86 * g + 112 * u + 512 + (128 << 10)) >> 10); o[x + 1] = (uint8_t)((112 * r - 102 * g - 10 * u + 512 + (128 << 10)) >> 10); }
		}
	};
	const int n = (size_t)w * h > 2500000 ? (int)std::clamp (std::thread::hardware_concurrency () / 2, 1u, 4u) : 1; if (n == 1) { rows (0, h); return; }
	std::vector<std::thread> v; const int each = (h / n + 1) & ~1; for (int i = 0; i < n; i++) v.emplace_back (rows, std::min (h, i * each), i == n - 1 ? h : std::min (h, (i + 1) * each)); for (auto& t : v) t.join ();
}
Image fromNv12 (const uint8_t* Y, const uint8_t* C, size_t stride, int w, int h)
{
	Image o (w, h); const auto b = [] (int v) { return (uint32_t)std::clamp (v >> 8, 0, 255); };
	for (int y = 0; y < h; y++) { const uint8_t *p = Y + (size_t)y * stride, *c = C + (size_t)(y / 2) * stride; for (int x = 0; x < w; x++) { const int l = (p[x] - 16) * 298 + 128, u = c[x & ~1] - 128, v = c[x | 1] - 128; o.at (x, y) = 0xFF000000u | b (l + 459 * v) << 16 | b (l - 55 * u - 136 * v) << 8 | b (l + 541 * u); } }
	return o;
}

// ---------- Writing ----------
struct Film { Com<IMFSinkWriter> w; DWORD video = 0; std::vector<DWORD> sound; std::vector<int64_t> said; bool bad = false; int64_t frames = 0; };
void FilmGone::operator() (Film* f) const { delete f; }
static Com<IMFMediaType> videoType (const GUID& kind, int w, int h, int fps)
{
	Com<IMFMediaType> t; if (FAILED (MFCreateMediaType (t.put ()))) return t;
	t->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetGUID (MF_MT_SUBTYPE, kind); t->SetUINT32 (MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive); MFSetAttributeSize (t.p, MF_MT_FRAME_SIZE, (UINT32)w, (UINT32)h); MFSetAttributeRatio (t.p, MF_MT_FRAME_RATE, (UINT32)fps, 1); MFSetAttributeRatio (t.p, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
	t->SetUINT32 (MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709); t->SetUINT32 (MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709); t->SetUINT32 (MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709); t->SetUINT32 (MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235); return t;
}
static bool sounds (Film& f, int n)
{
	for (int i = 0; i < n; i++)
	{
		Com<IMFMediaType> o, p; DWORD at = 0; if (FAILED (MFCreateMediaType (o.put ())) || FAILED (MFCreateMediaType (p.put ()))) return false;
		for (auto* t : {o.p, p.p}) { t->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16); t->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); t->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, 2); }
		o->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC); o->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 20000); p->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM); p->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, 4); p->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 192000);
		if (FAILED (f.w->AddStream (o.p, &at)) || FAILED (f.w->SetInputMediaType (at, p.p, nullptr))) return false; f.sound.push_back (at); f.said.push_back (0);
	}
	return true;
}
static FilmPtr open (const fs::path& to, bool card, const std::function<bool (Film&)>& fill)
{
	if (!ready ()) return nullptr; FilmPtr f (new Film); Com<IMFAttributes> a; MFCreateAttributes (a.put (), 4); a->SetUINT32 (MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, card); a->SetGUID (MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
	std::error_code no; fs::create_directories (to.parent_path (), no); if (FAILED (MFCreateSinkWriterFromURL (to.c_str (), nullptr, a.p, f->w.put ())) || !fill (*f) || FAILED (f->w->BeginWriting ())) return nullptr; return f;
}
FilmPtr newFilm (const fs::path& to, int w, int h, int fps, int bitrate, int n)
{
	for (const bool card : {true, false}) // the graphics card's encoder, or Windows' own
	{
		auto f = open (to, card, [&] (Film& f)
		{
			auto o = videoType (MFVideoFormat_H264, w, h, fps), i = videoType (MFVideoFormat_NV12, w, h, fps); if (!o || !i) return false; o->SetUINT32 (MF_MT_AVG_BITRATE, (UINT32)bitrate); o->SetUINT32 (MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High); o->SetUINT32 (MF_MT_MAX_KEYFRAME_SPACING, (UINT32)fps);
			i->SetUINT32 (MF_MT_DEFAULT_STRIDE, (UINT32)w); if (FAILED (f.w->AddStream (o.p, &f.video)) || FAILED (f.w->SetInputMediaType (f.video, i.p, nullptr))) return false; return sounds (f, n);
		});
		if (f) return f;
	}
	return nullptr;
}
static bool give (Film& f, DWORD to, const void* d, size_t n, int64_t at, int64_t lasts)
{
	Com<IMFMediaBuffer> b; Com<IMFSample> s; BYTE* p = nullptr; if (f.bad || FAILED (MFCreateMemoryBuffer ((DWORD)n, b.put ())) || FAILED (b->Lock (&p, nullptr, nullptr))) return false; memcpy (p, d, n); b->Unlock (); b->SetCurrentLength ((DWORD)n);
	if (FAILED (MFCreateSample (s.put ())) || FAILED (s->AddBuffer (b.p))) return false; s->SetSampleTime (at); s->SetSampleDuration (lasts); if (FAILED (f.w->WriteSample (to, s.p))) f.bad = true; return !f.bad;
}
bool addFrame (Film& f, const std::vector<uint8_t>& d, int64_t at, int64_t lasts) { f.frames++; return give (f, f.video, d.data (), d.size (), at, lasts); }
bool addSound (Film& f, int t, const int16_t* d, size_t n)
{
	if ((size_t)t >= f.sound.size ()) return false; auto& said = f.said[(size_t)t];
	while (n) { const size_t k = std::min<size_t> (n, 9600); if (!give (f, f.sound[(size_t)t], d, k * 4, said * SECOND / 48000, (int64_t)k * SECOND / 48000)) return false; said += (int64_t)k; d += k * 2; n -= k; } return true;
}
bool finish (Film& f) { const bool ok = f.frames > 0 && SUCCEEDED (f.w->Finalize ()) && !f.bad; f.w = {}; return ok; }

// ---------- Reading ----------
static Com<IMFSourceReader> reader (const fs::path& p) { Com<IMFSourceReader> r; if (ready ()) if (FAILED (MFCreateSourceReaderFromURL (p.c_str (), nullptr, r.put ()))) r = {}; return r; }
static std::vector<DWORD> streams (IMFSourceReader* r, const GUID& major) { std::vector<DWORD> v; Com<IMFMediaType> t; for (DWORD i = 0; SUCCEEDED (r->GetNativeMediaType (i, 0, t.put ())); i++) { GUID g {}; t->GetGUID (MF_MT_MAJOR_TYPE, &g); if (g == major) v.push_back (i); } return v; }
ClipInfo clipInfo (const fs::path& p)
{
	ClipInfo c; const auto r = reader (p); if (!r) return c; const auto v = streams (r.p, MFMediaType_Video); if (v.empty ()) return c; Com<IMFMediaType> t; r->GetNativeMediaType (v[0], 0, t.put ()); UINT32 w = 0, h = 0, a = 30, b = 1; MFGetAttributeSize (t.p, MF_MT_FRAME_SIZE, &w, &h); MFGetAttributeRatio (t.p, MF_MT_FRAME_RATE, &a, &b);
	MFVideoArea z {}; if (SUCCEEDED (t->GetBlob (MF_MT_MINIMUM_DISPLAY_APERTURE, (UINT8*)&z, sizeof z, nullptr)) && z.Area.cx > 0) { w = (UINT32)z.Area.cx; h = (UINT32)z.Area.cy; }
	PROPVARIANT q; PropVariantInit (&q); if (SUCCEEDED (r->GetPresentationAttribute ((DWORD)MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &q))) c.length = (double)q.uhVal.QuadPart / SECOND; PropVariantClear (&q);
	c.w = (int)w; c.h = (int)h; c.fps = std::clamp (b ? (int)std::lround ((double)a / b) : 30, 5, 120); c.sounds = (int)streams (r.p, MFMediaType_Audio).size (); return c;
}
class Seen // the pictures of a video, one after the other
{
public:
	Seen (const fs::path& p, const ClipInfo& c, double from) : info (c), r (reader (p))
	{
		if (!r) return; const auto v = streams (r.p, MFMediaType_Video); if (v.empty ()) { r = {}; return; } at = v[0]; r->SetStreamSelection ((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE); r->SetStreamSelection (at, TRUE);
		Com<IMFMediaType> t; MFCreateMediaType (t.put ()); t->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetGUID (MF_MT_SUBTYPE, MFVideoFormat_NV12); if (FAILED (r->SetCurrentMediaType (at, nullptr, t.p))) { r = {}; return; }
		if (from > 0) { PROPVARIANT q; PropVariantInit (&q); q.vt = VT_I8; q.hVal.QuadPart = (int64_t)(from * SECOND); r->SetCurrentPosition (GUID_NULL, q); } shape (); fetch ();
	}
	explicit operator bool () const { return r && (now || next); }
	bool upTo (int64_t t) { bool changed = false; while (next && (nextAt <= t || !now)) { now = next; next = {}; changed = true; fetch (); } return changed; } // true: there's a new one to show
	Image image () const
	{
		Com<IMFMediaBuffer> b; if (!now || FAILED (now->ConvertToContiguousBuffer (b.put ()))) return {}; Com<IMF2DBuffer> two; BYTE* p = nullptr; LONG pitch = 0; Image i; const int w = std::min (info.w, wide_), h = std::min (info.h, tall_);
		if (SUCCEEDED (b.as (two)) && SUCCEEDED (two->Lock2D (&p, &pitch))) { DWORD n = 0; b->GetCurrentLength (&n); i = fromNv12 (p, p + (size_t)pitch * tall_, (size_t)pitch, w, h); two->Unlock2D (); return i; }
		DWORD n = 0; if (FAILED (b->Lock (&p, nullptr, &n))) return {}; if (n >= (size_t)wide_ * tall_ * 3 / 2) i = fromNv12 (p, p + (size_t)wide_ * tall_, (size_t)wide_, w, h); b->Unlock (); return i;
	}
private:
	void shape () { Com<IMFMediaType> t; UINT32 w = 0, h = 0; if (SUCCEEDED (r->GetCurrentMediaType (at, t.put ()))) MFGetAttributeSize (t.p, MF_MT_FRAME_SIZE, &w, &h); wide_ = (int)w; tall_ = (int)h; }
	void fetch () { for (int tries = 0; tries < 10000; tries++) { DWORD f = 0; LONGLONG t = 0; Com<IMFSample> s; if (FAILED (r->ReadSample (at, 0, nullptr, &f, &t, s.put ())) || (f & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))) return; if (f & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) shape (); if (s) { next = s; nextAt = t; return; } } }
	ClipInfo info; Com<IMFSourceReader> r; DWORD at = 0; Com<IMFSample> now, next; int64_t nextAt = 0; int wide_ = 0, tall_ = 0;
};
Image frameAt (const fs::path& p, double t) { const auto c = clipInfo (p); if (!c) return {}; Seen s (p, c, t); if (!s) return {}; s.upTo ((int64_t)(t * SECOND)); return s.image (); }
std::vector<int16_t> soundOf (const fs::path& p, int track)
{
	std::vector<int16_t> o; if (p.extension () == L".wav") { const auto d = readFile (p); if (d.size () > 44) { o.resize ((d.size () - 44) / 4 * 2); memcpy (o.data (), d.data () + 44, o.size () * 2); } return o; }
	const auto r = reader (p); if (!r) return o; const auto v = streams (r.p, MFMediaType_Audio); if ((size_t)track >= v.size ()) return o; const DWORD at = v[(size_t)track]; r->SetStreamSelection ((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE); r->SetStreamSelection (at, TRUE);
	Com<IMFMediaType> t; MFCreateMediaType (t.put ()); t->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM); t->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16); if (FAILED (r->SetCurrentMediaType (at, nullptr, t.p))) return o; UINT32 rate = 48000, many = 2; if (SUCCEEDED (r->GetCurrentMediaType (at, t.put ()))) { t->GetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate); t->GetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, &many); } if (rate != 48000 || many != 2) return o; // (Nabbshot's own always are)
	for (;;) { DWORD f = 0; LONGLONG when = 0; Com<IMFSample> s; if (FAILED (r->ReadSample (at, 0, nullptr, &f, &when, s.put ())) || (f & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))) break; Com<IMFMediaBuffer> b; BYTE* d = nullptr; DWORD n = 0; if (!s || FAILED (s->ConvertToContiguousBuffer (b.put ())) || FAILED (b->Lock (&d, nullptr, &n))) continue; o.insert (o.end (), (const int16_t*)d, (const int16_t*)d + n / 2); b->Unlock (); }
	return o;
}
bool Wave::open (const fs::path& p) { std::error_code no; fs::create_directories (p.parent_path (), no); file = _wfopen (p.c_str (), L"wb"); frames = 0; if (file) head (); return file != nullptr; }
void Wave::head () { const uint32_t n = (uint32_t)std::min<int64_t> (frames * 4, 0xFFFFFF00), v[] = {0x46464952, n + 36, 0x45564157, 0x20746D66, 16, 0x00020001, 48000, 192000, 0x00100004, 0x61746164, n}; fwrite (v, 4, 11, (FILE*)file); }
void Wave::add (const int16_t* d, size_t n) { if (file && n) { fwrite (d, 4, n, (FILE*)file); frames += (int64_t)n; } }
void Wave::close () { if (!file) return; fseek ((FILE*)file, 0, SEEK_SET); head (); fclose ((FILE*)file); file = nullptr; }

// ---------- The finished clip ----------
Plan planFor (const ClipInfo& c, double seconds, double mb, int n, double now)
{
	Plan p {c.w, c.h, c.fps, (int)std::clamp (std::max (now, (double)c.w * c.h * c.fps * 0.09), 1e6, 8e7)}; if (mb <= 0) return p;
	const double room = mb * 1e6 * 8 * 0.94 / std::max (0.2, seconds) - n * 162000.0 - 8000; p.bitrate = (int)std::clamp (room, 80000.0, (double)p.bitrate); const auto worth = [&] { return (double)p.bitrate / ((double)p.w * p.h * p.fps); };
	if (worth () < 0.05 && p.fps > 30) p.fps = 30;
	if (worth () < 0.035) { const double k = std::max (std::sqrt (worth () / 0.035), std::min (1.0, 320.0 / std::max (1, std::min (c.w, c.h)))); p.w = std::max (64, (int)(c.w * k) & ~1); p.h = std::max (64, (int)(c.h * k) & ~1); }
	if (worth () < 0.02 && p.fps > 15) p.fps = 15;
	return p;
}
static std::vector<int16_t> cut (const std::vector<int16_t>& s, double a, double b, float loud) { const size_t from = std::min (s.size () / 2, (size_t)(a * 48000)), n = (size_t)((b - a) * 48000); std::vector<int16_t> o (n * 2); const size_t have = std::min (n, s.size () / 2 - from); for (size_t i = 0; i < have * 2; i++) o[i] = (int16_t)std::clamp ((float)s[from * 2 + i] * loud, -32768.f, 32767.f); return o; }
struct Frame // what a shot is on: worked out once, then each picture goes in its place
{
	Image dark; std::vector<uint8_t> cover; Box in; // cover: how much of the picture shows at each pixel
	void set (const Image& first, const Make& m)
	{
		Beside b = m.beside; b.bare = std::make_shared<const Image> (first); dark = onBackdrop (Image (first.w, first.h, 0xFF000000), m.drop, b, 1); const Image light = onBackdrop (Image (first.w, first.h, 0xFFFFFFFF), m.drop, b, 1); cover.resize (dark.px.size ()); int x0 = dark.w, y0 = dark.h, x1 = 0, y1 = 0;
		for (int y = 0; y < dark.h; y++) for (int x = 0; x < dark.w; x++) { const int c = (int)((light.at (x, y) >> 8) & 255) - (int)((dark.at (x, y) >> 8) & 255); if (c > 0) { cover[(size_t)y * dark.w + x] = (uint8_t)c; x0 = std::min (x0, x); y0 = std::min (y0, y); x1 = std::max (x1, x + 1); y1 = std::max (y1, y + 1); } } in = {x0, y0, std::max (0, x1 - x0), std::max (0, y1 - y0)};
	}
	Image put (const Image& i) const
	{
		Image o = dark; const Image r = i.w == in.w && i.h == in.h ? Image () : resized (i, in.w, in.h); const Image& s = r ? r : i;
		for (int y = 0; y < in.h; y++) for (int x = 0; x < in.w; x++) { const size_t n = (size_t)(in.y + y) * o.w + in.x + x; const uint32_t c = cover[n], p = s.at (x, y); if (c == 255) { o.px[n] = p; continue; } if (!c) continue; const uint32_t d = o.px[n]; const auto mix = [&] (int k) { return std::min (255u, ((d >> k) & 255) + ((p >> k) & 255) * c / 255) << k; }; o.px[n] = 0xFF000000u | mix (16) | mix (8) | mix (0); } return o;
	}
};
static bool copyVideo (const Make& m, const ClipInfo& c, const std::vector<std::vector<int16_t>>& s, std::atomic<float>& part, std::atomic<bool>& stop) // the picture exactly as it is, with new sound
{
	const auto r = reader (m.from); if (!r) return false; const auto v = streams (r.p, MFMediaType_Video); if (v.empty ()) return false; Com<IMFMediaType> t; r->SetStreamSelection ((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE); r->SetStreamSelection (v[0], TRUE); if (FAILED (r->GetNativeMediaType (v[0], 0, t.put ()))) return false;
	auto f = open (m.to, false, [&] (Film& f) { return SUCCEEDED (f.w->AddStream (t.p, &f.video)) && SUCCEEDED (f.w->SetInputMediaType (f.video, t.p, nullptr)) && sounds (f, (int)s.size ()); }); if (!f) return false; std::vector<size_t> given (s.size ());
	const auto speak = [&] (int64_t to) { for (size_t i = 0; i < s.size (); i++) { const size_t end = std::min (s[i].size () / 2, (size_t)(to * 48000 / SECOND)); if (end > given[i]) { addSound (*f, (int)i, &s[i][given[i] * 2], end - given[i]); given[i] = end; } } };
	while (!stop) { DWORD fl = 0; LONGLONG at = 0; Com<IMFSample> q; if (FAILED (r->ReadSample (v[0], 0, nullptr, &fl, &at, q.put ()))) return false; if (q) { if (FAILED (f->w->WriteSample (f->video, q.p))) return false; f->frames++; speak (at + SECOND / 2); part = (float)std::min (1.0, (double)at / SECOND / c.length); } if (fl & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) break; }
	speak (INT64_MAX / 48000 / 2 / SECOND * SECOND); return !stop && finish (*f);
}
bool make (const Make& m, std::atomic<float>& part, std::atomic<bool>& stop, std::wstring& problem)
{
	part = 0; const auto c = clipInfo (m.from); if (!c) { problem = L"The recording couldn't be read."; return false; }
	const double a = std::clamp (m.a, 0.0, c.length), b = m.b > 0 ? std::clamp (m.b, a, c.length) : c.length, seconds = b - a; if (seconds < 0.05) { problem = L"There's nothing left to save."; return false; }
	std::error_code no; const auto size = [&] (const fs::path& p) { const auto n = fs::file_size (p, no); return no ? 0.0 : (double)n; }; fs::create_directories (m.to.parent_path (), no);
	Frame frame; const auto at = [&] (int k, int fps) { return a + (double)k / fps; };
	if (m.gif)
	{
		int fps = 15, wide = std::min (960, c.w); if (m.set) wide = std::min (800, c.w);
		for (int tries = 0; tries < 7; tries++)
		{
			const int n = std::max (1, (int)(seconds * fps)); std::vector<Image> like; const auto fit = [&] (const Image& i) { const Image f = m.set ? frame.put (i) : Image (); const Image& s = f ? f : i; const int w = std::min (wide, s.w); return w == s.w ? s : resized (s, w, std::max (1, s.h * w / s.w)); };
			if (m.set && !frame.dark) frame.set (frameAt (m.from, a), m);
			for (int i = 0; i < 8; i++) { const Image f = frameAt (m.from, a + seconds * i / 8); if (f) like.push_back (fit (f)); } if (like.empty ()) { problem = L"The recording couldn't be read."; return false; }
			Seen s (m.from, c, a); Gif g (like[0].w, like[0].h, like); size_t room = m.most > 0 ? (size_t)(m.most * 1e6) : SIZE_MAX; Image last; (void)room;
			for (int i = 0; i < n && !stop; i++) { if (s.upTo ((int64_t)(at (i, fps) * SECOND) + 1) || !last) last = fit (s.image ()); if (!last) break; g.add (last, (i + 1) * 100 / fps - i * 100 / fps); part = (float)(i + 1) / (float)n; }
			if (stop) return false; const auto d = g.done (); if (d.size () <= room || tries == 6) { if (d.size () > room) problem = L"It couldn't be made that small. Try a shorter part, or a video."; else if (!writeFile (m.to, d)) problem = L"It couldn't be saved there."; return problem.empty (); }
			const double over = std::sqrt ((double)room / (double)d.size ()) * 0.95; if (over < 0.75 && fps > 8) fps = fps == 15 ? 10 : 8; wide = std::max (120, (int)(wide * std::clamp (over, 0.4, 0.95)));
		}
		return false;
	}
	// The sound: from the two files beside the recording, or the video's own
	std::vector<std::vector<int16_t>> s; const bool two = !m.pc.empty () || !m.mic.empty (); { std::vector<std::vector<int16_t>> v; if (two) { if (!m.pc.empty () && m.pcLoud > 0) v.push_back (cut (soundOf (m.pc), a, b, m.pcLoud)); if (!m.mic.empty () && m.micLoud > 0) v.push_back (cut (soundOf (m.mic), a, b, m.micLoud)); } else for (int i = 0; i < c.sounds && m.pcLoud > 0; i++) v.push_back (cut (soundOf (m.from, i), a, b, m.pcLoud)); if (v.size () > 1 && !m.apart && two) { auto& x = v[0]; for (size_t i = 0; i < x.size (); i++) x[i] = (int16_t)std::clamp ((int)x[i] + v[1][i], -32768, 32767); v.resize (1); } s = std::move (v); }
	const double now = size (m.from) * 8 / c.length; const double as = now / 8 * seconds + (double)s.size () * 20500 * seconds; const bool whole = a < 0.02 && b > c.length - 0.05;
	if (whole && !m.set && (m.most <= 0 || as < m.most * 0.97e6)) { if (copyVideo (m, c, s, part, stop) && (m.most <= 0 || size (m.to) <= m.most * 1e6)) return true; if (stop) return false; }
	ClipInfo out = c; if (m.set) { frame.set (frameAt (m.from, a), m); out.w = frame.dark.w & ~1; out.h = frame.dark.h & ~1; if (out.w > 3840 || out.h > 2160) { const double k = std::min (3840.0 / out.w, 2160.0 / out.h); out.w = (int)(out.w * k) & ~1; out.h = (int)(out.h * k) & ~1; } }
	double most = m.most; for (int tries = 0; tries < 4 && !stop; tries++)
	{
		const Plan p = planFor (out, seconds, most, (int)s.size (), now); auto f = newFilm (m.to, p.w, p.h, p.fps, p.bitrate, (int)s.size ()); if (!f) { problem = L"Windows couldn't make the video. Some versions need the Media Feature Pack."; return false; }
		Seen v (m.from, c, a); const int n = std::max (1, (int)std::ceil (seconds * p.fps - 0.01)); std::vector<uint8_t> yuv; std::vector<size_t> given (s.size ()); bool ok = (bool)v;
		for (int i = 0; ok && i < n && !stop; i++)
		{
			if (v.upTo ((int64_t)(at (i, p.fps) * SECOND) + SECOND / 1000) || yuv.empty ()) { Image q = v.image (); if (!q) { ok = false; break; } if (m.set) q = frame.put (q); if (q.w != p.w || q.h != p.h) q = q.w - p.w >= 0 && q.w - p.w < 2 && q.h - p.h >= 0 && q.h - p.h < 2 ? crop (q, {0, 0, p.w, p.h}) : resized (q, p.w, p.h); toNv12 (q.px.data (), (size_t)q.w, q.w, q.h, yuv); }
			ok = addFrame (*f, yuv, i * SECOND / p.fps, SECOND / p.fps); for (size_t k = 0; ok && k < s.size (); k++) { const size_t end = i == n - 1 ? s[k].size () / 2 : std::min (s[k].size () / 2, (size_t)((int64_t)(i + 1) * 48000 / p.fps)); if (end > given[k]) { ok = addSound (*f, (int)k, &s[k][given[k] * 2], end - given[k]); given[k] = end; } } part = (float)(i + 1) / (float)n;
		}
		ok = !stop && ok && finish (*f); f.reset (); if (stop) break; if (!ok) { problem = L"The video couldn't be made. Is there room on the disk?"; break; }
		if (m.most <= 0 || size (m.to) <= m.most * 1e6) return true; most *= m.most * 1e6 / size (m.to) * 0.94;
	}
	if (!stop && problem.empty ()) problem = L"It couldn't be made that small. Try a shorter part."; fs::remove (m.to, no); return false;
}
} // namespace nabbshot
