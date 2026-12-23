#include "grab.h"
#include "image.h"
#include <d3d11.h>
#include <dwmapi.h>
#include <dxgi1_6.h>
#include <shellscalingapi.h>
#include <optional>

namespace nabbshot
{
static float scaleOf (HMONITOR m)
{
	static const auto f = (HRESULT (WINAPI*) (HMONITOR, int, UINT*, UINT*))(void*)GetProcAddress (LoadLibraryW (L"shcore.dll"), "GetDpiForMonitor");
	UINT x = 96, y = 96; if (f) f (m, 0, &x, &y);
	return (float)x / 96;
}
std::vector<Monitor> monitors ()
{
	std::vector<Monitor> v;
	EnumDisplayMonitors (nullptr, nullptr, [] (HMONITOR h, HDC, LPRECT r, LPARAM p) -> BOOL {
		MONITORINFO i {}; i.cbSize = sizeof i; GetMonitorInfoW (h, &i);
		((std::vector<Monitor>*)p)->push_back ({Box::of (*r), scaleOf (h), (i.dwFlags & MONITORINFOF_PRIMARY) != 0, false, h}); return TRUE;
	}, (LPARAM)&v);
	return v;
}
const Monitor& Desk::monitorAt (int a, int b) const
{
	const Monitor* best = &monitors.front (); int64_t least = INT64_MAX;
	for (const auto& m : monitors)
	{
		const int64_t dx = std::max ({m.box.x - a, a - m.box.right () + 1, 0}), dy = std::max ({m.box.y - b, b - m.box.bottom () + 1, 0}), d = dx * dx + dy * dy;
		if (d < least) { least = d; best = &m; }
	}
	return *best;
}
const Window* Desk::windowAt (int a, int b) const { for (const auto& w : windows) if (w.box.has (a, b)) return &w; return nullptr; }

std::wstring programName (HWND h)
{
	DWORD id = 0; GetWindowThreadProcessId (h, &id);
	const HANDLE p = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id); if (!p) return {};
	wchar_t f[1024]; DWORD n = 1024; const bool ok = QueryFullProcessImageNameW (p, 0, f, &n); CloseHandle (p);
	if (!ok) return {};
	std::wstring name = fs::path (f).stem ().wstring ();
	if (_wcsicmp (name.c_str (), L"ApplicationFrameHost") == 0) return {}; // (Windows' own frame around a Store app: its title says more)
	DWORD no = 0; const DWORD size = GetFileVersionInfoSizeW (f, &no); std::vector<char> d (size);
	struct Lang { WORD l, c; }* lang = nullptr; UINT k = 0;
	if (size && GetFileVersionInfoW (f, 0, size, d.data ()) && VerQueryValueW (d.data (), L"\\VarFileInfo\\Translation", (void**)&lang, &k) && k >= sizeof (Lang))
	{
		wchar_t q[64]; swprintf (q, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", lang->l, lang->c); wchar_t* s = nullptr;
		if (VerQueryValueW (d.data (), q, (void**)&s, &k) && k > 1 && s && *s && wcslen (s) < 40) name = s;
	}
	return name;
}

static Box frameOf (HWND h)
{
	RECT r {}; if (FAILED (DwmGetWindowAttribute (h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r)) || r.right <= r.left) GetWindowRect (h, &r); // (without its shadow)
	return Box::of (r);
}
static std::vector<Window> windowsOn (int ox, int oy, Box all)
{
	struct Look { std::vector<Window> v; int ox, oy; Box all; } look {{}, ox, oy, all};
	EnumWindows ([] (HWND h, LPARAM p) -> BOOL {
		auto& k = *(Look*)p; DWORD cloaked = 0, pid = 0;
		if (!IsWindowVisible (h) || IsIconic (h)) return TRUE;
		if (SUCCEEDED (DwmGetWindowAttribute (h, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked) return TRUE;
		if (GetWindowLongPtrW (h, GWL_EXSTYLE) & WS_EX_TRANSPARENT) return TRUE;
		GetWindowThreadProcessId (h, &pid);
		wchar_t t[512] = L"", c[128] = L""; GetWindowTextW (h, t, 512); GetClassNameW (h, c, 128);
		const bool desktop = !wcscmp (c, L"Progman") || !wcscmp (c, L"WorkerW"), bar = !wcscmp (c, L"Shell_TrayWnd") || !wcscmp (c, L"Shell_SecondaryTrayWnd");
		Box b = frameOf (h); b.x -= k.ox; b.y -= k.oy; b = b.cut (k.all);
		if (desktop || b.w < 8 || b.h < 8) return TRUE;
		Window w; w.box = b; w.h = h; w.title = bar ? L"Taskbar" : t;
		if (!bar) w.app = programName (h);
		struct Kids { Window* w; Look* k; } kids {&w, &k};
		EnumChildWindows (h, [] (HWND c2, LPARAM q) -> BOOL {
			auto& s = *(Kids*)q; RECT r; if (!IsWindowVisible (c2) || !GetWindowRect (c2, &r) || s.w->parts.size () > 400) return TRUE;
			Box b2 = Box::of (r); b2.x -= s.k->ox; b2.y -= s.k->oy; b2 = b2.cut (s.w->box);
			if (b2.w >= 12 && b2.h >= 12 && !(b2 == s.w->box)) s.w->parts.push_back (b2);
			return TRUE;
		}, (LPARAM)&kids);
		k.v.push_back (std::move (w)); return TRUE;
	}, (LPARAM)&look);
	return std::move (look.v);
}

// How bright "white" is on an HDR screen, for ordinary windows (Windows' "SDR content brightness"), as linear light.
static float whiteOf (const wchar_t* device)
{
	UINT32 np = 0, nm = 0; if (GetDisplayConfigBufferSizes (QDC_ONLY_ACTIVE_PATHS, &np, &nm)) return 1;
	std::vector<DISPLAYCONFIG_PATH_INFO> p (np); std::vector<DISPLAYCONFIG_MODE_INFO> m (nm);
	if (QueryDisplayConfig (QDC_ONLY_ACTIVE_PATHS, &np, p.data (), &nm, m.data (), nullptr)) return 1;
	for (UINT32 i = 0; i < np; i++)
	{
		DISPLAYCONFIG_SOURCE_DEVICE_NAME n {}; n.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof n, p[i].sourceInfo.adapterId, p[i].sourceInfo.id};
		if (DisplayConfigGetDeviceInfo (&n.header) || wcscmp (n.viewGdiDeviceName, device)) continue;
		DISPLAYCONFIG_SDR_WHITE_LEVEL w {}; w.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL, sizeof w, p[i].targetInfo.adapterId, p[i].targetInfo.id};
		if (!DisplayConfigGetDeviceInfo (&w.header) && w.SDRWhiteLevel) return (float)w.SDRWhiteLevel / 1000;
	}
	return 1;
}

static bool isHdr (IDXGIOutput* o)
{
	Com<IDXGIOutput6> six; DXGI_OUTPUT_DESC1 d {};
	return SUCCEEDED (o->QueryInterface (__uuidof (IDXGIOutput6), six.out ())) && SUCCEEDED (six->GetDesc1 (&d)) && d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
}
// Straight from the graphics card: HDR screens in their real colours, and full-screen games that the ordinary way sees as black.
static std::optional<Image> fromCard (IDXGIAdapter1* a, IDXGIOutput* o, const DXGI_OUTPUT_DESC& d, bool hdr)
{
	Com<ID3D11Device> dev; Com<ID3D11DeviceContext> ctx; Com<IDXGIOutput5> five; Com<IDXGIOutputDuplication> dup;
	if (FAILED (D3D11CreateDevice (a, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, dev.put (), nullptr, ctx.put ())) || FAILED (o->QueryInterface (__uuidof (IDXGIOutput5), five.out ()))) return {};
	const DXGI_FORMAT f[] = {hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM};
	if (FAILED (five->DuplicateOutput1 (dev.p, 0, hdr ? 2 : 1, f, dup.put ()))) return {};
	Com<ID3D11Texture2D> t; bool held = false;
	for (int i = 0; i < 12; i++)
	{
		DXGI_OUTDUPL_FRAME_INFO info {}; Com<IDXGIResource> r; const HRESULT hr = dup->AcquireNextFrame (60, &info, r.put ());
		if (hr == DXGI_ERROR_WAIT_TIMEOUT) continue;
		if (FAILED (hr)) return {};
		held = true;
		if (info.LastPresentTime.QuadPart || i >= 6) { r.as (t); break; }
		dup->ReleaseFrame (); held = false; // (only the pointer moved)
	}
	if (!t) { if (held) dup->ReleaseFrame (); return {}; }
	D3D11_TEXTURE2D_DESC td; t->GetDesc (&td); td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.MiscFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MipLevels = 1; td.ArraySize = 1;
	Com<ID3D11Texture2D> read; D3D11_MAPPED_SUBRESOURCE m {};
	if (FAILED (dev->CreateTexture2D (&td, nullptr, read.put ()))) { dup->ReleaseFrame (); return {}; }
	ctx->CopyResource (read.p, t.p); dup->ReleaseFrame ();
	if (FAILED (ctx->Map (read.p, 0, D3D11_MAP_READ, 0, &m))) return {};
	const int w = (int)td.Width, h = (int)td.Height; Image i (w, h);
	if (td.Format == DXGI_FORMAT_R16G16B16A16_FLOAT)
	{
		static const Tone tone; static std::vector<float> half; if (half.empty ()) { half.resize (65536); for (int k = 0; k < 65536; k++) half[k] = Tone::half ((uint16_t)k); }
		const float white = 1 / whiteOf (d.DeviceName);
		// Only fold in the bright parts when there are some worth keeping (a game or film, not one glowing dot).
		std::vector<float> bright; float top = 1;
		for (int y = 0; y < h; y += 4) { const uint16_t* p = (const uint16_t*)((const char*)m.pData + (size_t)y * m.RowPitch); for (int x = 0; x < w; x += 4) bright.push_back (std::max ({half[p[x * 4]], half[p[x * 4 + 1]], half[p[x * 4 + 2]]}) * white); }
		const auto nth = bright.begin () + (ptrdiff_t)(bright.size () * 995 / 1000); std::nth_element (bright.begin (), nth, bright.end ());
		if (*nth > 1.05f) top = *std::max_element (nth, bright.end ());
		for (int y = 0; y < h; y++) { const uint16_t* p = (const uint16_t*)((const char*)m.pData + (size_t)y * m.RowPitch); for (int x = 0; x < w; x++, p += 4) i.at (x, y) = tone (half[p[0]] * white, half[p[1]] * white, half[p[2]] * white, top); }
	}
	else for (int y = 0; y < h; y++) { const uint32_t* p = (const uint32_t*)((const char*)m.pData + (size_t)y * m.RowPitch); for (int x = 0; x < w; x++) i.at (x, y) = p[x] | 0xFF000000u; }
	ctx->Unmap (read.p, 0);
	if (d.Rotation <= DXGI_MODE_ROTATION_IDENTITY) return i;
	const bool side = d.Rotation == DXGI_MODE_ROTATION_ROTATE90 || d.Rotation == DXGI_MODE_ROTATION_ROTATE270; Image r (side ? h : w, side ? w : h);
	for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
	{
		if (d.Rotation == DXGI_MODE_ROTATION_ROTATE90) r.at (h - 1 - y, x) = i.at (x, y);
		else if (d.Rotation == DXGI_MODE_ROTATION_ROTATE180) r.at (w - 1 - x, h - 1 - y) = i.at (x, y);
		else r.at (y, w - 1 - x) = i.at (x, y);
	}
	return r;
}

Desk grab (bool pointer, bool hdr)
{
	Desk d; d.x = GetSystemMetrics (SM_XVIRTUALSCREEN); d.y = GetSystemMetrics (SM_YVIRTUALSCREEN);
	const int w = std::max (1, GetSystemMetrics (SM_CXVIRTUALSCREEN)), h = std::max (1, GetSystemMetrics (SM_CYVIRTUALSCREEN));
	auto out = std::make_shared<Image> (w, h);
	BITMAPINFO b {}; b.bmiHeader = {sizeof (BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}; void* bits = nullptr;
	HDC screen = GetDC (nullptr), mem = CreateCompatibleDC (screen); HBITMAP dib = CreateDIBSection (mem, &b, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ was = SelectObject (mem, dib);
	BitBlt (mem, 0, 0, w, h, screen, d.x, d.y, SRCCOPY | CAPTUREBLT);
	const HWND front = GetForegroundWindow ();
	d.monitors = monitors (); for (auto& m : d.monitors) { m.box.x -= d.x; m.box.y -= d.y; }
	const Box all {0, 0, w, h}; d.windows = windowsOn (d.x, d.y, all);
	for (size_t i = 0; i < d.windows.size (); i++) if (d.windows[i].h == front) d.front = (int)i;
	GdiFlush ();

	Com<IDXGIFactory1> fac;
	if (SUCCEEDED (CreateDXGIFactory1 (__uuidof (IDXGIFactory1), fac.out ())))
	{
		Com<IDXGIAdapter1> a; Com<IDXGIOutput> o;
		for (UINT i = 0; SUCCEEDED (fac->EnumAdapters1 (i, a.put ())); i++) for (UINT j = 0; SUCCEEDED (a->EnumOutputs (j, o.put ())); j++)
		{
			DXGI_OUTPUT_DESC od {}; o->GetDesc (&od);
			for (auto& m : d.monitors) if (m.h == od.Monitor)
			{
				m.hdr = isHdr (o.p);
				const bool game = d.front >= 0 && d.windows[(size_t)d.front].box.cut (m.box) == m.box;
				if (!((m.hdr && hdr) || game)) continue;
				const auto got = fromCard (a.p, o.p, od, m.hdr && hdr); if (!got || got->w != m.box.w || got->h != m.box.h) continue;
				for (int y = 0; y < got->h; y++) memcpy ((uint32_t*)bits + (size_t)(m.box.y + y) * w + m.box.x, &got->px[(size_t)y * got->w], (size_t)got->w * 4);
			}
		}
	}
	if (pointer)
	{
		CURSORINFO c {}; c.cbSize = sizeof c; ICONINFO ic {};
		if (GetCursorInfo (&c) && (c.flags & CURSOR_SHOWING) && GetIconInfo (c.hCursor, &ic))
		{
			DrawIconEx (mem, c.ptScreenPos.x - d.x - (int)ic.xHotspot, c.ptScreenPos.y - d.y - (int)ic.yHotspot, c.hCursor, 0, 0, 0, nullptr, DI_NORMAL);
			if (ic.hbmColor) DeleteObject (ic.hbmColor);
			if (ic.hbmMask) DeleteObject (ic.hbmMask);
		}
		GdiFlush ();
	}
	for (size_t i = 0; i < out->px.size (); i++) out->px[i] = ((uint32_t*)bits)[i] | 0xFF000000u;
	SelectObject (mem, was); DeleteObject (dib); DeleteDC (mem); ReleaseDC (nullptr, screen);
	if (d.monitors.empty ()) d.monitors.push_back ({all, 1, true});
	d.image = out;
	return d;
}
} // namespace nabbshot
