#include "record.h"
#include "store.h"
#include "ui.h"
#include <audioclient.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <mmdeviceapi.h>

namespace nabbshot
{
static int64_t ticks () { LARGE_INTEGER n; QueryPerformanceCounter (&n); return n.QuadPart; }
static double perSecond () { static const double f = [] { LARGE_INTEGER n; QueryPerformanceFrequency (&n); return (double)n.QuadPart; } (); return f; }

void Zooming::click (double t, double cx, double cy) { if (z < 1.02) { x = cx; y = cy; } until = t + 2.5; }
bool Zooming::step (double t, double dt, double mx, double my, int w, int h)
{
	const double to = t < until ? 2 : 1, k = 1 - std::exp (-dt * 7), wz = z, wx = x, wy = y; z += (to - z) * k; if (std::abs (z - to) < 0.002) z = to;
	const double hw = w / z / 2, hh = h / z / 2, m = 0.55; double gx = x, gy = y; if (mx < x - hw * m) gx = mx + hw * m; if (mx > x + hw * m) gx = mx - hw * m; if (my < y - hh * m) gy = my + hh * m; if (my > y + hh * m) gy = my - hh * m; // (follows the pointer once it nears an edge)
	x += (gx - x) * k; y += (gy - y) * k; x = std::clamp (x, hw, w - hw); y = std::clamp (y, hh, h - hh); return std::abs (z - wz) > 1e-4 || (z > 1 && std::abs (x - wx) + std::abs (y - wy) > 0.05);
}
std::wstring keysDown (const std::function<bool (int)>& down, int v)
{
	if (v == VK_SHIFT || v == VK_CONTROL || v == VK_MENU || (v >= VK_LSHIFT && v <= VK_RMENU) || v == VK_LWIN || v == VK_RWIN || v < 8) return {};
	const bool c = down (VK_CONTROL), a = down (VK_MENU), w = down (VK_LWIN) || down (VK_RWIN), f = v >= VK_F1 && v <= VK_F24; if (!c && !a && !w && !f && v != VK_SNAPSHOT) return {}; if (c && a && down (VK_RMENU) && !w && !f) return {}; // (AltGr types letters)
	return keysName ({(UINT)v, (UINT)((c ? MOD_CONTROL : 0) | (a ? MOD_ALT : 0) | (w ? MOD_WIN : 0) | (down (VK_SHIFT) ? MOD_SHIFT : 0))});
}

// ---------- The picture ----------
class Screen // one screen as it changes: from the graphics card, or the ordinary way where that doesn't work
{
public:
	Screen (Box a, bool hdr_) : w (a.w), h (a.h)
	{
		HMONITOR m = MonitorFromPoint ({a.x + a.w / 2, a.y + a.h / 2}, MONITOR_DEFAULTTONEAREST); MONITORINFO i {}; i.cbSize = sizeof i; GetMonitorInfoW (m, &i); on = Box::of (i.rcMonitor); (void)hdr_;
		Com<IDXGIFactory1> f; if (SUCCEEDED (CreateDXGIFactory1 (__uuidof (IDXGIFactory1), f.out ())))
		{
			Com<IDXGIAdapter1> ad; Com<IDXGIOutput> o; for (UINT k = 0; !dev && SUCCEEDED (f->EnumAdapters1 (k, ad.put ())); k++) for (UINT j = 0; SUCCEEDED (ad->EnumOutputs (j, o.put ())); j++) { DXGI_OUTPUT_DESC d {}; o->GetDesc (&d); if (d.Monitor != m) continue; if (SUCCEEDED (D3D11CreateDevice (ad.p, D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, dev.put (), nullptr, ctx.put ())) && d.Rotation <= DXGI_MODE_ROTATION_IDENTITY) output = o; break; }
		}
		if (!dev) for (const auto t : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) if (SUCCEEDED (D3D11CreateDevice (nullptr, t, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, dev.put (), nullptr, ctx.put ()))) break;
		screen = GetDC (nullptr); mem = CreateCompatibleDC (screen); BITMAPINFO b {}; b.bmiHeader = {sizeof (BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}; dib = CreateDIBSection (mem, &b, DIB_RGB_COLORS, (void**)&bits, nullptr, 0); was = SelectObject (mem, dib);
	}
	~Screen () { SelectObject (mem, was); DeleteObject (dib); DeleteDC (mem); ReleaseDC (nullptr, screen); }
	Com<ID3D11Device> dev; Com<ID3D11DeviceContext> ctx; bool card () const { return (bool)dup; }
	bool prepare (ID2D1RenderTarget* rt) // where each new picture goes
	{
		const D2D1_BITMAP_PROPERTIES p {{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}, 96, 96}; bitmap = {}; tex = {};
		if (dev && output)
		{
			D3D11_TEXTURE2D_DESC d {}; d.Width = (UINT)w; d.Height = (UINT)h; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; Com<IDXGISurface> s;
			if (SUCCEEDED (dev->CreateTexture2D (&d, nullptr, tex.put ())) && SUCCEEDED (tex.as (s))) rt->CreateSharedBitmap (__uuidof (IDXGISurface), s.p, &p, bitmap.put ()); if (bitmap) again (); if (!dup) { bitmap = {}; tex = {}; output = {}; }
		}
		if (!bitmap) rt->CreateBitmap ({(UINT32)w, (UINT32)h}, nullptr, 0, &p, bitmap.put ()); return (bool)bitmap;
	}
	ID2D1Bitmap* picture () { return bitmap.p; }
	bool look (int x, int y, bool must) // true: it's different
	{
		const Box a = Box {std::clamp (x, on.x, std::max (on.x, on.right () - w)), std::clamp (y, on.y, std::max (on.y, on.bottom () - h)), w, h}; const bool moved = !(a == at); at = a;
		if (output)
		{
			if (!dup && ticks () > tryAt) again ();
			if (dup)
			{
				DXGI_OUTDUPL_FRAME_INFO i {}; Com<IDXGIResource> r; const HRESULT hr = dup->AcquireNextFrame (0, &i, r.put ()); if (hr == DXGI_ERROR_WAIT_TIMEOUT) { if (moved && whole) { take (whole.p); return true; } return false; }
				if (FAILED (hr)) { dup = {}; tryAt = ticks () + (int64_t)(perSecond () / 4); return false; } // (a game took the screen over, or the lock screen came up)
				bool fresh = false; Com<ID3D11Texture2D> t; if ((i.LastPresentTime.QuadPart || !whole) && SUCCEEDED (r.as (t))) { D3D11_TEXTURE2D_DESC d; t->GetDesc (&d); if (!whole) { d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = d.MiscFlags = 0; dev->CreateTexture2D (&d, nullptr, whole.put ()); } if (whole) { ctx->CopyResource (whole.p, t.p); take (whole.p); fresh = true; } }
				dup->ReleaseFrame (); return fresh;
			}
			return false;
		}
		(void)must; BitBlt (mem, 0, 0, w, h, screen, a.x, a.y, SRCCOPY | CAPTUREBLT); GdiFlush (); uint64_t sum = 1469598103934665603ull; const size_t n = (size_t)w * h / 2; const auto* q = (const uint64_t*)bits; for (size_t k = 0; k < n; k++) sum = (sum ^ q[k]) * 1099511628211ull; if (sum == print && !moved) return false; print = sum;
		bitmap->CopyFromMemory (nullptr, bits, (UINT32)w * 4); return true;
	}
	Box at;
private:
	void again () { Com<IDXGIOutput1> one; whole = {}; tryAt = ticks () + (int64_t)(perSecond () / 4); if (SUCCEEDED (output.as (one))) one->DuplicateOutput (dev.p, dup.put ()); } // (this way HDR screens come as ordinary colours)
	void take (ID3D11Texture2D* t) { const int x = at.x - on.x, y = at.y - on.y; const D3D11_BOX b {(UINT)x, (UINT)y, 0, (UINT)(x + w), (UINT)(y + h), 1}; ctx->CopySubresourceRegion (tex.p, 0, 0, 0, 0, t, 0, &b); }
	int w, h; Box on; Com<IDXGIOutput> output; Com<IDXGIOutputDuplication> dup; Com<ID3D11Texture2D> tex, whole; Com<ID2D1Bitmap> bitmap; int64_t tryAt = 0; HDC screen = nullptr, mem = nullptr; HBITMAP dib = nullptr; HGDIOBJ was = nullptr; uint32_t* bits = nullptr; uint64_t print = 0;
};
static Image cursorImage (HCURSOR c, POINT& hot) // with how see-through it is, colours already multiplied by it
{
	ICONINFO i {}; if (!GetIconInfo (c, &i)) return {}; BITMAP b {}; GetObjectW (i.hbmColor ? i.hbmColor : i.hbmMask, sizeof b, &b); const int w = b.bmWidth, h = i.hbmColor ? b.bmHeight : b.bmHeight / 2; hot = {(LONG)i.xHotspot, (LONG)i.yHotspot}; if (i.hbmColor) DeleteObject (i.hbmColor); if (i.hbmMask) DeleteObject (i.hbmMask); if (w < 1 || h < 1 || w > 512 || h > 512) return {};
	Image on[2]; for (int k = 0; k < 2; k++) { on[k] = Image (w, h); BITMAPINFO q {}; q.bmiHeader = {sizeof (BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}; uint32_t* p = nullptr; HDC d = CreateCompatibleDC (nullptr); HBITMAP m = CreateDIBSection (d, &q, DIB_RGB_COLORS, (void**)&p, nullptr, 0); HGDIOBJ o = SelectObject (d, m); for (int n = 0; n < w * h; n++) p[n] = k ? 0xFFFFFF : 0; DrawIconEx (d, 0, 0, c, w, h, 0, nullptr, DI_NORMAL); GdiFlush (); for (int n = 0; n < w * h; n++) on[k].px[(size_t)n] = p[n]; SelectObject (d, o); DeleteObject (m); DeleteDC (d); }
	Image r (w, h); for (size_t n = 0; n < r.px.size (); n++) { const uint32_t black = on[0].px[n] & 0xFFFFFF, white = on[1].px[n] & 0xFFFFFF; const int d = (int)((white >> 8) & 255) - (int)((black >> 8) & 255); r.px[n] = d < 0 ? 0xFF000000u : (uint32_t)(255 - d) << 24 | black; } return r; // (one that inverts what's under it becomes black)
}
class Stage // where each picture of the video is put together
{
public:
	Stage (Screen& s, int a, int b) : from (s), w (a), h (b)
	{
		D2D1CreateFactory (D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof (ID2D1Factory), nullptr, (void**)d2d.put ()); if (!d2d) return; const D2D1_RENDER_TARGET_PROPERTIES p {D2D1_RENDER_TARGET_TYPE_DEFAULT, {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}, 96, 96};
		if (s.dev)
		{
			D3D11_TEXTURE2D_DESC d {}; d.Width = (UINT)w; d.Height = (UINT)h; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE; Com<IDXGISurface> f;
			if (SUCCEEDED (s.dev->CreateTexture2D (&d, nullptr, tex.put ())) && SUCCEEDED (tex.as (f))) d2d->CreateDxgiSurfaceRenderTarget (f.p, &p, rt.put ()); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; if (rt) s.dev->CreateTexture2D (&d, nullptr, read.put ()); if (!read) rt = {};
		}
		if (!rt) { read = {}; Com<IWICImagingFactory> wic; if (SUCCEEDED (CoCreateInstance (CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof (IWICImagingFactory), wic.out ())) && SUCCEEDED (wic->CreateBitmap ((UINT)w, (UINT)h, GUID_WICPixelFormat32bppBGR, WICBitmapCacheOnLoad, paper.put ()))) { auto q = p; q.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE; d2d->CreateWicBitmapRenderTarget (paper.p, &q, rt.put ()); } }
	}
	bool pixels (const std::function<void (const uint32_t*, size_t)>& use)
	{
		if (read) { D3D11_MAPPED_SUBRESOURCE m {}; from.ctx->CopyResource (read.p, tex.p); if (FAILED (from.ctx->Map (read.p, 0, D3D11_MAP_READ, 0, &m))) return false; use ((const uint32_t*)m.pData, m.RowPitch / 4); from.ctx->Unmap (read.p, 0); return true; }
		Com<IWICBitmapLock> l; UINT stride = 0, n = 0; BYTE* p = nullptr; if (FAILED (paper->Lock (nullptr, WICBitmapLockRead, l.put ()))) return false; l->GetStride (&stride); l->GetDataPointer (&n, &p); use ((const uint32_t*)p, stride / 4); return true;
	}
	Com<ID2D1Factory> d2d; Com<ID2D1RenderTarget> rt;
private:
	Screen& from; int w, h; Com<ID3D11Texture2D> tex, read; Com<IWICBitmap> paper;
};
Box Recorder::fitting (Box a, Box on)
{
	a = a.cut (on); a.w = std::max (a.w, std::min (160, on.w)); a.h = std::max (a.h, std::min (120, on.h)); a.w &= ~1; a.h &= ~1; a.x = std::clamp (a.x, on.x, on.right () - a.w); a.y = std::clamp (a.y, on.y, on.bottom () - a.h); return a;
}
Recorder::Recorder (Box a, Recording r, fs::path f) : area (a), set (r), folder (std::move (f)), px (a.x), py (a.y)
{
	std::error_code no; fs::create_directories (folder, no); Ui::get (); got.video = folder / L"video.mp4"; film = std::thread ([this] { run (); }); if (set.pc) ears[0] = std::thread ([this] { listen (false); }); if (set.mic) ears[1] = std::thread ([this] { listen (true); });
}
Recorder::~Recorder () { stop (); }
double Recorder::seconds () const { std::lock_guard l (lock); if (!began) return 0; return (double)((held ? heldAt : ticks ()) - began - away) / perSecond (); }
void Recorder::pause (bool on) { std::lock_guard l (lock); if (on == held || !began) return; if (on) heldAt = ticks (); else away += ticks () - heldAt; held = on; }
Taken Recorder::stop () { quit = true; for (auto* t : {&film, &ears[0], &ears[1]}) if (t->joinable ()) t->join (); std::error_code no; for (auto* w : {&got.pc, &got.mic}) if (!w->empty () && fs::file_size (*w, no) <= 44) { fs::remove (*w, no); w->clear (); } return got; }
void Recorder::run ()
{
	CoInitializeEx (nullptr, COINIT_MULTITHREADED); const HANDLE tick = CreateWaitableTimerExW (nullptr, nullptr, 2 /* high resolution */, TIMER_ALL_ACCESS), timer = tick ? tick : CreateWaitableTimerW (nullptr, FALSE, nullptr);
	{
		Screen from (area, false); double k = std::min ({1.0, 4096.0 / std::max (area.w, area.h), 2304.0 / std::min (area.w, area.h)}); const int w = (int)(area.w * k) & ~1, h = (int)(area.h * k) & ~1; k = (double)w / area.w; Stage stage (from, w, h); FilmPtr out;
		if (stage.rt && from.prepare (stage.rt.p)) out = newFilm (got.video, w, h, set.fps, (int)std::clamp ((double)w * h * set.fps * 0.14, 3e6, 8e7), 0);
		if (!out) got.problem = L"Windows couldn't make the video. Some versions need the Media Feature Pack."; got.w = w; got.h = h;
		const Canvas c (stage.rt.p); Com<IDWriteTextFormat> letters; UINT dpi = 96; if (const HMONITOR m = MonitorFromPoint ({area.x + area.w / 2, area.y + area.h / 2}, MONITOR_DEFAULTTONEAREST)) { using F = HRESULT (WINAPI*) (HMONITOR, int, UINT*, UINT*); UINT y = 0; if (const HMODULE q = LoadLibraryExW (L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) if (const auto g = (F)(void*)GetProcAddress (q, "GetDpiForMonitor")) g (m, 0, &dpi, &y); }
		const float s = (float)(dpi / 96.0 * k), f = 16 * s; auto& ui = Ui::get (); ui.dw->CreateTextFormat (L"Space Mono", ui.fonts.p, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, f, L"en", letters.put ()); if (letters) { letters->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_CENTER); letters->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_CENTER); letters->SetWordWrapping (DWRITE_WORD_WRAPPING_NO_WRAP); }
		std::vector<uint8_t> yuv; int64_t last = -1; double before = 0, checked = 0; Zooming zoom; struct Ring { double x, y, t; }; std::vector<Ring> rings; bool pressed = false, busy = true; std::wstring keys; double keysAt = -9; std::vector<bool> were (256); HCURSOR shape = nullptr; Com<ID2D1Bitmap> arrow; D2D1_SIZE_F arrowSize {}; POINT hot {}, mouse {-9999, -9999}; bool shown = false, lookLate = false;
		const auto down = [] (int v) { return (GetAsyncKeyState (v) & 0x8000) != 0; };
		{ std::lock_guard l (lock); began = ticks (); } // (the clock starts once everything is ready)
		while (out && !quit)
		{
			const double t = seconds (); const int64_t n = (int64_t)(t * set.fps); if (held || n <= last) { LARGE_INTEGER wait; wait.QuadPart = held ? -200000 : -(int64_t)std::max (2000.0, ((double)(last + 1) / set.fps - t) * 1e7); SetWaitableTimer (timer, &wait, 0, nullptr, nullptr, FALSE); WaitForSingleObject (timer, 100); if (held) { before = t; continue; } if ((int64_t)(seconds () * set.fps) <= last) continue; }
			const double now = seconds (), dt = std::clamp (now - before, 0.0, 0.2); before = now; bool different = from.look (px, py, yuv.empty ()); const Box& a = from.at;
			CURSORINFO ci {}; ci.cbSize = sizeof ci; const bool there = GetCursorInfo (&ci) && (ci.flags & CURSOR_SHOWING); if (there != shown || (there && (ci.ptScreenPos.x != mouse.x || ci.ptScreenPos.y != mouse.y || ci.hCursor != shape))) different = true; shown = there; mouse = ci.ptScreenPos;
			if (there && ci.hCursor != shape) { shape = ci.hCursor; arrow = {}; const Image q = cursorImage (shape, hot); const D2D1_BITMAP_PROPERTIES p {{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96}; if (q) stage.rt->CreateBitmap ({(UINT32)q.w, (UINT32)q.h}, q.px.data (), (UINT32)q.w * 4, &p, arrow.put ()); arrowSize = {(float)q.w, (float)q.h}; }
			const double mx = mouse.x - a.x, my = mouse.y - a.y; const bool inside = mx >= 0 && my >= 0 && mx < a.w && my < a.h, click = down (GetSystemMetrics (SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) || down (GetSystemMetrics (SM_SWAPBUTTON) ? VK_LBUTTON : VK_RBUTTON);
			if (click && !pressed && inside) { if (set.clicks) rings.push_back ({mx, my, now}); if (set.zoom) zoom.click (now, mx, my); } if (click && inside && set.zoom) zoom.until = std::max (zoom.until, now + 1.5); pressed = click; std::erase_if (rings, [&] (const Ring& r) { return now - r.t > 0.5; });
			if (set.keys) for (int v = 8; v < 255; v++) { const bool d = down (v); if (d && !were[(size_t)v]) if (const auto x = keysDown (down, v); !x.empty ()) { keys = x; keysAt = now; } were[(size_t)v] = d; }
			const bool moving = zoom.step (now, dt, std::clamp (mx, 0.0, (double)a.w), std::clamp (my, 0.0, (double)a.h), a.w, a.h), alive = moving || !rings.empty () || now - keysAt < 1.7 || (set.clicks && click && inside);
			if (different || alive || busy || yuv.empty ())
			{
				busy = alive; auto* rt = stage.rt.p; const double z = zoom.z * k, ox = (zoom.z > 1 ? zoom.x - a.w / zoom.z / 2 : 0), oy = (zoom.z > 1 ? zoom.y - a.h / zoom.z / 2 : 0); const auto X = [&] (double v) { return (float)((v - ox) * z); }; const auto Y = [&] (double v) { return (float)((v - oy) * z); };
				rt->BeginDraw (); const D2D1_RECT_F all {X (0), Y (0), X (a.w), Y (a.h)}; rt->DrawBitmap (from.picture (), &all, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
				const auto circle = [&] (double x, double y, float r, float solid) { const D2D1_ELLIPSE e {{X (x), Y (y)}, r, r}; rt->FillEllipse (&e, c.brush (0xFFD23F, 0.22f * solid).p); rt->DrawEllipse (&e, c.brush (0xFFD23F, solid).p, 3 * s); };
				for (const auto& r : rings) { const float q = (float)((now - r.t) / 0.5); circle (r.x, r.y, (12 + 20 * (1 - (1 - q) * (1 - q))) * s, 1 - q * q); } if (set.clicks && click && inside) circle (mx, my, 14 * s, 0.9f);
				if (there && arrow) { const float q = (float)z; const D2D1_RECT_F r {X (mx) - (float)hot.x * q, Y (my) - (float)hot.y * q, X (mx) + (arrowSize.width - (float)hot.x) * q, Y (my) + (arrowSize.height - (float)hot.y) * q}; rt->DrawBitmap (arrow.p, &r, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr); }
				if (now - keysAt < 1.7 && letters)
				{
					const float solid = (float)std::clamp ((1.7 - (now - keysAt)) / 0.3, 0.0, 1.0), hh = 40 * s, gap = 6 * s; std::vector<std::wstring> v; for (size_t i = 0; i < keys.size ();) { const size_t e = std::min (keys.find (L" + ", i), keys.size ()); v.push_back (keys.substr (i, e - i)); i = e + 3; } float total = -gap; for (const auto& x : v) total += (float)x.size () * f * 0.612f + 28 * s + gap;
					float x = ((float)w - total) / 2; const float y = (float)h - hh - 28 * s; for (const auto& one : v) { const float ww = (float)one.size () * f * 0.612f + 28 * s; const auto r = rect (x, y, ww, hh); c.fill (r, colour::bg, 0.92f * solid); c.frame (r, colour::strong, std::max (1.f, s), solid); rt->DrawText (one.c_str (), (UINT32)one.size (), letters.p, &r, c.brush (colour::text, solid).p, D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL); x += ww + gap; }
				}
				if (FAILED (rt->EndDraw ())) { got.problem = L"The graphics card stopped answering."; break; }
				const bool ok = stage.pixels ([&] (const uint32_t* p, size_t stride) { toNv12 (p, stride, w, h, yuv); if (!got.look || (now > 1 && got.look.w && !lookLate)) { got.look = Image (w, h); for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) got.look.at (x, y) = p[(size_t)y * stride + x] | 0xFF000000u; lookLate = now > 1; } }); if (!ok) { got.problem = L"The graphics card stopped answering."; break; }
			}
			const int64_t at = (int64_t)(now * set.fps); if (at <= last) continue; if (!addFrame (*out, yuv, at * 10000000 / set.fps, 10000000 / set.fps)) { got.problem = L"The video couldn't be written. Is there room on the disk?"; break; } last = at;
			if (now - checked > 2) { checked = now; ULARGE_INTEGER room; if (GetDiskFreeSpaceExW (folder.c_str (), &room, nullptr, nullptr) && room.QuadPart < 400000000) { got.problem = L"The disk is nearly full, so it stopped here."; break; } }
		}
		if (out && last >= 0) { const double t = (double)(last + 1) / set.fps; if (finish (*out)) got.length = t; else if (got.problem.empty ()) got.problem = L"The video couldn't be finished."; }
	}
	if (timer) CloseHandle (timer); ended = true; CoUninitialize ();
}

// ---------- The sound ----------
void Recorder::listen (bool mic)
{
	CoInitializeEx (nullptr, COINIT_MULTITHREADED); Wave out; const fs::path to = folder / (mic ? L"mic.wav" : L"pc.wav"); auto& loud = mic ? micLoud : pcLoud;
	const WAVEFORMATEX f {WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0}; Com<IAudioClient> client; Com<IAudioCaptureClient> in; int64_t tryAt = 0; std::vector<int16_t> quiet (9600);
	const auto connect = [&]
	{
		client = {}; in = {}; tryAt = ticks () + (int64_t)perSecond (); Com<IMMDeviceEnumerator> e; Com<IMMDevice> d; if (FAILED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), e.out ())) || FAILED (e->GetDefaultAudioEndpoint (mic ? eCapture : eRender, eConsole, d.put ())) || FAILED (d->Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, client.out ()))) { client = {}; return; }
		if (FAILED (client->Initialize (AUDCLNT_SHAREMODE_SHARED, (mic ? 0 : AUDCLNT_STREAMFLAGS_LOOPBACK) | 0x80000000 /* any format */ | 0x08000000, 2000000, 0, &f, nullptr)) || FAILED (client->GetService (__uuidof (IAudioCaptureClient), in.out ())) || FAILED (client->Start ())) { client = {}; in = {}; }
	};
	connect (); if (out.open (to)) (mic ? got.mic : got.pc) = to;
	const auto fill = [&] (int64_t want) { while (out.frames < want) out.add (quiet.data (), (size_t)std::min<int64_t> (4800, want - out.frames)); };
	while (!quit)
	{
		Sleep (10); if (!in) { if (ticks () > tryAt) connect (); } UINT32 n = 0; bool lost = false;
		while (in && SUCCEEDED (in->GetNextPacketSize (&n)) && n)
		{
			BYTE* d = nullptr; DWORD fl = 0; UINT32 k = 0; const HRESULT hr = in->GetBuffer (&d, &k, &fl, nullptr, nullptr); if (FAILED (hr)) { lost = true; break; } const int64_t want = (int64_t)(seconds () * 48000);
			if (!held && want && out.frames < want + 9600) { fill (want - (int64_t)k - 4800); if (fl & AUDCLNT_BUFFERFLAGS_SILENT) { if (quiet.size () < (size_t)k * 2) quiet.resize ((size_t)k * 2); out.add (quiet.data (), k); } else { const auto* s = (const int16_t*)d; out.add (s, k); int top = 0; for (UINT32 i = 0; i < k * 2; i++) top = std::max (top, std::abs ((int)s[i])); const float l = (float)top / 32768; if (l > loud) loud = l; } } in->ReleaseBuffer (k);
		}
		if (in && (lost || client->GetCurrentPadding (&n) == AUDCLNT_E_DEVICE_INVALIDATED)) { in = {}; client = {}; tryAt = ticks (); } // (another device, or unplugged)
		if (!held) fill ((int64_t)(seconds () * 48000) - 9600); // (nothing playing gives nothing at all, and time still goes by)
	}
	if (client) client->Stop (); fill ((int64_t)(seconds () * 48000)); out.close (); in = {}; client = {}; CoUninitialize ();
}
} // namespace nabbshot
