#include "net.h"
#include <winhttp.h>
#include <elscore.h>
#include <elssrvc.h>
#include <nlohmann/json.hpp>
#include <map>
#include <thread>

namespace nabbshot
{
static std::string byLetters (const std::wstring& t) // some alphabets give it away
{
	int kana = 0, han = 0, hangul = 0, cyrillic = 0, ukrainian = 0, arabic = 0, hindi = 0, greek = 0, hebrew = 0, thai = 0, latin = 0;
	for (const wchar_t c : t) { if (c >= 0x3040 && c < 0x3100) kana++; else if (c >= 0x4E00 && c < 0xA000) han++; else if (c >= 0xAC00 && c < 0xD7B0) hangul++; else if (c >= 0x400 && c < 0x530) { cyrillic++; if (wcschr (L"\u0456\u0457\u0454\u0491\u0406\u0407\u0404", c)) ukrainian++; } else if (c >= 0x600 && c < 0x700) arabic++; else if (c >= 0x900 && c < 0x980) hindi++; else if (c >= 0x370 && c < 0x400) greek++; else if (c >= 0x590 && c < 0x600) hebrew++; else if (c >= 0xE00 && c < 0xE80) thai++; else if (iswalpha (c)) latin++; }
	if (kana) return "ja"; if (hangul) return "ko"; if (han * 2 > latin) return han ? "zh-CN" : ""; const std::pair<int, const char*> v[] = {{cyrillic, ukrainian ? "uk" : "ru"}, {arabic, "ar"}, {hindi, "hi"}, {greek, "el"}, {hebrew, "he"}, {thai, "th"}};
	for (const auto& [n, l] : v) if (n > latin) return l;
	return "";
}
static std::string byWords (const std::wstring& t) // and otherwise the little words do
{
	static const std::pair<const char*, const wchar_t*> L[] = {{"en", L" the and of to is you for this with your are not on it that have from "}, {"es", L" el la los las de que y en un una por con para no es tu se del est\u00E1 "}, {"fr", L" le la les des et un une vous pour dans est pas sur votre avec du ce au "}, {"de", L" der die das und ist nicht ein eine zu mit den von f\u00FCr auf sie im dem ich "}, {"it", L" il lo la gli che di un una per con non sono del della \u00E8 e si tuo "}, {"pt", L" o os as que de um uma para com n\u00E3o em do da voc\u00EA seu \u00E9 e se "}, {"nl", L" de het een en van is niet je op te dat voor met zijn aan u "}, {"pl", L" i w na nie z do si\u0119 to jest \u017Ce o jak za po "}, {"sv", L" och att det som en \u00E4r p\u00E5 av f\u00F6r med den inte du ett "}, {"tr", L" ve bir bu i\u00E7in ile de da ne \u00E7ok ama daha var "}};
	std::map<std::string, int> n; std::wstring w; for (const wchar_t q : t + L" ") { if (iswalpha (q)) { w += (wchar_t)towlower (q); continue; } if (!w.empty ()) for (const auto& [l, words] : L) if (wcsstr (words, (L" " + w + L" ").c_str ())) n[l]++; w.clear (); }
	std::string best; int most = 1; for (const auto& [l, c] : n) if (c > most) { most = c; best = l; }
	return best;
}
static std::string byWindows (const std::wstring& t) // Windows can tell languages apart by itself
{
	const HMODULE m = LoadLibraryExW (L"elscore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!m) return "";
	const auto get = (decltype (&MappingGetServices))(void*)GetProcAddress (m, "MappingGetServices"); const auto free_ = (decltype (&MappingFreeServices))(void*)GetProcAddress (m, "MappingFreeServices"); const auto see = (decltype (&MappingRecognizeText))(void*)GetProcAddress (m, "MappingRecognizeText"); const auto drop = (decltype (&MappingFreePropertyBag))(void*)GetProcAddress (m, "MappingFreePropertyBag"); if (!get || !free_ || !see || !drop) return "";
	static const GUID detection {0xCF7E00B1, 0x909B, 0x4D95, {0xA8, 0xF4, 0x61, 0x1F, 0x7C, 0x37, 0x77, 0x02}}; MAPPING_ENUM_OPTIONS o {}; o.Size = sizeof o; o.pGuid = (GUID*)&detection; PMAPPING_SERVICE_INFO s = nullptr; DWORD n = 0; std::string r;
	if (FAILED (get (&o, &s, &n)) || !n) return "";
	MAPPING_PROPERTY_BAG b {}; b.Size = sizeof b; if (SUCCEEDED (see (s, t.c_str (), (DWORD)t.size (), 0, nullptr, &b))) { if (b.dwRangesCount && b.prgResultRanges[0].pData) r = utf8 (std::wstring ((const wchar_t*)b.prgResultRanges[0].pData)); drop (&b); }
	free_ (s); return r;
}
std::string languageOf (const std::wstring& t)
{
	std::string l = byLetters (t); if (!l.empty ()) return l;
	if (const auto w = byWords (t); !w.empty ()) return w;
	l = byWindows (t); if (l.rfind ("zh-Hant", 0) == 0 || l == "zh-TW") return "zh-TW"; if (l.rfind ("zh", 0) == 0) return "zh-CN"; return l.substr (0, l.find ('-'));
}
std::string escaped (const std::string& s) { std::string r; for (const unsigned char c : s) if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == '.') r += (char)c; else { char t[4]; snprintf (t, 4, "%%%02X", c); r += t; } return r; }
std::wstring answerIn (const std::string& body, std::wstring& problem)
{
	const auto j = nlohmann::json::parse (body, nullptr, false); std::string t, details; int status = 0;
	if (j.is_object ()) { if (const auto d = j.find ("responseData"); d != j.end () && d->is_object ()) if (const auto x = d->find ("translatedText"); x != d->end () && x->is_string ()) t = x->get<std::string> (); if (const auto d = j.find ("responseDetails"); d != j.end () && d->is_string ()) details = d->get<std::string> (); if (const auto d = j.find ("responseStatus"); d != j.end ()) status = d->is_number_integer () ? d->get<int> () : d->is_string () ? atoi (d->get<std::string> ().c_str ()) : 0; }
	if (status == 429 || (t + details).find ("MYMEMORY WARNING") != std::string::npos) { problem = L"That's all the free translating for today"; return {}; }
	if (status != 200 || t.empty ()) { problem = L"MyMemory couldn't translate that"; return {}; }
	std::wstring w = wide (t); for (const auto& [a, b] : {std::pair {L"&#39;", L"'"}, {L"&quot;", L"\""}, {L"&lt;", L"<"}, {L"&gt;", L">"}, {L"&#10;", L" "}, {L"&amp;", L"&"}}) for (size_t i = 0; (i = w.find (a, i)) != std::wstring::npos; i++) w.replace (i, wcslen (a), b);
	for (auto& c : w) if (c < 32) c = L' ';
	return w;
}
static bool fetch (HINTERNET to, const std::wstring& path, std::string& body, bool& slow)
{
	const HINTERNET r = WinHttpOpenRequest (to, L"GET", path.c_str (), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE); if (!r) return false;
	bool ok = WinHttpSendRequest (r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse (r, nullptr); slow = !ok; DWORD n = 0, code = 0, size = sizeof code; if (ok) WinHttpQueryHeaders (r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &size, nullptr);
	char part[4096]; while (ok && body.size () < 1 << 20 && WinHttpReadData (r, part, sizeof part, &n) && n) body.append (part, n);
	WinHttpCloseHandle (r); if (code == 429) body = R"({"responseStatus":429})"; return ok;
}
static std::vector<std::wstring> pieces (const std::wstring& t) // it takes 500 bytes at a time
{
	std::vector<std::wstring> v; std::wstring now; for (size_t i = 0; i < t.size ();) { size_t e = t.find (L' ', i); e = e == std::wstring::npos ? t.size () : e + 1; if (t[i] >= 0x2E80 || e - i > 100) e = std::min (i + 40, e); const std::wstring w = t.substr (i, e - i); if (!now.empty () && utf8 (now + w).size () > 480) { v.push_back (now); now.clear (); } now += w; i = e; }
	if (!now.empty ()) v.push_back (now); return v;
}
void translate (std::vector<std::wstring> t, std::string to, std::function<void (std::vector<std::wstring>, std::wstring)> done)
{
	std::thread ([t = std::move (t), to = std::move (to), done = std::move (done)]
	{
		std::vector<std::wstring> r (t.size ()); std::wstring problem, all; for (const auto& x : t) all += x + L" "; const std::string from = languageOf (all);
		if (from.empty ()) { done (r, L"It can't tell what language that is. Try more of it"); return; } if (from == to) { done (r, L"That's in your language already"); return; }
		const HINTERNET s = WinHttpOpen (L"Nabbshot/" TEXT (NABBSHOT_VERSION), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0); if (s) WinHttpSetTimeouts (s, 6000, 6000, 6000, 12000); const HINTERNET c = s ? WinHttpConnect (s, L"api.mymemory.translated.net", INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr; if (!c) problem = L"No answer. Are you online?";
		std::map<std::wstring, std::wstring> had;
		for (size_t i = 0; i < t.size () && problem.empty (); i++)
		{
			if (std::none_of (t[i].begin (), t[i].end (), [] (wchar_t q) { return iswalpha (q) != 0 || q >= 0x2E80; })) continue; // (only numbers)
			if (const auto h = had.find (t[i]); h != had.end ()) { r[i] = h->second; continue; }
			std::wstring whole; for (const auto& p : pieces (t[i])) { std::string body; bool slow = false; if (!fetch (c, wide ("/get?q=" + escaped (utf8 (p)) + "&langpair=" + from + "%7C" + to), body, slow)) { problem = L"No answer. Are you online?"; break; } const auto a = answerIn (body, problem); if (!problem.empty ()) break; whole += (whole.empty () ? L"" : L" ") + a; }
			if (problem.empty ()) had[t[i]] = r[i] = whole;
		}
		if (c) WinHttpCloseHandle (c); if (s) WinHttpCloseHandle (s); done (std::move (r), problem);
	}).detach ();
}
} // namespace nabbshot
