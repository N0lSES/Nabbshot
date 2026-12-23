// Translating words, the only thing here that goes online. Off until it's turned on in Settings, and only the words are sent.
#pragma once
#include "base.h"

namespace nabbshot
{
inline constexpr std::pair<const char*, const wchar_t*> LANGUAGES[] = {{"en", L"English"}, {"es", L"Spanish"}, {"fr", L"French"}, {"de", L"German"}, {"it", L"Italian"}, {"pt", L"Portuguese"}, {"nl", L"Dutch"}, {"pl", L"Polish"}, {"sv", L"Swedish"}, {"tr", L"Turkish"}, {"ru", L"Russian"}, {"uk", L"Ukrainian"}, {"ja", L"Japanese"}, {"ko", L"Korean"}, {"zh-CN", L"Chinese"}, {"ar", L"Arabic"}, {"hi", L"Hindi"}};
std::string languageOf (const std::wstring&); // worked out on this computer. Empty: no idea
std::wstring answerIn (const std::string& body, std::wstring& problem); // the translation in what MyMemory sends back
std::string escaped (const std::string&); // for an address
void translate (std::vector<std::wstring>, std::string to, std::function<void (std::vector<std::wstring>, std::wstring problem)> done); // done: on a thread of its own
} // namespace nabbshot
