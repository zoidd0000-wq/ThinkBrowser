#include "gfx.h"
#include <d3dcompiler.h>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <algorithm>

namespace {

const char* kShaderSrc = R"(
struct Instance {
    float4 rect;
    float4 clip;
    float4 uv;
    uint col0;
    uint col1;
    uint borderCol;
    float radius;
    float borderWidth;
    float softness;
    float power;
    uint type;
};

cbuffer ScreenCB : register(b0) {
    float2 uScreenSize;
    float2 uPad;
};

StructuredBuffer<Instance> gInstances : register(t0);
Texture2D<float4> gAtlas : register(t1);
SamplerState gSampler : register(s0);

struct PSIn {
    float4 svPos : SV_Position;
    float4 rect : TEXCOORD0;
    float4 clip : TEXCOORD1;
    float4 uv : TEXCOORD2;
    float4 col0 : COLOR0;
    float4 col1 : COLOR1;
    float4 borderCol : COLOR2;
    float4 params : TEXCOORD3;
    nointerpolation uint type : TEXCOORD4;
};

struct PSOut {
    float4 color : SV_Target0;
    float4 blend : SV_Target1;
};

float3 srgbToLinear(float3 c) {
    return (c <= 0.04045) ? (c / 12.92) : pow(max((c + 0.055) / 1.055, 0.0), 2.4);
}

float4 unpackColor(uint c) {
    float4 v = float4(
        (c & 0xff) / 255.0,
        ((c >> 8) & 0xff) / 255.0,
        ((c >> 16) & 0xff) / 255.0,
        ((c >> 24) & 0xff) / 255.0
    );
    return float4(srgbToLinear(v.rgb), v.a);
}

float gaussianCdf(float dist, float sigma) {
    float z = clamp(dist / max(sigma, 1e-4), -6.5, 6.5);
    return 1.0 / (1.0 + exp(z * (1.5976 + 0.07056 * z * z)));
}

PSIn VSMain(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    Instance inst = gInstances[iid];
    float2 corner = float2(vid & 1, vid >> 1);
    float2 minP, maxP;

    if (inst.type == 1 || inst.type == 3 || inst.type == 4) {
        minP = inst.rect.xy;
        maxP = inst.rect.xy + inst.rect.zw;
    } else if (inst.type == 2) {
        float pad = inst.radius + ceil(inst.softness) + 1.0;
        minP = min(inst.rect.xy, inst.rect.zw) - pad;
        maxP = max(inst.rect.xy, inst.rect.zw) + pad;
    } else {
        float pad = (inst.softness > 1.01) ? (ceil(inst.softness * 1.45) + 2.0) : 2.0;
        minP = inst.rect.xy - pad;
        maxP = inst.rect.xy + inst.rect.zw + pad;
    }

    minP = max(minP, inst.clip.xy - 1.0);
    maxP = min(maxP, inst.clip.zw + 1.0);

    float2 pos = lerp(minP, maxP, corner);
    if (maxP.x <= minP.x || maxP.y <= minP.y) {
        pos = float2(-10.0, -10.0);
    }

    PSIn o;
    o.svPos = float4(
        (pos.x / uScreenSize.x) * 2.0 - 1.0,
        1.0 - (pos.y / uScreenSize.y) * 2.0,
        0.0, 1.0
    );
    o.rect = inst.rect;
    o.clip = inst.clip;
    o.uv = inst.uv;
    o.col0 = unpackColor(inst.col0);
    o.col1 = unpackColor(inst.col1);
    o.borderCol = unpackColor(inst.borderCol);
    o.params = float4(inst.radius, inst.borderWidth, inst.softness, inst.power);
    o.type = inst.type;
    return o;
}

PSOut PSMain(PSIn input) {
    float2 p = input.svPos.xy;
    if (p.x < input.clip.x || p.y < input.clip.y || p.x >= input.clip.z || p.y >= input.clip.w) {
        discard;
    }

    PSOut o;
    if (input.type == 1) {
        int2 tc = int2(input.uv.xy + (p - input.rect.xy));
        float3 cov = gAtlas.Load(int3(tc, 0)).rgb;
        float lum = dot(input.col0.rgb, float3(0.2126, 0.7152, 0.0722));
        float g = lerp(0.72, 1.12, sqrt(lum));
        cov = pow(max(cov, 0.0), g) * input.col0.a;
        float covA = dot(cov, float3(1.0 / 3.0, 1.0 / 3.0, 1.0 / 3.0));
        o.color = float4(input.col0.rgb * cov, covA);
        o.blend = float4(cov, covA);
        return o;
    }
    if (input.type == 3) {
        int2 tc = int2(input.uv.xy + (p - input.rect.xy));
        float cov = gAtlas.Load(int3(tc, 0)).a * input.col0.a;
        o.color = float4(input.col0.rgb * cov, cov);
        o.blend = float4(cov, cov, cov, cov);
        return o;
    }
    if (input.type == 4) {
        float2 t = saturate((p - input.rect.xy) / max(input.rect.zw, 1e-5));
        float2 texCoord = input.uv.xy + 0.5 + t * max(input.uv.zw - 1.0, 0.0);
        float4 tex = gAtlas.SampleLevel(gSampler, texCoord / 2048.0, 0);
        float3 rgb = srgbToLinear(tex.rgb) * input.col0.rgb;
        float a = tex.a * input.col0.a;
        if (input.params.x > 0.5) {
            float2 hs = input.rect.zw * 0.5;
            float r = min(input.params.x, min(hs.x, hs.y));
            float2 d = abs(p - (input.rect.xy + hs)) - (hs - r);
            float dist = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - r;
            a *= saturate(0.5 - dist);
        }
        o.color = float4(rgb * a, a);
        o.blend = float4(a, a, a, a);
        return o;
    }

    float radius = input.params.x;
    float borderW = input.params.y;
    float softness = max(input.params.z, 1.0);
    float power = input.params.w;

    float2 halfSize = input.rect.zw * 0.5;
    float2 center = input.rect.xy + halfSize;
    float r = min(radius, min(halfSize.x, halfSize.y));

    float dist;
    if (input.type == 2) {
        float2 pa = p - input.rect.xy;
        float2 ba = input.rect.zw - input.rect.xy;
        float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
        dist = length(pa - ba * h) - radius;
    } else {
        float2 dAbs = abs(p - center);
        if (r <= 0.001) {
            float2 d = dAbs - halfSize;
            dist = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0);
        } else {
            float2 q = dAbs - (halfSize - r);
            if (q.x > 0.0 && q.y > 0.0) {
                float m = max(q.x, q.y);
                float2 u = max(q / m, 0.0);
                float dp = m * pow(pow(u.x, power) + pow(u.y, power), 1.0 / power);
                float2 ratio = max(q / max(dp, 1e-6), 0.0);
                float2 grad = pow(ratio, power - 1.0);
                dist = (dp - r) / max(length(grad), 1e-5);
            } else {
                dist = max(q.x, q.y) - r;
            }
        }
    }

    float outerMask = (softness > 1.01) ? gaussianCdf(dist, softness * 0.42) : saturate(0.5 - dist);

    float2 localUV = (input.type == 0) ? saturate((p - input.rect.xy) / max(input.rect.zw, 1e-5)) : float2(0.0, 0.0);
    float4 fillCol = lerp(input.col0, input.col1, localUV.y);
    float4 outCol = float4(fillCol.rgb * fillCol.a, fillCol.a);

    if (borderW > 0.001 && input.borderCol.a > 0.001) {
        float borderMask = saturate(dist + borderW + 0.5);
        float dashPeriod = input.uv.x;
        if (dashPeriod > 0.5 && input.type == 0) {
            float2 ps = p - center;
            float2 b = max(halfSize - r, 0.0);
            float arc = 1.5707963 * r;
            float totalP = 4.0 * b.x + 4.0 * b.y + 4.0 * arc;
            float count = max(4.0, round(totalP / dashPeriod));
            float period = totalP / count;
            float s = 0.0;
            if (ps.y < -b.y && ps.x < -b.x) {
                s = 4.0 * b.x + 4.0 * b.y + 3.0 * arc + r * atan2(-(ps.y + b.y), -(ps.x + b.x));
            } else if (ps.y < 0.0 && abs(ps.x) <= b.x) {
                s = ps.x + b.x;
            } else if (ps.y < -b.y && ps.x > b.x) {
                s = 2.0 * b.x + r * atan2(ps.x - b.x, -(ps.y + b.y));
            } else if (ps.x > 0.0 && abs(ps.y) <= b.y) {
                s = 2.0 * b.x + arc + (ps.y + b.y);
            } else if (ps.y > b.y && ps.x > b.x) {
                s = 2.0 * b.x + 2.0 * b.y + arc + r * atan2(ps.y - b.y, ps.x - b.x);
            } else if (ps.y > 0.0 && abs(ps.x) <= b.x) {
                s = 2.0 * b.x + 2.0 * b.y + 2.0 * arc + (b.x - ps.x);
            } else if (ps.y > b.y && ps.x < -b.x) {
                s = 4.0 * b.x + 2.0 * b.y + 2.0 * arc + r * atan2(-(ps.x + b.x), ps.y - b.y);
            } else {
                s = 4.0 * b.x + 2.0 * b.y + 3.0 * arc + (b.y - ps.y);
            }
            float phase = frac(s / period);
            float dashDist = (abs(phase - 0.5) - 0.25) * period;
            borderMask *= saturate(0.5 - dashDist);
        }

        float4 bc = input.borderCol;
        float3 overRgb = bc.rgb * bc.a + outCol.rgb * (1.0 - bc.a);
        float overA = bc.a + outCol.a * (1.0 - bc.a);
        outCol = lerp(outCol, float4(overRgb, overA), borderMask);
    }

    outCol *= outerMask;
    o.color = outCol;
    o.blend = float4(outCol.aaa, outCol.a);
    return o;
}
)";

class MemFontFileStream : public IDWriteFontFileStream {
public:
    MemFontFileStream(const uint8_t* data, UINT64 size) : data_(data), size_(size) {}
    virtual ~MemFontFileStream() = default;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteFontFileStream)) {
            *ppv = static_cast<IDWriteFontFileStream*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE ReadFileFragment(const void** fragment_start, UINT64 offset,
                                               UINT64 fragment_size, void** fragment_context) override {
        if (offset + fragment_size > size_) return E_FAIL;
        *fragment_start = data_ + offset;
        *fragment_context = nullptr;
        return S_OK;
    }
    void STDMETHODCALLTYPE ReleaseFileFragment(void*) override {}
    HRESULT STDMETHODCALLTYPE GetFileSize(UINT64* size) override {
        *size = size_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetLastWriteTime(UINT64* last_writetime) override {
        *last_writetime = 0;
        return S_OK;
    }

private:
    LONG ref_ = 1;
    const uint8_t* data_;
    UINT64 size_;
};

class MemFontFileLoader : public IDWriteFontFileLoader {
public:
    MemFontFileLoader(const uint8_t* data, UINT64 size) : data_(data), size_(size) {}
    virtual ~MemFontFileLoader() = default;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteFontFileLoader)) {
            *ppv = static_cast<IDWriteFontFileLoader*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE CreateStreamFromKey(const void*, UINT32, IDWriteFontFileStream** stream) override {
        *stream = new MemFontFileStream(data_, size_);
        return S_OK;
    }

private:
    LONG ref_ = 1;
    const uint8_t* data_;
    UINT64 size_;
};

class MemFontFileEnumerator : public IDWriteFontFileEnumerator {
public:
    MemFontFileEnumerator(IDWriteFactory* factory, IDWriteFontFileLoader* loader)
        : factory_(factory), loader_(loader) {
        factory_->AddRef();
        loader_->AddRef();
    }
    virtual ~MemFontFileEnumerator() {
        loader_->Release();
        factory_->Release();
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteFontFileEnumerator)) {
            *ppv = static_cast<IDWriteFontFileEnumerator*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE MoveNext(WINBOOL* has_current_file) override {
        if (index_ == 0) {
            ++index_;
            *has_current_file = TRUE;
        } else {
            *has_current_file = FALSE;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetCurrentFontFile(IDWriteFontFile** font_file) override {
        return factory_->CreateCustomFontFileReference(&key_, sizeof(key_), loader_, font_file);
    }

private:
    LONG ref_ = 1;
    IDWriteFactory* factory_;
    IDWriteFontFileLoader* loader_;
    uint32_t key_ = 1;
    int index_ = 0;
};

class MemFontCollectionLoader : public IDWriteFontCollectionLoader {
public:
    explicit MemFontCollectionLoader(IDWriteFontFileLoader* fileLoader) : fileLoader_(fileLoader) {
        fileLoader_->AddRef();
    }
    virtual ~MemFontCollectionLoader() { fileLoader_->Release(); }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteFontCollectionLoader)) {
            *ppv = static_cast<IDWriteFontCollectionLoader*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return r;
    }

    HRESULT STDMETHODCALLTYPE CreateEnumeratorFromKey(IDWriteFactory* factory, const void*, UINT32,
                                                    IDWriteFontFileEnumerator** enumerator) override {
        *enumerator = new MemFontFileEnumerator(factory, fileLoader_);
        return S_OK;
    }

private:
    LONG ref_ = 1;
    IDWriteFontFileLoader* fileLoader_;
};

class TextRenderer : public IDWriteTextRenderer {
public:
    explicit TextRenderer(GfxContext* gfx) : gfx_(gfx) {}
    virtual ~TextRenderer() = default;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWritePixelSnapping) || riid == __uuidof(IDWriteTextRenderer)) {
            *ppv = static_cast<IDWriteTextRenderer*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }

    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, WINBOOL* disabled) override {
        *disabled = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* m) override {
        *m = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* ppd) override {
        *ppd = 1.0f;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DrawGlyphRun(
        void*, FLOAT bx, FLOAT by, DWRITE_MEASURING_MODE,
        const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) override {
        if (!run || !run->fontFace) return S_OK;
        float cx = bx;
        bool rtl = (run->bidiLevel & 1) != 0;
        for (UINT32 i = 0; i < run->glyphCount; ++i) {
            float adv = run->glyphAdvances ? run->glyphAdvances[i] : 0.0f;
            float offAdv = run->glyphOffsets ? run->glyphOffsets[i].advanceOffset : 0.0f;
            float offAsc = run->glyphOffsets ? run->glyphOffsets[i].ascenderOffset : 0.0f;
            if (rtl) cx -= adv;
            float gx = rtl ? (cx - offAdv) : (cx + offAdv);
            float gy = by - offAsc;
            gfx_->AddLayoutGlyph(run->fontFace, run->glyphIndices[i], gx, gy, run->fontEmSize);
            if (!rtl) cx += adv;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, WINBOOL, WINBOOL, IUnknown*) override { return S_OK; }

private:
    GfxContext* gfx_;
};

float SnapPx(float v) { return std::roundf(v); }

std::wstring PickFont(IDWriteFontCollection* fonts, const wchar_t* primary, const wchar_t* fallback) {
    if (fonts) {
        UINT32 idx = 0;
        WINBOOL exists = FALSE;
        if (SUCCEEDED(fonts->FindFamilyName(primary, &idx, &exists)) && exists) return primary;
    }
    return fallback;
}

struct Vec2 { float x, y; };

struct SvgSubpath {
    std::vector<Vec2> pts;
    bool closed = false;
};

void SkipSvgWs(const char*& p) {
    while (*p && (std::isspace((unsigned char)*p) || *p == ',')) ++p;
}

bool HasSvgNum(const char* p) {
    SkipSvgWs(p);
    return *p && (std::isdigit((unsigned char)*p) || *p == '-' || *p == '+' || *p == '.');
}

float ReadSvgNum(const char*& p) {
    SkipSvgWs(p);
    char* end = nullptr;
    float v = std::strtof(p, &end);
    p = (end > p) ? end : p + 1;
    return v;
}

int ReadSvgFlag(const char*& p) {
    SkipSvgWs(p);
    int v = (*p == '1') ? 1 : 0;
    if (*p) ++p;
    return v;
}

void FlattenCubic(std::vector<Vec2>& pts, Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3) {
    constexpr int steps = 12;
    for (int i = 1; i <= steps; ++i) {
        float t = float(i) / steps;
        float u = 1.0f - t;
        pts.push_back({
            u*u*u*p0.x + 3*u*u*t*p1.x + 3*u*t*t*p2.x + t*t*t*p3.x,
            u*u*u*p0.y + 3*u*u*t*p1.y + 3*u*t*t*p2.y + t*t*t*p3.y
        });
    }
}

void FlattenQuad(std::vector<Vec2>& pts, Vec2 p0, Vec2 p1, Vec2 p2) {
    constexpr int steps = 10;
    for (int i = 1; i <= steps; ++i) {
        float t = float(i) / steps;
        float u = 1.0f - t;
        pts.push_back({
            u*u*p0.x + 2*u*t*p1.x + t*t*p2.x,
            u*u*p0.y + 2*u*t*p1.y + t*t*p2.y
        });
    }
}

void FlattenArc(std::vector<Vec2>& pts, Vec2 p0, float rx, float ry, float phiDeg,
                int largeArc, int sweep, Vec2 p1) {
    if (std::fabs(p0.x - p1.x) < 1e-4f && std::fabs(p0.y - p1.y) < 1e-4f) return;
    if (rx <= 1e-4f || ry <= 1e-4f) { pts.push_back(p1); return; }
    rx = std::fabs(rx);
    ry = std::fabs(ry);

    float phi = phiDeg * (3.14159265f / 180.0f);
    float cosP = std::cosf(phi), sinP = std::sinf(phi);
    float dx2 = (p0.x - p1.x) * 0.5f;
    float dy2 = (p0.y - p1.y) * 0.5f;
    float x1p = cosP * dx2 + sinP * dy2;
    float y1p = -sinP * dx2 + cosP * dy2;

    float lambda = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
    if (lambda > 1.0f) {
        float s = std::sqrtf(lambda);
        rx *= s;
        ry *= s;
    }

    float rx2 = rx * rx, ry2 = ry * ry;
    float x1p2 = x1p * x1p, y1p2 = y1p * y1p;
    float den = rx2 * y1p2 + ry2 * x1p2;
    float num = std::max(0.0f, rx2 * ry2 - den);
    float coef = std::sqrtf(num / std::max(den, 1e-8f)) * ((largeArc == sweep) ? -1.0f : 1.0f);
    float cxp = coef * (rx * y1p / ry);
    float cyp = coef * -(ry * x1p / rx);

    float cx = cosP * cxp - sinP * cyp + (p0.x + p1.x) * 0.5f;
    float cy = sinP * cxp + cosP * cyp + (p0.y + p1.y) * 0.5f;

    auto vecAng = [](float ux, float uy, float vx, float vy) {
        return std::atan2f(ux * vy - uy * vx, ux * vx + uy * vy);
    };

    float ux = (x1p - cxp) / rx, uy = (y1p - cyp) / ry;
    float vx = (-x1p - cxp) / rx, vy = (-y1p - cyp) / ry;
    float theta1 = vecAng(1.0f, 0.0f, ux, uy);
    float dtheta = vecAng(ux, uy, vx, vy);
    constexpr float kTwoPi = 6.2831853f;
    if (!sweep && dtheta > 0.0f) dtheta -= kTwoPi;
    if (sweep && dtheta < 0.0f) dtheta += kTwoPi;

    int steps = std::max(8, int(std::ceilf(std::fabs(dtheta) * std::max(rx, ry) * 2.0f)));
    steps = std::min(steps, 64);
    for (int i = 1; i <= steps; ++i) {
        float a = theta1 + dtheta * (float(i) / steps);
        float px = rx * std::cosf(a);
        float py = ry * std::sinf(a);
        pts.push_back({cx + cosP * px - sinP * py, cy + sinP * px + cosP * py});
    }
}

std::vector<SvgSubpath> ParseSvgPath(const char* d, float scale, float offset) {
    std::vector<SvgSubpath> subs;
    const char* p = d;
    char cmd = 0;
    Vec2 cur{0, 0}, start{0, 0}, lastCtrl{0, 0};
    char lastCmd = 0;

    auto addPt = [&](Vec2 v) {
        if (subs.empty()) subs.push_back({});
        subs.back().pts.push_back({v.x * scale + offset, v.y * scale + offset});
    };

    while (*p) {
        SkipSvgWs(p);
        if (!*p) break;
        if (std::isalpha((unsigned char)*p)) {
            cmd = *p++;
        } else if (!HasSvgNum(p)) {
            ++p;
            continue;
        }

        bool rel = std::islower((unsigned char)cmd) != 0;
        char uc = char(std::toupper((unsigned char)cmd));

        if (uc == 'Z') {
            if (!subs.empty()) {
                subs.back().closed = true;
                cur = start;
            }
            lastCmd = uc;
            continue;
        }

        if (uc == 'M') {
            float x = ReadSvgNum(p), y = ReadSvgNum(p);
            if (rel) { x += cur.x; y += cur.y; }
            cur = start = {x, y};
            subs.push_back({});
            addPt(cur);
            cmd = rel ? 'l' : 'L';
            lastCmd = 'M';
            continue;
        }

        if (uc == 'L') {
            float x = ReadSvgNum(p), y = ReadSvgNum(p);
            if (rel) { x += cur.x; y += cur.y; }
            cur = {x, y};
            addPt(cur);
        } else if (uc == 'H') {
            float x = ReadSvgNum(p);
            if (rel) x += cur.x;
            cur.x = x;
            addPt(cur);
        } else if (uc == 'V') {
            float y = ReadSvgNum(p);
            if (rel) y += cur.y;
            cur.y = y;
            addPt(cur);
        } else if (uc == 'C') {
            float x1 = ReadSvgNum(p), y1 = ReadSvgNum(p);
            float x2 = ReadSvgNum(p), y2 = ReadSvgNum(p);
            float x = ReadSvgNum(p), y = ReadSvgNum(p);
            if (rel) { x1 += cur.x; y1 += cur.y; x2 += cur.x; y2 += cur.y; x += cur.x; y += cur.y; }
            if (subs.empty()) subs.push_back({});
            std::vector<Vec2> tmp;
            FlattenCubic(tmp, cur, {x1, y1}, {x2, y2}, {x, y});
            for (auto& pt : tmp) addPt(pt);
            lastCtrl = {x2, y2};
            cur = {x, y};
        } else if (uc == 'S') {
            float x2 = ReadSvgNum(p), y2 = ReadSvgNum(p);
            float x = ReadSvgNum(p), y = ReadSvgNum(p);
            if (rel) { x2 += cur.x; y2 += cur.y; x += cur.x; y += cur.y; }
            Vec2 c1 = (lastCmd == 'C' || lastCmd == 'S') ? Vec2{2*cur.x - lastCtrl.x, 2*cur.y - lastCtrl.y} : cur;
            std::vector<Vec2> tmp;
            FlattenCubic(tmp, cur, c1, {x2, y2}, {x, y});
            for (auto& pt : tmp) addPt(pt);
            lastCtrl = {x2, y2};
            cur = {x, y};
        } else if (uc == 'Q') {
            float x1 = ReadSvgNum(p), y1 = ReadSvgNum(p);
            float x = ReadSvgNum(p), y = ReadSvgNum(p);
            if (rel) { x1 += cur.x; y1 += cur.y; x += cur.x; y += cur.y; }
            std::vector<Vec2> tmp;
            FlattenQuad(tmp, cur, {x1, y1}, {x, y});
            for (auto& pt : tmp) addPt(pt);
            lastCtrl = {x1, y1};
            cur = {x, y};
        } else if (uc == 'A') {
            float rx = ReadSvgNum(p), ry = ReadSvgNum(p);
            float rot = ReadSvgNum(p);
            int largeA = ReadSvgFlag(p), sweep = ReadSvgFlag(p);
            float x = ReadSvgNum(p), y = ReadSvgNum(p);
            if (rel) { x += cur.x; y += cur.y; }
            std::vector<Vec2> tmp;
            FlattenArc(tmp, cur, rx, ry, rot, largeA, sweep, {x, y});
            for (auto& pt : tmp) addPt(pt);
            cur = {x, y};
        }
        lastCmd = uc;
    }
    return subs;
}

float DistPointSeg(Vec2 p, Vec2 a, Vec2 b) {
    float vx = b.x - a.x, vy = b.y - a.y;
    float wx = p.x - a.x, wy = p.y - a.y;
    float l2 = vx * vx + vy * vy;
    float t = (l2 > 1e-8f) ? std::clamp((wx * vx + wy * vy) / l2, 0.0f, 1.0f) : 0.0f;
    float dx = p.x - (a.x + vx * t);
    float dy = p.y - (a.y + vy * t);
    return std::sqrtf(dx * dx + dy * dy);
}

bool PointInSubpaths(Vec2 p, const std::vector<SvgSubpath>& subs) {
    int winding = 0;
    for (const auto& sp : subs) {
        size_t n = sp.pts.size();
        if (n < 2) continue;
        for (size_t i = 0; i < n; ++i) {
            Vec2 a = sp.pts[i];
            Vec2 b = sp.pts[(i + 1) % n];
            if (a.y <= p.y) {
                if (b.y > p.y && (b.x - a.x) * (p.y - a.y) - (p.x - a.x) * (b.y - a.y) > 0.0f) ++winding;
            } else {
                if (b.y <= p.y && (b.x - a.x) * (p.y - a.y) - (p.x - a.x) * (b.y - a.y) < 0.0f) --winding;
            }
        }
    }
    return winding != 0;
}

}

void GfxContext::LoadEmbeddedFont() {
    const uint8_t* ptr = nullptr;
    UINT64 sz = 0;

    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (res) {
        HGLOBAL hg = LoadResource(nullptr, res);
        if (hg) {
            ptr = static_cast<const uint8_t*>(LockResource(hg));
            sz = SizeofResource(nullptr, res);
        }
    }

    if (!ptr || sz == 0) {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring dir(exePath);
        size_t slash = dir.find_last_of(L"\\/");
        std::wstring fontPath = (slash == std::wstring::npos ? L"" : dir.substr(0, slash + 1)) + L"intervar.ttf";
        HANDLE hf = CreateFileW(fontPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hf != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER fsz = {};
            if (GetFileSizeEx(hf, &fsz) && fsz.QuadPart > 0) {
                embeddedFontData_.resize(size_t(fsz.QuadPart));
                DWORD readBytes = 0;
                if (ReadFile(hf, embeddedFontData_.data(), DWORD(fsz.QuadPart), &readBytes, nullptr) && readBytes == fsz.QuadPart) {
                    ptr = embeddedFontData_.data();
                    sz = readBytes;
                }
            }
            CloseHandle(hf);
        }
    }

    if (!ptr || sz == 0) return;

    *memFileLoader_.GetAddressOf() = new MemFontFileLoader(ptr, sz);
    *memColLoader_.GetAddressOf() = new MemFontCollectionLoader(memFileLoader_.Get());
    if (FAILED(dwrite_->RegisterFontFileLoader(memFileLoader_.Get()))) return;
    if (FAILED(dwrite_->RegisterFontCollectionLoader(memColLoader_.Get()))) return;

    uint32_t colKey = 1;
    if (SUCCEEDED(dwrite_->CreateCustomFontCollection(memColLoader_.Get(), &colKey, sizeof(colKey), customCollection_.GetAddressOf()))) {
        if (customCollection_ && customCollection_->GetFontFamilyCount() > 0) {
            ComPtr<IDWriteFontFamily> fam;
            if (SUCCEEDED(customCollection_->GetFontFamily(0, fam.GetAddressOf()))) {
                ComPtr<IDWriteLocalizedStrings> names;
                if (SUCCEEDED(fam->GetFamilyNames(names.GetAddressOf())) && names->GetCount() > 0) {
                    UINT32 len = 0;
                    if (SUCCEEDED(names->GetStringLength(0, &len))) {
                        std::wstring buf(len + 1, L'\0');
                        if (SUCCEEDED(names->GetString(0, buf.data(), len + 1))) {
                            buf.resize(len);
                            uiFontFamily_ = buf;
                        }
                    }
                }
            }
        }
    }
}

bool GfxContext::Init(HWND hwnd, uint32_t widthPx, uint32_t heightPx, float dpiScale) {
    hwnd_ = hwnd;
    widthPx_ = std::max(1u, widthPx);
    heightPx_ = std::max(1u, heightPx);
    dpiScale_ = dpiScale;

    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                                   levels, 2, D3D11_SDK_VERSION,
                                   device_.GetAddressOf(), nullptr, ctx_.GetAddressOf());
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags,
                               levels, 2, D3D11_SDK_VERSION,
                               device_.GetAddressOf(), nullptr, ctx_.GetAddressOf());
        if (FAILED(hr)) return false;
    }

    ComPtr<IDXGIDevice1> dxgiDev;
    if (FAILED(device_->QueryInterface(__uuidof(IDXGIDevice1), (void**)dxgiDev.GetAddressOf()))) return false;
    dxgiDev->SetMaximumFrameLatency(1);

    ComPtr<IDXGIAdapter> adapter;
    dxgiDev->GetAdapter(adapter.GetAddressOf());
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(adapter->GetParent(__uuidof(IDXGIFactory2), (void**)factory.GetAddressOf()))) return false;
    factory->MakeWindowAssociation(hwnd_, DXGI_MWA_NO_ALT_ENTER);

    DXGI_SWAP_CHAIN_DESC1 scDesc = {};
    scDesc.Width = widthPx_;
    scDesc.Height = heightPx_;
    scDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scDesc.SampleDesc = {1, 0};
    scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scDesc.BufferCount = 2;
    scDesc.Scaling = DXGI_SCALING_NONE;
    scDesc.SwapEffect = (DXGI_SWAP_EFFECT)4;
    scDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    hr = factory->CreateSwapChainForHwnd(device_.Get(), hwnd_, &scDesc, nullptr, nullptr, swapChain_.GetAddressOf());
    if (FAILED(hr)) {
        scDesc.Scaling = DXGI_SCALING_STRETCH;
        scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        hr = factory->CreateSwapChainForHwnd(device_.Get(), hwnd_, &scDesc, nullptr, nullptr, swapChain_.GetAddressOf());
    }
    if (FAILED(hr)) {
        scDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        hr = factory->CreateSwapChainForHwnd(device_.Get(), hwnd_, &scDesc, nullptr, nullptr, swapChain_.GetAddressOf());
    }
    if (FAILED(hr)) return false;

    if (!CreateRenderTarget() || !CreatePipeline() || !CreateAtlas()) return false;

    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   (IUnknown**)dwrite_.GetAddressOf()))) return false;

    ComPtr<IDWriteFontCollection> sysFonts;
    dwrite_->GetSystemFontCollection(sysFonts.GetAddressOf(), FALSE);
    uiFontFamily_ = PickFont(sysFonts.Get(), L"Segoe UI Variable Text", L"Segoe UI");
    monoFontFamily_ = PickFont(sysFonts.Get(), L"Cascadia Mono", L"Consolas");
    serifFontFamily_ = PickFont(sysFonts.Get(), L"Georgia", L"Times New Roman");
    iconFontFamily_ = PickFont(sysFonts.Get(), L"Segoe Fluent Icons", L"Segoe MDL2 Assets");

    LoadEmbeddedFont();

    EnsureInstanceCapacity(8192);
    initialized_ = true;
    return true;
}

void GfxContext::Shutdown() {
    initialized_ = false;
    layoutCache_.clear();
    svgCache_.clear();
    imageCache_.clear();
    glyphCache_.clear();
    atlasFaceRefs_.clear();
    customCollection_.Reset();
    if (dwrite_) {
        if (memColLoader_) dwrite_->UnregisterFontCollectionLoader(memColLoader_.Get());
        if (memFileLoader_) dwrite_->UnregisterFontFileLoader(memFileLoader_.Get());
    }
    memColLoader_.Reset();
    memFileLoader_.Reset();
    embeddedFontData_.clear();
    dwrite_.Reset();
    linearSampler_.Reset();
    atlasSrv_.Reset();
    atlasTex_.Reset();
    instanceSrv_.Reset();
    instanceBuf_.Reset();
    cbScreen_.Reset();
    rastState_.Reset();
    blendState_.Reset();
    ps_.Reset();
    vs_.Reset();
    rtv_.Reset();
    swapChain_.Reset();
    ctx_.Reset();
    device_.Reset();
}

bool GfxContext::CreateRenderTarget() {
    rtv_.Reset();
    ComPtr<ID3D11Texture2D> backBuf;
    if (FAILED(swapChain_->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)backBuf.GetAddressOf()))) return false;
    D3D11_RENDER_TARGET_VIEW_DESC rtvDesc = {};
    rtvDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    return SUCCEEDED(device_->CreateRenderTargetView(backBuf.Get(), &rtvDesc, rtv_.GetAddressOf()));
}

bool GfxContext::CreatePipeline() {
    HMODULE compilerMod = LoadLibraryW(L"d3dcompiler_47.dll");
    pD3DCompile compileFn = nullptr;
    if (compilerMod) {
        compileFn = reinterpret_cast<pD3DCompile>(reinterpret_cast<void*>(GetProcAddress(compilerMod, "D3DCompile")));
    }
    if (!compileFn) compileFn = D3DCompile;

    ComPtr<ID3DBlob> vsBlob, psBlob, errBlob;
    UINT cflags = D3DCOMPILE_OPTIMIZATION_LEVEL3;
    HRESULT hr = compileFn(kShaderSrc, std::strlen(kShaderSrc), nullptr, nullptr, nullptr,
                           "VSMain", "vs_5_0", cflags, 0, vsBlob.GetAddressOf(), errBlob.GetAddressOf());
    if (FAILED(hr)) {
        if (errBlob) MessageBoxA(hwnd_, (const char*)errBlob->GetBufferPointer(), "VS Compile Error", MB_OK);
        return false;
    }

    errBlob.Reset();
    hr = compileFn(kShaderSrc, std::strlen(kShaderSrc), nullptr, nullptr, nullptr,
                   "PSMain", "ps_5_0", cflags, 0, psBlob.GetAddressOf(), errBlob.GetAddressOf());
    if (FAILED(hr)) {
        if (errBlob) MessageBoxA(hwnd_, (const char*)errBlob->GetBufferPointer(), "PS Compile Error", MB_OK);
        return false;
    }

    if (FAILED(device_->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, vs_.GetAddressOf()))) return false;
    if (FAILED(device_->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, ps_.GetAddressOf()))) return false;

    D3D11_BLEND_DESC bd = {};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC1_COLOR;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC1_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device_->CreateBlendState(&bd, blendState_.GetAddressOf()))) return false;

    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    if (FAILED(device_->CreateRasterizerState(&rd, rastState_.GetAddressOf()))) return false;

    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device_->CreateSamplerState(&sd, linearSampler_.GetAddressOf()))) return false;

    D3D11_BUFFER_DESC cbd = {};
    cbd.ByteWidth = 16;
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return SUCCEEDED(device_->CreateBuffer(&cbd, nullptr, cbScreen_.GetAddressOf()));
}

bool GfxContext::CreateAtlas() {
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = kAtlasSize;
    td.Height = kAtlasSize;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc = {1, 0};
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device_->CreateTexture2D(&td, nullptr, atlasTex_.GetAddressOf()))) return false;
    return SUCCEEDED(device_->CreateShaderResourceView(atlasTex_.Get(), nullptr, atlasSrv_.GetAddressOf()));
}

void GfxContext::EnsureInstanceCapacity(size_t needed) {
    if (needed <= instanceCap_) return;
    size_t newCap = std::max<size_t>(8192, instanceCap_);
    while (newCap < needed) newCap *= 2;
    instanceSrv_.Reset();
    instanceBuf_.Reset();

    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = UINT(newCap * sizeof(GfxInstance));
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    bd.StructureByteStride = sizeof(GfxInstance);
    device_->CreateBuffer(&bd, nullptr, instanceBuf_.GetAddressOf());

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = DXGI_FORMAT_UNKNOWN;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    srvDesc.Buffer.FirstElement = 0;
    srvDesc.Buffer.NumElements = UINT(newCap);
    device_->CreateShaderResourceView(instanceBuf_.Get(), &srvDesc, instanceSrv_.GetAddressOf());
    instanceCap_ = newCap;
}

void GfxContext::Resize(uint32_t widthPx, uint32_t heightPx) {
    if (!initialized_) return;
    widthPx = std::max(1u, widthPx);
    heightPx = std::max(1u, heightPx);
    if (widthPx == widthPx_ && heightPx == heightPx_) return;
    widthPx_ = widthPx;
    heightPx_ = heightPx;
    if (!swapChain_) return;
    ctx_->OMSetRenderTargets(0, nullptr, nullptr);
    rtv_.Reset();
    swapChain_->ResizeBuffers(0, widthPx_, heightPx_, DXGI_FORMAT_UNKNOWN, 0);
    CreateRenderTarget();
}

void GfxContext::SetDpiScale(float dpiScale) {
    if (std::fabs(dpiScale - dpiScale_) > 0.001f) {
        dpiScale_ = dpiScale;
    }
}

void GfxContext::ResetAtlas() {
    glyphCache_.clear();
    svgCache_.clear();
    imageCache_.clear();
    atlasFaceRefs_.clear();
    atlasX_ = 1;
    atlasY_ = 1;
    atlasRowH_ = 0;
}

bool GfxContext::AllocAtlasRect(int w, int h, int& outX, int& outY) {
    if (w > kAtlasSize - 2 || h > kAtlasSize - 2) return false;
    if (atlasX_ + w + 1 > kAtlasSize) {
        atlasX_ = 1;
        atlasY_ += atlasRowH_ + 1;
        atlasRowH_ = 0;
    }
    if (atlasY_ + h + 1 > kAtlasSize) {
        ResetAtlas();
    }
    outX = atlasX_;
    outY = atlasY_;
    atlasX_ += w + 1;
    atlasRowH_ = std::max(atlasRowH_, h);
    return true;
}

const CachedGlyph& GfxContext::GetOrRasterizeGlyph(IDWriteFontFace* face, uint16_t glyphIndex,
                                                   float emSizePx, int phaseX) {
    uint32_t sizeQ = uint32_t(std::roundf(emSizePx * 4.0f));
    GlyphKey key{reinterpret_cast<uintptr_t>(face), glyphIndex, sizeQ, uint8_t(phaseX & 3)};
    auto it = glyphCache_.find(key);
    if (it != glyphCache_.end()) return it->second;

    CachedGlyph cg = {};
    float adv = 0.0f;
    DWRITE_GLYPH_OFFSET off = {0.0f, 0.0f};
    DWRITE_GLYPH_RUN run = {};
    run.fontFace = face;
    run.fontEmSize = sizeQ * 0.25f;
    run.glyphCount = 1;
    run.glyphIndices = &glyphIndex;
    run.glyphAdvances = &adv;
    run.glyphOffsets = &off;

    ComPtr<IDWriteGlyphRunAnalysis> analysis;
    if (SUCCEEDED(dwrite_->CreateGlyphRunAnalysis(
            &run, 1.0f, nullptr,
            DWRITE_RENDERING_MODE_CLEARTYPE_NATURAL_SYMMETRIC,
            DWRITE_MEASURING_MODE_NATURAL,
            (phaseX & 3) * 0.25f, 0.0f, analysis.GetAddressOf()))) {

        RECT rc = {};
        DWRITE_TEXTURE_TYPE texType = DWRITE_TEXTURE_CLEARTYPE_3x1;
        HRESULT hr = analysis->GetAlphaTextureBounds(texType, &rc);
        if (FAILED(hr) || rc.right <= rc.left || rc.bottom <= rc.top) {
            texType = DWRITE_TEXTURE_ALIASED_1x1;
            hr = analysis->GetAlphaTextureBounds(texType, &rc);
        }

        if (SUCCEEDED(hr) && rc.right > rc.left && rc.bottom > rc.top) {
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            int ax = 0, ay = 0;
            if (AllocAtlasRect(w, h, ax, ay)) {
                std::vector<uint8_t> raw(size_t(w) * h * (texType == DWRITE_TEXTURE_CLEARTYPE_3x1 ? 3 : 1));
                if (SUCCEEDED(analysis->CreateAlphaTexture(texType, &rc, raw.data(), UINT32(raw.size())))) {
                    std::vector<uint32_t> rgba(size_t(w) * h);
                    if (texType == DWRITE_TEXTURE_CLEARTYPE_3x1) {
                        for (int i = 0; i < w * h; ++i) {
                            uint8_t r = raw[i * 3 + 0];
                            uint8_t g = raw[i * 3 + 1];
                            uint8_t b = raw[i * 3 + 2];
                            uint8_t a = std::max({r, g, b});
                            rgba[i] = RGBA(r, g, b, a);
                        }
                    } else {
                        for (int i = 0; i < w * h; ++i) {
                            uint8_t a = raw[i];
                            rgba[i] = RGBA(a, a, a, a);
                        }
                    }

                    D3D11_BOX box = {UINT(ax), UINT(ay), 0, UINT(ax + w), UINT(ay + h), 1};
                    ctx_->UpdateSubresource(atlasTex_.Get(), 0, &box, rgba.data(), UINT(w * 4), 0);

                    cg.x = float(rc.left);
                    cg.y = float(rc.top);
                    cg.w = float(w);
                    cg.h = float(h);
                    cg.u = float(ax);
                    cg.v = float(ay);
                    cg.valid = true;
                }
            }
        }
    }

    ComPtr<IDWriteFontFace> ref;
    *ref.GetAddressOf() = face;
    face->AddRef();
    atlasFaceRefs_.push_back(std::move(ref));
    auto [ins, _] = glyphCache_.emplace(key, cg);
    return ins->second;
}

const CachedSvg& GfxContext::GetOrRasterizeSvg(const char* pathData, float viewBox,
                                               float sizePx, float strokeWidthPx) {
    uint32_t vbQ = uint32_t(std::roundf(viewBox * 16.0f));
    uint32_t szQ = uint32_t(std::roundf(sizePx * 4.0f));
    uint32_t stQ = uint32_t(std::roundf(strokeWidthPx * 16.0f));
    SvgKey key{reinterpret_cast<uintptr_t>(pathData), vbQ, szQ, stQ};
    auto it = svgCache_.find(key);
    if (it != svgCache_.end()) return it->second;

    CachedSvg cs = {};
    int pad = 2;
    int pxSize = std::max(4, int(std::roundf(sizePx)));
    int w = pxSize + pad * 2;
    int h = pxSize + pad * 2;

    int ax = 0, ay = 0;
    if (AllocAtlasRect(w, h, ax, ay)) {
        float scale = float(pxSize) / std::max(1.0f, viewBox);
        std::vector<SvgSubpath> subs = ParseSvgPath(pathData, scale, float(pad));
        std::vector<uint32_t> rgba(size_t(w) * h, 0);

        if (strokeWidthPx > 0.0f) {
            float halfW = strokeWidthPx * 0.5f;
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    Vec2 pt{x + 0.5f, y + 0.5f};
                    float minD = 1e9f;
                    for (const auto& sp : subs) {
                        size_t n = sp.pts.size();
                        if (n == 0) continue;
                        for (size_t i = 0; i + 1 < n; ++i) {
                            minD = std::min(minD, DistPointSeg(pt, sp.pts[i], sp.pts[i + 1]));
                        }
                        if (sp.closed && n > 1) {
                            minD = std::min(minD, DistPointSeg(pt, sp.pts[n - 1], sp.pts[0]));
                        }
                    }
                    float cov = std::clamp(0.5f + halfW - minD, 0.0f, 1.0f);
                    uint8_t a = uint8_t(std::roundf(cov * 255.0f));
                    rgba[size_t(y) * w + x] = RGBA(255, 255, 255, a);
                }
            }
        } else {
            static constexpr float kOff[4] = {0.125f, 0.375f, 0.625f, 0.875f};
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    int hits = 0;
                    for (int sy = 0; sy < 4; ++sy) {
                        for (int sx = 0; sx < 4; ++sx) {
                            if (PointInSubpaths({x + kOff[sx], y + kOff[sy]}, subs)) ++hits;
                        }
                    }
                    uint8_t a = uint8_t((hits * 255 + 8) / 16);
                    rgba[size_t(y) * w + x] = RGBA(255, 255, 255, a);
                }
            }
        }

        D3D11_BOX box = {UINT(ax), UINT(ay), 0, UINT(ax + w), UINT(ay + h), 1};
        ctx_->UpdateSubresource(atlasTex_.Get(), 0, &box, rgba.data(), UINT(w * 4), 0);

        cs.w = float(w);
        cs.h = float(h);
        cs.u = float(ax);
        cs.v = float(ay);
        cs.valid = true;
    }

    auto [ins, _] = svgCache_.emplace(key, cs);
    return ins->second;
}

const CachedIcon& GfxContext::GetOrUploadImage(uint64_t imageId, const uint8_t* rgba, int imgW, int imgH) {
    auto it = imageCache_.find(imageId);
    if (it != imageCache_.end()) return it->second;

    CachedIcon ci = {};
    if (rgba && imgW > 0 && imgH > 0) {
        int ax = 0, ay = 0;
        if (AllocAtlasRect(imgW, imgH, ax, ay)) {
            D3D11_BOX box = {UINT(ax), UINT(ay), 0, UINT(ax + imgW), UINT(ay + imgH), 1};
            ctx_->UpdateSubresource(atlasTex_.Get(), 0, &box, rgba, UINT(imgW * 4), 0);
            ci.u = float(ax);
            ci.v = float(ay);
            ci.w = float(imgW);
            ci.h = float(imgH);
            ci.valid = true;
        }
    }
    auto [ins, _] = imageCache_.emplace(imageId, ci);
    return ins->second;
}

void GfxContext::AddLayoutGlyph(IDWriteFontFace* face, uint16_t index, float xDip, float yDip, float emSizeDip) {
    if (!activeBuildLayout_) return;
    ComPtr<IDWriteFontFace> ref;
    *ref.GetAddressOf() = face;
    face->AddRef();
    activeBuildLayout_->glyphs.push_back({std::move(ref), index, xDip, yDip, emSizeDip});
}

const CachedTextLayout& GfxContext::GetOrBuildLayout(const std::wstring& text, float maxW, float maxH,
                                                     float sizeDip, FontWeight weight,
                                                     TextAlign align, FontKind kind) {
    uint32_t sizeQ = uint32_t(std::roundf(sizeDip * 16.0f));
    uint32_t maxWQ = uint32_t(std::roundf(maxW * 4.0f));
    LayoutKey key{text, sizeQ, maxWQ, uint16_t(weight), uint8_t(align), uint8_t(kind)};

    auto it = layoutCache_.find(key);
    if (it != layoutCache_.end()) {
        it->second.lastUsedFrame = frameIndex_;
        return it->second;
    }

    if (layoutCache_.size() > 1024) {
        for (auto iter = layoutCache_.begin(); iter != layoutCache_.end();) {
            if (frameIndex_ - iter->second.lastUsedFrame > 120) {
                iter = layoutCache_.erase(iter);
            } else {
                ++iter;
            }
        }
        if (layoutCache_.size() > 1024) layoutCache_.clear();
    }

    CachedTextLayout entry;
    entry.lastUsedFrame = frameIndex_;

    const std::wstring* family = &uiFontFamily_;
    IDWriteFontCollection* col = (kind == FontKind::UI && customCollection_) ? customCollection_.Get() : nullptr;
    if (kind == FontKind::Mono) family = &monoFontFamily_;
    else if (kind == FontKind::Serif) family = &serifFontFamily_;
    else if (kind == FontKind::Icon) family = &iconFontFamily_;

    ComPtr<IDWriteTextFormat> fmt;
    if (SUCCEEDED(dwrite_->CreateTextFormat(
            family->c_str(), col,
            DWRITE_FONT_WEIGHT(int(weight)),
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            sizeDip, L"en-US", fmt.GetAddressOf()))) {

        DWRITE_TEXT_ALIGNMENT dalign = DWRITE_TEXT_ALIGNMENT_LEADING;
        if (align == TextAlign::Center) dalign = DWRITE_TEXT_ALIGNMENT_CENTER;
        else if (align == TextAlign::Trailing) dalign = DWRITE_TEXT_ALIGNMENT_TRAILING;
        fmt->SetTextAlignment(dalign);

        if (maxH > 0.0f) {
            fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        ComPtr<IDWriteTextLayout> layout;
        if (SUCCEEDED(dwrite_->CreateTextLayout(
                text.c_str(), UINT32(text.size()), fmt.Get(),
                maxW > 0.0f ? maxW : 10000.0f,
                maxH > 0.0f ? maxH : 10000.0f,
                layout.GetAddressOf()))) {

            DWRITE_TEXT_METRICS tm = {};
            layout->GetMetrics(&tm);
            entry.widthDip = tm.widthIncludingTrailingWhitespace;
            entry.heightDip = tm.height;

            TextRenderer renderer(this);
            activeBuildLayout_ = &entry;
            layout->Draw(nullptr, &renderer, 0.0f, 0.0f);
            activeBuildLayout_ = nullptr;
        }
    }

    auto [ins, _] = layoutCache_.emplace(std::move(key), std::move(entry));
    return ins->second;
}

void GfxContext::SnapClip(float& x0, float& y0, float& x1, float& y1) const {
    if (clipStack_.empty()) {
        x0 = 0.0f;
        y0 = 0.0f;
        x1 = float(widthPx_);
        y1 = float(heightPx_);
    } else {
        const auto& c = clipStack_.back();
        x0 = c.x0;
        y0 = c.y0;
        x1 = c.x1;
        y1 = c.y1;
    }
}

void GfxContext::BeginFrame(uint32_t clearColor) {
    if (!initialized_) return;
    ++frameIndex_;
    instances_.clear();
    clipStack_.clear();

    float r = ((clearColor) & 0xFF) / 255.0f;
    float g = ((clearColor >> 8) & 0xFF) / 255.0f;
    float b = ((clearColor >> 16) & 0xFF) / 255.0f;
    float a = ((clearColor >> 24) & 0xFF) / 255.0f;
    auto toLin = [](float c) {
        return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
    };
    float clearLin[4] = {toLin(r), toLin(g), toLin(b), a};

    ID3D11RenderTargetView* rtvs[] = {rtv_.Get()};
    ctx_->OMSetRenderTargets(1, rtvs, nullptr);
    ctx_->ClearRenderTargetView(rtv_.Get(), clearLin);
}

void GfxContext::EndFrame(bool vsync) {
    if (!initialized_) return;
    lastDrawCalls_ = 0;
    lastInstanceCount_ = uint32_t(instances_.size());

    if (!instances_.empty()) {
        EnsureInstanceCapacity(instances_.size());

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        if (SUCCEEDED(ctx_->Map(cbScreen_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            float dims[4] = {float(widthPx_), float(heightPx_), 0.0f, 0.0f};
            std::memcpy(mapped.pData, dims, sizeof(dims));
            ctx_->Unmap(cbScreen_.Get(), 0);
        }

        if (SUCCEEDED(ctx_->Map(instanceBuf_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            std::memcpy(mapped.pData, instances_.data(), instances_.size() * sizeof(GfxInstance));
            ctx_->Unmap(instanceBuf_.Get(), 0);
        }

        D3D11_VIEWPORT vp = {0.0f, 0.0f, float(widthPx_), float(heightPx_), 0.0f, 1.0f};
        ctx_->RSSetViewports(1, &vp);
        ctx_->RSSetState(rastState_.Get());

        float blendFactor[4] = {0, 0, 0, 0};
        ctx_->OMSetBlendState(blendState_.Get(), blendFactor, 0xFFFFFFFF);
        ID3D11RenderTargetView* rtvs[] = {rtv_.Get()};
        ctx_->OMSetRenderTargets(1, rtvs, nullptr);

        ctx_->IASetInputLayout(nullptr);
        ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

        ID3D11Buffer* cbs[] = {cbScreen_.Get()};
        ctx_->VSSetConstantBuffers(0, 1, cbs);
        ctx_->VSSetShader(vs_.Get(), nullptr, 0);
        ID3D11ShaderResourceView* vsSrvs[] = {instanceSrv_.Get()};
        ctx_->VSSetShaderResources(0, 1, vsSrvs);

        ctx_->PSSetShader(ps_.Get(), nullptr, 0);
        ID3D11ShaderResourceView* psSrvs[] = {atlasSrv_.Get()};
        ctx_->PSSetShaderResources(1, 1, psSrvs);
        ID3D11SamplerState* psSamplers[] = {linearSampler_.Get()};
        ctx_->PSSetSamplers(0, 1, psSamplers);

        ctx_->DrawInstanced(4, UINT(instances_.size()), 0, 0);
        lastDrawCalls_ = 1;
    }

    swapChain_->Present(vsync ? 1 : 0, 0);
}

void GfxContext::PushClip(float x, float y, float w, float h) {
    float x0 = SnapPx(x * dpiScale_);
    float y0 = SnapPx(y * dpiScale_);
    float x1 = SnapPx((x + w) * dpiScale_);
    float y1 = SnapPx((y + h) * dpiScale_);
    if (!clipStack_.empty()) {
        const auto& p = clipStack_.back();
        x0 = std::max(x0, p.x0);
        y0 = std::max(y0, p.y0);
        x1 = std::min(x1, p.x1);
        y1 = std::min(y1, p.y1);
    }
    clipStack_.push_back({x0, y0, x1, y1});
}

void GfxContext::PopClip() {
    if (!clipStack_.empty()) clipStack_.pop_back();
}

void GfxContext::DrawSquircle(float x, float y, float w, float h, float radius,
                              uint32_t fillTop, uint32_t fillBottom,
                              uint32_t borderCol, float borderWidth,
                              float power, float softness, float dashPeriod) {
    float px = SnapPx(x * dpiScale_);
    float py = SnapPx(y * dpiScale_);
    float pw = SnapPx((x + w) * dpiScale_) - px;
    float ph = SnapPx((y + h) * dpiScale_) - py;
    if (pw <= 0.0f || ph <= 0.0f) return;

    float bw = (borderWidth > 0.0f) ? std::max(1.0f, std::roundf(borderWidth * dpiScale_)) : 0.0f;
    float rPx = radius * dpiScale_;
    if (power > 2.5f && dashPeriod <= 0.0f) {
        rPx = std::min(rPx * 1.24f, std::min(pw, ph) * 0.5f);
    }

    GfxInstance inst = {};
    inst.rect[0] = px;
    inst.rect[1] = py;
    inst.rect[2] = pw;
    inst.rect[3] = ph;
    SnapClip(inst.clip[0], inst.clip[1], inst.clip[2], inst.clip[3]);
    inst.uv[0] = dashPeriod * dpiScale_;
    inst.col0 = fillTop;
    inst.col1 = fillBottom;
    inst.borderCol = borderCol;
    inst.radius = rPx;
    inst.borderWidth = bw;
    inst.softness = std::max(1.0f, softness * dpiScale_);
    inst.power = power;
    inst.type = 0;
    instances_.push_back(inst);
}

void GfxContext::DrawSquircle(float x, float y, float w, float h, float radius,
                              uint32_t fillCol, uint32_t borderCol,
                              float borderWidth, float power, float dashPeriod) {
    DrawSquircle(x, y, w, h, radius, fillCol, fillCol, borderCol, borderWidth, power, 1.0f, dashPeriod);
}

void GfxContext::DrawShadow(float x, float y, float w, float h, float radius,
                            float blur, uint32_t color, float power) {
    float px = x * dpiScale_;
    float py = y * dpiScale_;
    float pw = w * dpiScale_;
    float ph = h * dpiScale_;
    float rPx = radius * dpiScale_;
    if (power > 2.5f) {
        rPx = std::min(rPx * 1.24f, std::min(pw, ph) * 0.5f);
    }

    GfxInstance inst = {};
    inst.rect[0] = px;
    inst.rect[1] = py;
    inst.rect[2] = pw;
    inst.rect[3] = ph;
    SnapClip(inst.clip[0], inst.clip[1], inst.clip[2], inst.clip[3]);
    inst.col0 = color;
    inst.col1 = color;
    inst.radius = rPx;
    inst.softness = std::max(1.5f, blur * dpiScale_);
    inst.power = power;
    inst.type = 0;
    instances_.push_back(inst);
}

void GfxContext::DrawCircle(float cx, float cy, float radius,
                            uint32_t fillCol, uint32_t borderCol,
                            float borderWidth, float softness) {
    float rPx = radius * dpiScale_;
    float cxPx = cx * dpiScale_;
    float cyPx = cy * dpiScale_;
    float bw = (borderWidth > 0.0f) ? std::max(1.0f, std::roundf(borderWidth * dpiScale_)) : 0.0f;

    GfxInstance inst = {};
    inst.rect[0] = cxPx - rPx;
    inst.rect[1] = cyPx - rPx;
    inst.rect[2] = rPx * 2.0f;
    inst.rect[3] = rPx * 2.0f;
    SnapClip(inst.clip[0], inst.clip[1], inst.clip[2], inst.clip[3]);
    inst.col0 = fillCol;
    inst.col1 = fillCol;
    inst.borderCol = borderCol;
    inst.radius = rPx;
    inst.borderWidth = bw;
    inst.softness = std::max(1.0f, softness * dpiScale_);
    inst.power = 2.0f;
    inst.type = 0;
    instances_.push_back(inst);
}

void GfxContext::DrawLine(float x0, float y0, float x1, float y1,
                          float thickness, uint32_t color) {
    float rPx = std::max(0.5f, thickness * dpiScale_ * 0.5f);
    GfxInstance inst = {};
    inst.rect[0] = x0 * dpiScale_;
    inst.rect[1] = y0 * dpiScale_;
    inst.rect[2] = x1 * dpiScale_;
    inst.rect[3] = y1 * dpiScale_;
    SnapClip(inst.clip[0], inst.clip[1], inst.clip[2], inst.clip[3]);
    inst.col0 = color;
    inst.col1 = color;
    inst.radius = rPx;
    inst.softness = 1.0f;
    inst.power = 2.0f;
    inst.type = 2;
    instances_.push_back(inst);
}

void GfxContext::DrawSvg(const char* pathData, float viewBox,
                         float x, float y, float sizeDip,
                         float strokeWidthDip, uint32_t color) {
    if (!pathData) return;
    float strokePx = (strokeWidthDip > 0.0f) ? std::max(1.0f, strokeWidthDip * dpiScale_) : 0.0f;
    const CachedSvg& cs = GetOrRasterizeSvg(pathData, viewBox, sizeDip * dpiScale_, strokePx);
    if (!cs.valid) return;

    float px = std::roundf(x * dpiScale_) - 2.0f;
    float py = std::roundf(y * dpiScale_) - 2.0f;

    GfxInstance inst = {};
    inst.rect[0] = px;
    inst.rect[1] = py;
    inst.rect[2] = cs.w;
    inst.rect[3] = cs.h;
    SnapClip(inst.clip[0], inst.clip[1], inst.clip[2], inst.clip[3]);
    inst.uv[0] = cs.u;
    inst.uv[1] = cs.v;
    inst.uv[2] = cs.w;
    inst.uv[3] = cs.h;
    inst.col0 = color;
    inst.type = 3;
    instances_.push_back(inst);
}

void GfxContext::DrawImage(uint64_t imageId, const uint8_t* rgba, int imgW, int imgH,
                           float x, float y, float w, float h,
                           float radius, uint32_t tint) {
    if (imageId == 0 || w <= 0.0f || h <= 0.0f) return;
    const CachedIcon& ci = GetOrUploadImage(imageId, rgba, imgW, imgH);
    if (!ci.valid) return;

    float px = SnapPx(x * dpiScale_);
    float py = SnapPx(y * dpiScale_);
    float pw = SnapPx((x + w) * dpiScale_) - px;
    float ph = SnapPx((y + h) * dpiScale_) - py;
    if (pw <= 0.0f || ph <= 0.0f) return;

    GfxInstance inst = {};
    inst.rect[0] = px;
    inst.rect[1] = py;
    inst.rect[2] = pw;
    inst.rect[3] = ph;
    SnapClip(inst.clip[0], inst.clip[1], inst.clip[2], inst.clip[3]);
    inst.uv[0] = ci.u;
    inst.uv[1] = ci.v;
    inst.uv[2] = ci.w;
    inst.uv[3] = ci.h;
    inst.col0 = tint;
    inst.radius = radius * dpiScale_;
    inst.type = 4;
    instances_.push_back(inst);
}

void GfxContext::DrawText(const std::wstring& text, float x, float y, float w, float h,
                          float sizeDip, uint32_t color, FontWeight weight,
                          TextAlign align, FontKind kind) {
    if (text.empty()) return;
    const CachedTextLayout& layout = GetOrBuildLayout(text, w, h, sizeDip, weight, align, kind);

    float originXPx = x * dpiScale_;
    float originYPx = y * dpiScale_;
    float clip[4];
    SnapClip(clip[0], clip[1], clip[2], clip[3]);

    for (const auto& g : layout.glyphs) {
        float gxPx = originXPx + g.xDip * dpiScale_;
        float gyPx = originYPx + g.yDip * dpiScale_;
        float ix = std::floorf(gxPx + 0.125f);
        int phase = int((gxPx + 0.125f - ix) * 4.0f) & 3;
        float iy = std::roundf(gyPx);

        const CachedGlyph& cg = GetOrRasterizeGlyph(g.fontFace.Get(), g.glyphIndex, g.emSizeDip * dpiScale_, phase);
        if (!cg.valid) continue;

        GfxInstance inst = {};
        inst.rect[0] = ix + cg.x;
        inst.rect[1] = iy + cg.y;
        inst.rect[2] = cg.w;
        inst.rect[3] = cg.h;
        inst.clip[0] = clip[0];
        inst.clip[1] = clip[1];
        inst.clip[2] = clip[2];
        inst.clip[3] = clip[3];
        inst.uv[0] = cg.u;
        inst.uv[1] = cg.v;
        inst.uv[2] = cg.w;
        inst.uv[3] = cg.h;
        inst.col0 = color;
        inst.type = 1;
        instances_.push_back(inst);
    }
}

float GfxContext::MeasureTextWidth(const std::wstring& text, float sizeDip, FontWeight weight, FontKind kind) {
    if (text.empty()) return 0.0f;
    return GetOrBuildLayout(text, 0.0f, 0.0f, sizeDip, weight, TextAlign::Leading, kind).widthDip;
}