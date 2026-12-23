#include "read.h"
#include <ReadBarcode.h>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <regex>
#include <thread>
#ifndef NO_WEB
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Storage.Streams.h>
#endif

namespace nabbshot
{
Image resized (const Image&, int, int);

#ifndef NO_WEB
static bool readWords (const Image& from, std::vector<Word>& out)
{
	using namespace winrt::Windows; using Ocr = Media::Ocr::OcrEngine;
	try
	{
		Ocr engine = Ocr::TryCreateFromUserProfileLanguages (); if (!engine) for (const auto& l : Ocr::AvailableRecognizerLanguages ()) if ((engine = Ocr::TryCreateFromLanguage (l))) break;
		if (!engine) return false;
		// Small text reads better bigger; and there's a limit to how big.
		const int most = (int)Ocr::MaxImageDimension (); float k = from.h < 1200 && from.w < 2400 ? 2.f : 1.f; k = std::min ({k, (float)most / (float)from.w, (float)most / (float)from.h}); if (from.w < 40 || from.h < 40) k = 1;
		Image big = k == 1 ? from : resized (from, (int)((float)from.w * k), (int)((float)from.h * k)); if (big.w < 40 || big.h < 40) { Image room (std::max (48, big.w + 16), std::max (48, big.h + 16), big.at (0, 0)); for (int y = 0; y < big.h; y++) std::copy_n (&big.px[(size_t)y * big.w], big.w, &room.at (8, 8 + y)); big = std::move (room); }
		const uint32_t n = (uint32_t)(big.px.size () * 4); Storage::Streams::Buffer b (n); b.Length (n); memcpy (b.data (), big.px.data (), n);
		const auto pic = Graphics::Imaging::SoftwareBitmap::CreateCopyFromBuffer (b, Graphics::Imaging::BitmapPixelFormat::Bgra8, big.w, big.h, Graphics::Imaging::BitmapAlphaMode::Ignore);
		const int off = from.w < 40 || from.h < 40 ? 8 : 0; int line = 0; for (const auto& l : engine.RecognizeAsync (pic).get ().Lines ()) { for (const auto& w : l.Words ()) { const auto r = w.BoundingRect (); Word x; x.text = w.Text ().c_str (); x.box = {(int)(r.X / k) - off, (int)(r.Y / k) - off, (int)std::ceil (r.Width / k), (int)std::ceil (r.Height / k)}; x.line = line; if (!x.text.empty ()) out.push_back (std::move (x)); } line++; }
		return true;
	}
	catch (const winrt::hresult_error&) { return false; }
}
#else
static bool readWords (const Image&, std::vector<Word>&) { return false; }
#endif

Reading readPicture (const Image& i, bool words, bool codes)
{
	Reading r; if (!i) return r;
	if (words) { r.able = readWords (i, r.words); arrange (r.words); }
	if (codes) try
	{
		ZXing::ReaderOptions o; o.setTryHarder (true); o.setTryRotate (true); o.setTryInvert (true); o.setMaxNumberOfSymbols (8);
		for (const auto& b : ZXing::ReadBarcodes (ZXing::ImageView ((const uint8_t*)i.px.data (), i.w, i.h, ZXing::ImageFormat::BGRA), o))
		{
			if (!b.isValid () || b.text ().empty ()) continue;
			const auto& p = b.position (); int l = i.w, t = i.h, e = 0, d = 0; for (const auto& q : p) { l = std::min (l, q.x); t = std::min (t, q.y); e = std::max (e, q.x); d = std::max (d, q.y); }
			r.codes.push_back ({wide (b.text ()), wide (ZXing::ToString (b.format ())), {l, t, e - l, d - t}});
		}
	} catch (const std::exception&) { /* nothing it can read */ }
	return r;
}

void arrange (std::vector<Word>& v)
{
	struct Line { int id, l, t, b, row; }; std::vector<Line> lines; for (const auto& w : v) { auto i = std::find_if (lines.begin (), lines.end (), [&] (const Line& x) { return x.id == w.line; }); if (i == lines.end ()) lines.push_back ({w.line, w.box.x, w.box.y, w.box.bottom (), 0}); else { i->l = std::min (i->l, w.box.x); i->t = std::min (i->t, w.box.y); i->b = std::max (i->b, w.box.bottom ()); } }
	std::sort (lines.begin (), lines.end (), [] (const Line& a, const Line& b) { return a.t + a.b < b.t + b.b; });
	int row = -1, top = 0, low = 0; for (auto& l : lines) { const int same = std::min (low, l.b) - std::max (top, l.t); if (row < 0 || same * 10 < std::min (low - top, l.b - l.t) * 6) { row++; top = l.t; low = l.b; } l.row = row; }
	for (auto& w : v) for (const auto& l : lines) if (l.id == w.line) { w.line = l.row; break; }
	std::stable_sort (v.begin (), v.end (), [] (const Word& a, const Word& b) { return a.line != b.line ? a.line < b.line : a.box.x < b.box.x; });
}
static bool eastern (wchar_t c) { return (c >= 0x3040 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0x3000 && c <= 0x303F) || (c >= 0xFF00 && c <= 0xFFEF); } // written without spaces
std::wstring textOf (const std::vector<Word>& v, size_t from, size_t to, bool one)
{
	std::wstring o;
	for (size_t i = from; i <= to && i < v.size (); i++)
	{
		if (i > from)
		{
			const auto& p = v[i - 1]; const auto& w = v[i]; const bool tight = !p.text.empty () && eastern (p.text.back ()) && eastern (w.text.front ());
			if (p.line == w.line) { const int gap = w.box.x - p.box.right (), tall = std::max (8, std::max (p.box.h, w.box.h)); if (gap * 10 > tall * 22) o += one ? L' ' : L'\t'; else if (!tight || gap * 10 > tall * 6) o += L' '; } // (a wide gap is another column)
			else if (one) { if (!o.empty () && o.back () == L'-' && o.size () > 1 && iswalpha (o[o.size () - 2])) o.pop_back (); else if (!tight) o += L' '; }
			else { o += L"\r\n"; const int tall = std::max (8, p.box.h); if (w.box.y - p.box.bottom () > tall * 3 / 2) o += L"\r\n"; } // (a paragraph's gap stays)
		}
		o += v[i].text;
	}
	return o;
}

static bool luhn (const std::wstring& d) { int s = 0; for (size_t i = 0; i < d.size (); i++) { int n = d[d.size () - 1 - i] - L'0'; if (i % 2) { n *= 2; if (n > 9) n -= 9; } s += n; } return s % 10 == 0; }
std::vector<Box> privateParts (const std::vector<Word>& v)
{
	static const std::wregex mail (LR"([A-Za-z0-9._%+\-]+ ?@ ?[A-Za-z0-9\-]+(?: ?\. ?[A-Za-z0-9\-]+)+)"), number (LR"(\+?\(?\d(?:[ .\-()/]{0,3}\d){6,18})"), date (LR"((?:19|20)\d\d[.\-/ ]\d\d?[.\-/ ]\d\d?.*|\d\d?[.\-/]\d\d?[.\-/](?:19|20)\d\d.*|\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})");
	std::vector<Box> o;
	for (size_t a = 0; a < v.size ();)
	{
		size_t e = a; std::wstring t; std::vector<size_t> who; while (e < v.size () && v[e].line == v[a].line) { if (e > a) { const bool far_ = (v[e].box.x - v[e - 1].box.right ()) * 10 > std::max (8, v[e].box.h) * 22; t += far_ ? L'\t' : L' '; who.push_back (e); } t += v[e].text; who.insert (who.end (), v[e].text.size (), e); e++; }
		const auto hide = [&] (size_t at, size_t n) { for (size_t w = who[at]; w <= who[at + n - 1]; w++) o.push_back (v[w].box); };
		for (std::wsregex_iterator i (t.begin (), t.end (), mail), end; i != end; ++i) hide ((size_t)i->position (), (size_t)i->length ());
		for (std::wsregex_iterator i (t.begin (), t.end (), number), end; i != end; ++i)
		{
			const std::wstring m = i->str (); std::wstring d; for (const wchar_t c : m) if (c >= L'0' && c <= L'9') d += c;
			const bool card = d.size () >= 13 && d.size () <= 19 && luhn (d), marked = m[0] == L'+' || m[0] == L'('; if (!card && std::regex_match (m, date)) continue;
			if (card || (d.size () >= 10 && d.size () <= 15) || (marked && d.size () >= 7)) hide ((size_t)i->position (), (size_t)i->length ());
		}
		a = e;
	}
	return o;
}
std::vector<Box> hiding (const std::vector<Word>& w)
{
	std::vector<Box> parts; for (const Box& b : privateParts (w)) { if (!parts.empty ()) { Box& p = parts.back (); if (b.cut ({b.x, p.y, b.w, p.h}).h * 2 > b.h && b.x - p.right () < std::max (p.h, b.h) * 3 / 2 && b.x >= p.x) { const int t = std::min (p.y, b.y), e = std::max (p.bottom (), b.bottom ()); p.w = std::max (p.right (), b.right ()) - p.x; p.y = t; p.h = e - t; continue; } } parts.push_back (b); } // (words side by side go as one)
	return parts;
}
std::vector<Block> blocksOf (const std::vector<Word>& w, size_t from, size_t to)
{
	std::vector<Block> v; std::vector<Box> lastRow; int row = -1; const auto join = [] (Box a, const Box& b) { const int r = std::max (a.right (), b.right ()), e = std::max (a.bottom (), b.bottom ()); a.x = std::min (a.x, b.x); a.y = std::min (a.y, b.y); a.w = r - a.x; a.h = e - a.y; return a; };
	std::vector<Block> parts; for (size_t i = from; i <= to && i < w.size (); i++) // what stands together on each row
	{
		if (w[i].line == row && !parts.empty () && w[i].box.x - parts.back ().box.right () < std::max (8, w[i].box.h) * 2) { parts.back ().text += (w[i].text.empty () || w[i].text[0] >= 0x2E80 ? L"" : L" ") + w[i].text; parts.back ().box = join (parts.back ().box, w[i].box); }
		else parts.push_back ({w[i].text, w[i].box, 1}); row = w[i].line;
	}
	for (const auto& p : parts) // and rows that read on from the one above
	{
		bool on = false; for (size_t i = v.size (); i-- > 0 && !on;)
		{
			Box& l = lastRow[i]; const int h = std::max (l.h, p.box.h); if (std::abs (l.x - p.box.x) < h && p.box.y - l.bottom () < h && p.box.y > l.y + l.h / 2 && l.h * 3 < p.box.h * 4 + 6 && p.box.h * 3 < l.h * 4 + 6 && l.w * 10 >= v[i].box.w * 7 && l.w > l.h * 9 && v[i].text.size () + p.text.size () < 400 && !wcschr (L".!?:", v[i].text.back ()))
			{ v[i].text += (p.text[0] >= 0x2E80 ? L"" : L" ") + p.text; v[i].box = join (v[i].box, p.box); v[i].lines++; l = p.box; on = true; }
		}
		if (!on) { v.push_back (p); lastRow.push_back (p.box); }
	}
	return v;
}
std::wstring wrapped (const std::wstring& t, float width, const std::function<float (const std::wstring&)>& measure)
{
	std::wstring all, line; for (size_t i = 0; i < t.size ();)
	{
		size_t e = i; while (e < t.size () && t[e] != L' ' && t[e] < 0x2E80) e++;
		if (e == i) e++; const std::wstring word = t.substr (i, e - i); i = e;
		if (word == L" " && line.empty ()) continue;
		if (!line.empty () && word != L" " && measure (line + word) > width) { while (!line.empty () && line.back () == L' ') line.pop_back (); all += line + L"\n"; line.clear (); }
		line += word;
	}
	return all + line;
}
bool isLink (const std::wstring& t) { if (t.size () > 2000) return false; for (const wchar_t c : t) if (c <= 32) return false; std::wstring s = t.substr (0, 8); for (auto& c : s) c = (wchar_t)towlower (c); return (s.rfind (L"http://", 0) == 0 && t.size () > 7) || (s.rfind (L"https://", 0) == 0 && t.size () > 8); }

struct Reader::Inside { std::mutex lock; std::condition_variable wake; std::deque<Job> now, later; bool stop = false; std::thread worker; };
Reader& Reader::get () { static Reader& r = *new Reader; return r; }
Reader::Reader () : in (new Inside)
{
	in->worker = std::thread ([i = in] {
		CoInitializeEx (nullptr, COINIT_MULTITHREADED); SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_BELOW_NORMAL);
		for (;;)
		{
			Job j; { std::unique_lock l (i->lock); i->wake.wait (l, [i] { return i->stop || !i->now.empty () || !i->later.empty (); }); if (i->stop) break; auto& q = i->now.empty () ? i->later : i->now; j = std::move (q.front ()); q.pop_front (); }
			if (j.load) { j.image = j.load (); j.part = {0, 0, j.image ? j.image->w : 0, j.image ? j.image->h : 0}; }
			if (j.image) j.done (readPicture (j.part == Box {0, 0, j.image->w, j.image->h} ? *j.image : crop (*j.image, j.part), j.words, j.codes));
		}
		CoUninitialize ();
	});
}
void Reader::ask (Job j, bool now) { { std::lock_guard l (in->lock); (now ? in->now : in->later).push_back (std::move (j)); } in->wake.notify_all (); }
void Reader::stop () { auto* i = get ().in; { std::lock_guard l (i->lock); i->stop = true; } i->wake.notify_all (); if (i->worker.joinable ()) i->worker.join (); }
} // namespace nabbshot
