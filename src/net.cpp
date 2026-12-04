#include "net.h"

namespace {

struct WinHttpApi {
    using HINET = void*;
    using PFN_Open = HINET(WINAPI*)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD);
    using PFN_Connect = HINET(WINAPI*)(HINET, LPCWSTR, WORD, DWORD);
    using PFN_OpenReq = HINET(WINAPI*)(HINET, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR*, DWORD);
    using PFN_SendReq = BOOL(WINAPI*)(HINET, LPCWSTR, DWORD, LPVOID, DWORD, DWORD, DWORD_PTR);
    using PFN_RecvResp = BOOL(WINAPI*)(HINET, LPVOID);
    using PFN_QueryHdr = BOOL(WINAPI*)(HINET, DWORD, LPCWSTR, LPVOID, LPDWORD, LPDWORD);
    using PFN_QueryAvail = BOOL(WINAPI*)(HINET, LPDWORD);
    using PFN_ReadData = BOOL(WINAPI*)(HINET, LPVOID, DWORD, LPDWORD);
    using PFN_Close = BOOL(WINAPI*)(HINET);
    using PFN_SetTimeouts = BOOL(WINAPI*)(HINET, int, int, int, int);

    PFN_Open pOpen = nullptr;
    PFN_Connect pConnect = nullptr;
    PFN_OpenReq pOpenReq = nullptr;
    PFN_SendReq pSendReq = nullptr;
    PFN_RecvResp pRecvResp = nullptr;
    PFN_QueryHdr pQueryHdr = nullptr;
    PFN_QueryAvail pQueryAvail = nullptr;
    PFN_ReadData pReadData = nullptr;
    PFN_Close pClose = nullptr;
    PFN_SetTimeouts pSetTimeouts = nullptr;
    bool loaded = false;
};

const WinHttpApi& GetWinHttpApi() {
    static WinHttpApi api = []() {
        WinHttpApi a;
        HMODULE wh = LoadLibraryW(L"winhttp.dll");
        if (!wh) return a;
        a.pOpen = LoadProc<WinHttpApi::PFN_Open>(wh, "WinHttpOpen");
        a.pConnect = LoadProc<WinHttpApi::PFN_Connect>(wh, "WinHttpConnect");
        a.pOpenReq = LoadProc<WinHttpApi::PFN_OpenReq>(wh, "WinHttpOpenRequest");
        a.pSendReq = LoadProc<WinHttpApi::PFN_SendReq>(wh, "WinHttpSendRequest");
        a.pRecvResp = LoadProc<WinHttpApi::PFN_RecvResp>(wh, "WinHttpReceiveResponse");
        a.pQueryHdr = LoadProc<WinHttpApi::PFN_QueryHdr>(wh, "WinHttpQueryHeaders");
        a.pQueryAvail = LoadProc<WinHttpApi::PFN_QueryAvail>(wh, "WinHttpQueryDataAvailable");
        a.pReadData = LoadProc<WinHttpApi::PFN_ReadData>(wh, "WinHttpReadData");
        a.pClose = LoadProc<WinHttpApi::PFN_Close>(wh, "WinHttpCloseHandle");
        a.pSetTimeouts = LoadProc<WinHttpApi::PFN_SetTimeouts>(wh, "WinHttpSetTimeouts");
        a.loaded = (a.pOpen && a.pConnect && a.pOpenReq && a.pSendReq && a.pRecvResp &&
                    a.pQueryHdr && a.pQueryAvail && a.pReadData && a.pClose);
        return a;
    }();
    return api;
}

bool StartsWithCaseInsensitive(const std::wstring& str, const std::wstring& prefix) {
    if (prefix.size() > str.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        wchar_t a = str[i];
        wchar_t b = prefix[i];
        if (a >= L'A' && a <= L'Z') a += (L'a' - L'A');
        if (b >= L'A' && b <= L'Z') b += (L'a' - L'A');
        if (a != b) return false;
    }
    return true;
}

std::wstring UrlEncodeUtf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string utf8(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), utf8.data(), n, nullptr, nullptr);

    static constexpr wchar_t kHex[] = L"0123456789ABCDEF";
    std::wstring out;
    out.reserve(utf8.size() * 2);
    for (unsigned char c : utf8) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(wchar_t(c));
        } else if (c == ' ') {
            out.push_back(L'+');
        } else {
            out.push_back(L'%');
            out.push_back(kHex[(c >> 4) & 0xF]);
            out.push_back(kHex[c & 0xF]);
        }
    }
    return out;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

void AppendUtf8Codepoint(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(char(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(char(0xC0 | (cp >> 6)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(char(0xE0 | (cp >> 12)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(char(0xF0 | (cp >> 18)));
        out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    }
}

std::vector<SuggestionItem> ParseGoogleSuggestJson(const std::string& json) {
    std::vector<SuggestionItem> items;
    auto skipWs = [&](size_t& i) {
        while (i < json.size() && (json[i] == ' ' || json[i] == '\t' || json[i] == '\r' || json[i] == '\n')) ++i;
    };
    auto readJsonStr = [&](size_t& i, std::string& out) -> bool {
        if (i >= json.size() || json[i] != '"') return false;
        ++i;
        out.clear();
        while (i < json.size()) {
            char c = json[i++];
            if (c == '"') return true;
            if (c == '\\' && i < json.size()) {
                char esc = json[i++];
                if (esc == '"' || esc == '\\' || esc == '/') out.push_back(esc);
                else if (esc == 'n' || esc == 'r' || esc == 't') out.push_back(' ');
                else if (esc == 'u' && i + 4 <= json.size()) {
                    uint32_t cp = 0;
                    bool valid = true;
                    for (int k = 0; k < 4; ++k) {
                        char h = json[i + k];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= uint32_t(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= uint32_t(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= uint32_t(h - 'A' + 10);
                        else { valid = false; break; }
                    }
                    if (valid) {
                        i += 4;
                        if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= json.size() && json[i] == '\\' && json[i + 1] == 'u') {
                            uint32_t lo = 0;
                            bool okLo = true;
                            for (int k = 0; k < 4; ++k) {
                                char h = json[i + 2 + k];
                                lo <<= 4;
                                if (h >= '0' && h <= '9') lo |= uint32_t(h - '0');
                                else if (h >= 'a' && h <= 'f') lo |= uint32_t(h - 'a' + 10);
                                else if (h >= 'A' && h <= 'F') lo |= uint32_t(h - 'A' + 10);
                                else { okLo = false; break; }
                            }
                            if (okLo && lo >= 0xDC00 && lo <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                                i += 6;
                            }
                        }
                        AppendUtf8Codepoint(out, cp);
                    }
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    };

    size_t i = json.find('[');
    if (i == std::string::npos) return items;
    ++i;
    skipWs(i);
    std::string dummy;
    if (!readJsonStr(i, dummy)) return items;
    skipWs(i);
    if (i >= json.size() || json[i] != ',') return items;
    ++i;
    skipWs(i);
    if (i >= json.size() || json[i] != '[') return items;
    ++i;

    while (i < json.size() && items.size() < 6) {
        skipWs(i);
        if (i >= json.size() || json[i] == ']') break;
        if (json[i] == ',') { ++i; continue; }
        std::string utf8;
        if (!readJsonStr(i, utf8)) break;
        std::wstring w = SanitizeSingleLine(TrimWhitespace(Utf8ToWide(utf8)));
        if (!w.empty()) {
            items.push_back({w, IsLikelyUrl(w)});
        }
    }
    return items;
}

struct ParsedOrigin {
    std::wstring scheme;
    std::wstring host;
    uint16_t port = 0;
    std::wstring hostPort;
    std::wstring cacheKey;
    bool valid = false;
};

ParsedOrigin ParseUrlOrigin(const std::wstring& url) {
    ParsedOrigin out;
    size_t sep = url.find(L"://");
    if (sep == std::wstring::npos) return out;
    out.scheme = url.substr(0, sep);
    for (auto& c : out.scheme) {
        if (c >= L'A' && c <= L'Z') c += (L'a' - L'A');
    }
    if (out.scheme != L"http" && out.scheme != L"https") return out;

    size_t hostStart = sep + 3;
    size_t pathStart = url.find_first_of(L"/?#", hostStart);
    std::wstring authority = (pathStart == std::wstring::npos)
        ? url.substr(hostStart)
        : url.substr(hostStart, pathStart - hostStart);
    size_t atPos = authority.rfind(L'@');
    if (atPos != std::wstring::npos) authority = authority.substr(atPos + 1);
    if (authority.empty()) return out;

    out.hostPort = authority;
    out.port = (out.scheme == L"https") ? 443 : 80;
    size_t colon = authority.rfind(L':');
    if (colon != std::wstring::npos && authority.find(L']') == std::wstring::npos) {
        out.host = authority.substr(0, colon);
        unsigned long p = std::wcstoul(authority.substr(colon + 1).c_str(), nullptr, 10);
        if (p > 0 && p <= 65535) out.port = uint16_t(p);
    } else {
        out.host = authority;
    }
    for (auto& c : out.host) {
        if (c >= L'A' && c <= L'Z') c += (L'a' - L'A');
    }
    if (out.host.empty()) return out;

    out.cacheKey = out.host + L":" + std::to_wstring(out.port);
    out.valid = true;
    return out;
}

bool DownloadUrlBytes(const std::wstring& host, uint16_t port, const std::wstring& path,
                      bool isHttps, std::vector<uint8_t>& outBytes) {
    const auto& api = GetWinHttpApi();
    if (!api.loaded) return false;

    WinHttpApi::HINET hSess = api.pOpen(L"Mozilla/5.0", 4, nullptr, nullptr, 0);
    if (!hSess) hSess = api.pOpen(L"Mozilla/5.0", 0, nullptr, nullptr, 0);
    if (!hSess) return false;

    bool ok = false;
    WinHttpApi::HINET hConn = api.pConnect(hSess, host.c_str(), port, 0);
    if (hConn) {
        DWORD flags = isHttps ? 0x00800000u : 0u;
        WinHttpApi::HINET hReq = api.pOpenReq(hConn, L"GET", path.c_str(), nullptr, nullptr, nullptr, flags);
        if (hReq) {
            if (api.pSendReq(hReq, nullptr, 0, nullptr, 0, 0, 0) && api.pRecvResp(hReq, nullptr)) {
                DWORD status = 0;
                DWORD statusSize = sizeof(status);
                if (api.pQueryHdr(hReq, 19 | 0x20000000, nullptr, &status, &statusSize, nullptr) && status == 200) {
                    outBytes.clear();
                    DWORD avail = 0;
                    while (api.pQueryAvail(hReq, &avail) && avail > 0) {
                        if (outBytes.size() + avail > 512 * 1024) break;
                        size_t cur = outBytes.size();
                        outBytes.resize(cur + avail);
                        DWORD read = 0;
                        if (!api.pReadData(hReq, outBytes.data() + cur, avail, &read)) {
                            outBytes.clear();
                            break;
                        }
                        outBytes.resize(cur + read);
                    }
                    ok = !outBytes.empty();
                }
            }
            api.pClose(hReq);
        }
        api.pClose(hConn);
    }
    api.pClose(hSess);
    return ok;
}

bool DecodeImageRgba(const std::vector<uint8_t>& bytes, int& outW, int& outH, std::vector<uint8_t>& outRgba) {
    if (bytes.empty()) return false;
    static const GUID kClsidWicFactory = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
    static const GUID kIidWicFactory = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
    static const GUID kPixFmtRgba32 = {0xf5c7ad2d, 0x6a8d, 0x43dd, {0xa7, 0xa8, 0xa2, 0x99, 0x35, 0x26, 0x1a, 0xe9}};

    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(kClsidWicFactory, nullptr, CLSCTX_INPROC_SERVER,
                                kIidWicFactory, reinterpret_cast<void**>(factory.GetAddressOf())))) {
        return false;
    }

    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(stream.GetAddressOf()))) return false;
    if (FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()), DWORD(bytes.size())))) return false;

    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf()))) {
        return false;
    }

    UINT frameCount = 0;
    decoder->GetFrameCount(&frameCount);
    if (frameCount == 0) return false;

    UINT bestArea = 0;
    ComPtr<IWICBitmapFrameDecode> bestFrame;
    for (UINT i = 0; i < frameCount; ++i) {
        ComPtr<IWICBitmapFrameDecode> fr;
        if (SUCCEEDED(decoder->GetFrame(i, fr.GetAddressOf()))) {
            UINT fw = 0, fh = 0;
            fr->GetSize(&fw, &fh);
            UINT area = fw * fh;
            if (!bestFrame || (area >= bestArea && fw <= 128) || (bestArea > 128 * 128 && area < bestArea)) {
                bestFrame = fr;
                bestArea = area;
            }
        }
    }
    if (!bestFrame) return false;

    UINT srcW = 0, srcH = 0;
    bestFrame->GetSize(&srcW, &srcH);
    if (srcW == 0 || srcH == 0) return false;

    IWICBitmapSource* src = bestFrame.Get();
    ComPtr<IWICBitmapScaler> scaler;
    UINT dstW = srcW, dstH = srcH;
    if (srcW > 64 || srcH > 64) {
        dstW = 32;
        dstH = 32;
        if (SUCCEEDED(factory->CreateBitmapScaler(scaler.GetAddressOf())) &&
            SUCCEEDED(scaler->Initialize(src, dstW, dstH, WICBitmapInterpolationModeFant))) {
            src = scaler.Get();
        } else {
            dstW = srcW;
            dstH = srcH;
        }
    }

    ComPtr<IWICFormatConverter> conv;
    if (FAILED(factory->CreateFormatConverter(conv.GetAddressOf()))) return false;
    if (FAILED(conv->Initialize(src, kPixFmtRgba32, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        return false;
    }

    outRgba.resize(size_t(dstW) * dstH * 4);
    if (FAILED(conv->CopyPixels(nullptr, dstW * 4, UINT(outRgba.size()), outRgba.data()))) {
        outRgba.clear();
        return false;
    }
    outW = int(dstW);
    outH = int(dstH);
    return true;
}

}

void StartSuggestionEngine(AppState& s) {
    auto& eng = s.suggestEngine;
    eng.targetHwnd = s.hwnd;
    eng.stop = false;
    eng.worker = std::thread([&eng]() {
        const auto& api = GetWinHttpApi();
        if (!api.loaded) return;

        WinHttpApi::HINET hSess = api.pOpen(L"Mozilla/5.0", 4, nullptr, nullptr, 0);
        if (!hSess) hSess = api.pOpen(L"Mozilla/5.0", 0, nullptr, nullptr, 0);
        if (!hSess) return;
        if (api.pSetTimeouts) api.pSetTimeouts(hSess, 1500, 1500, 1500, 1500);

        WinHttpApi::HINET hConn = api.pConnect(hSess, L"suggestqueries.google.com", 443, 0);

        auto fetchSuggest = [&](const std::wstring& path, std::string& body) -> bool {
            if (!hConn) hConn = api.pConnect(hSess, L"suggestqueries.google.com", 443, 0);
            if (!hConn) return false;
            WinHttpApi::HINET hReq = api.pOpenReq(
                hConn, L"GET", path.c_str(), nullptr, nullptr, nullptr, 0x00800000u);
            if (!hReq) return false;
            bool ok = false;
            if (api.pSendReq(hReq, L"Connection: keep-alive\r\n", DWORD(-1), nullptr, 0, 0, 0) &&
                api.pRecvResp(hReq, nullptr)) {
                DWORD status = 0;
                DWORD statusSz = sizeof(status);
                if (api.pQueryHdr(hReq, 19 | 0x20000000, nullptr, &status, &statusSz, nullptr) && status == 200) {
                    body.clear();
                    DWORD avail = 0;
                    while (api.pQueryAvail(hReq, &avail) && avail > 0) {
                        if (body.size() + avail > 64 * 1024) break;
                        size_t cur = body.size();
                        body.resize(cur + avail);
                        DWORD rd = 0;
                        if (!api.pReadData(hReq, body.data() + cur, avail, &rd)) {
                            body.clear();
                            break;
                        }
                        body.resize(cur + rd);
                    }
                    ok = !body.empty();
                }
            }
            api.pClose(hReq);
            if (!ok && hConn) {
                api.pClose(hConn);
                hConn = nullptr;
            }
            return ok;
        };

        {
            std::string warmup;
            fetchSuggest(L"/complete/search?client=firefox&q=a", warmup);
        }

        for (;;) {
            std::wstring query;
            uint64_t gen = 0;
            {
                std::unique_lock<std::mutex> lk(eng.mtx);
                eng.cv.wait(lk, [&]() { return eng.stop || eng.hasWork; });
                if (eng.stop) break;
                query = eng.pendingQuery;
                gen = eng.pendingGen;
                eng.hasWork = false;
            }

            if (query.empty()) continue;
            std::wstring path = L"/complete/search?client=firefox&q=" + UrlEncodeUtf8(query);
            std::string body;
            if (fetchSuggest(path, body)) {
                auto items = ParseGoogleSuggestJson(body);
                auto* res = new SuggestionResult{query, gen, std::move(items)};
                if (!PostMessageW(eng.targetHwnd, WM_APP_SUGGESTIONS, 0, reinterpret_cast<LPARAM>(res))) {
                    delete res;
                }
            }
        }

        if (hConn) api.pClose(hConn);
        api.pClose(hSess);
    });
}

void StopSuggestionEngine(AppState& s) {
    auto& eng = s.suggestEngine;
    {
        std::lock_guard<std::mutex> lk(eng.mtx);
        eng.stop = true;
    }
    eng.cv.notify_all();
    if (eng.worker.joinable()) eng.worker.join();
}

void UpdateSearchSuggestions(AppState& s) {
    std::wstring q = TrimWhitespace(s.addressInput);
    s.typedQuery = s.addressInput;
    s.selectedSuggestion = -1;
    s.hoverSuggestion = -1;
    uint64_t gen = ++s.suggestGen;

    if (q.empty()) {
        s.suggestions.clear();
        s.suggestionRects.clear();
        return;
    }

    auto exact = s.suggestCache.find(q);
    if (exact != s.suggestCache.end()) {
        s.suggestions = exact->second;
        return;
    }

    std::vector<SuggestionItem> instant;
    for (const auto& item : s.suggestions) {
        if (StartsWithCaseInsensitive(item.text, q)) {
            instant.push_back(item);
            if (instant.size() >= 6) break;
        }
    }
    if (instant.empty() && q.size() > 1) {
        for (size_t len = q.size() - 1; len >= 1; --len) {
            auto prev = s.suggestCache.find(q.substr(0, len));
            if (prev != s.suggestCache.end()) {
                for (const auto& item : prev->second) {
                    if (StartsWithCaseInsensitive(item.text, q)) {
                        instant.push_back(item);
                        if (instant.size() >= 6) break;
                    }
                }
                break;
            }
        }
    }
    s.suggestions = std::move(instant);

    {
        std::lock_guard<std::mutex> lk(s.suggestEngine.mtx);
        s.suggestEngine.pendingQuery = q;
        s.suggestEngine.pendingGen = gen;
        s.suggestEngine.hasWork = true;
    }
    s.suggestEngine.cv.notify_one();
}

void RequestTabFavicon(AppState& s, BrowserTab& tab, const std::wstring& url) {
    ParsedOrigin org = ParseUrlOrigin(url);
    if (!org.valid) return;
    if (tab.faviconKey == org.cacheKey) return;
    tab.faviconKey = org.cacheKey;

    auto it = s.faviconCache.find(org.cacheKey);
    if (it != s.faviconCache.end() && it->second.id != 0 && !it->second.rgba.empty()) {
        tab.faviconId = it->second.id;
        tab.faviconW = it->second.w;
        tab.faviconH = it->second.h;
        tab.faviconRgba = it->second.rgba;
        s.needsRedraw = true;
        return;
    }

    tab.faviconId = 0;
    tab.faviconW = 0;
    tab.faviconH = 0;
    tab.faviconRgba.clear();

    HWND hwnd = s.hwnd;
    std::thread([hwnd, org]() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::vector<uint8_t> raw;
        int w = 0, h = 0;
        std::vector<uint8_t> rgba;

        bool isLocal = (org.host == L"localhost" || org.host == L"127.0.0.1" || org.host == L"::1");
        bool decoded = false;
        if (!isLocal) {
            std::wstring path = L"/s2/favicons?domain=" + org.host + L"&sz=64";
            if (DownloadUrlBytes(L"www.google.com", 443, path, true, raw)) {
                decoded = DecodeImageRgba(raw, w, h, rgba);
            }
        }
        if (!decoded) {
            raw.clear();
            if (DownloadUrlBytes(org.host, org.port, L"/favicon.ico", org.scheme == L"https", raw)) {
                decoded = DecodeImageRgba(raw, w, h, rgba);
            }
        }

        if (decoded && !rgba.empty()) {
            auto* res = new FaviconResult{org.cacheKey, w, h, std::move(rgba)};
            if (!PostMessageW(hwnd, WM_APP_FAVICON, 0, reinterpret_cast<LPARAM>(res))) {
                delete res;
            }
        }
        CoUninitialize();
    }).detach();
}