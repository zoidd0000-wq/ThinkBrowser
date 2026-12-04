#pragma once

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dwrite.h>
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>

template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(std::nullptr_t) {}
    ~ComPtr() { Reset(); }
    ComPtr(const ComPtr& o) : ptr_(o.ptr_) { if (ptr_) ptr_->AddRef(); }
    ComPtr(ComPtr&& o) noexcept : ptr_(o.ptr_) { o.ptr_ = nullptr; }
    ComPtr& operator=(const ComPtr& o) {
        if (this != &o) { Reset(); ptr_ = o.ptr_; if (ptr_) ptr_->AddRef(); }
        return *this;
    }
    ComPtr& operator=(ComPtr&& o) noexcept {
        if (this != &o) { Reset(); ptr_ = o.ptr_; o.ptr_ = nullptr; }
        return *this;
    }
    T* Get() const { return ptr_; }
    T* operator->() const { return ptr_; }
    T** GetAddressOf() { Reset(); return &ptr_; }
    explicit operator bool() const { return ptr_ != nullptr; }
    void Reset() { if (ptr_) { ptr_->Release(); ptr_ = nullptr; } }
private:
    T* ptr_ = nullptr;
};

constexpr uint32_t RGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(b) << 16) | (uint32_t(a) << 24);
}

constexpr uint32_t HexRGBA(uint32_t rgb, uint8_t a = 255) {
    return RGBA((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, a);
}

enum class TextAlign {
    Leading,
    Center,
    Trailing
};

enum class FontWeight {
    Regular = 400,
    Medium = 500,
    SemiBold = 600,
    Bold = 700
};

enum class FontKind : uint8_t {
    UI = 0,
    Mono = 1,
    Serif = 2,
    Icon = 3
};

struct alignas(16) GfxInstance {
    float rect[4];
    float clip[4];
    float uv[4];
    uint32_t col0;
    uint32_t col1;
    uint32_t borderCol;
    float radius;
    float borderWidth;
    float softness;
    float power;
    uint32_t type;
};

struct CachedGlyph {
    float x;
    float y;
    float w;
    float h;
    float u;
    float v;
    bool valid;
};

struct CachedSvg {
    float w;
    float h;
    float u;
    float v;
    bool valid;
};

struct CachedIcon {
    float u;
    float v;
    float w;
    float h;
    bool valid;
};

struct LayoutGlyph {
    ComPtr<IDWriteFontFace> fontFace;
    uint16_t glyphIndex;
    float xDip;
    float yDip;
    float emSizeDip;
};

struct CachedTextLayout {
    std::vector<LayoutGlyph> glyphs;
    float widthDip = 0.0f;
    float heightDip = 0.0f;
    uint64_t lastUsedFrame = 0;
};

class GfxContext {
public:
    bool Init(HWND hwnd, uint32_t widthPx, uint32_t heightPx, float dpiScale);
    void Shutdown();
    bool IsReady() const { return initialized_; }
    void Resize(uint32_t widthPx, uint32_t heightPx);
    void SetDpiScale(float dpiScale);
    float DpiScale() const { return dpiScale_; }
    float WidthDip() const { return widthPx_ / dpiScale_; }
    float HeightDip() const { return heightPx_ / dpiScale_; }

    void BeginFrame(uint32_t clearColor);
    void EndFrame(bool vsync);

    void DrawClouds(float time, float offsetY, float opacity);

    void PushClip(float x, float y, float w, float h);
    void PopClip();

    void DrawSquircle(float x, float y, float w, float h, float radius,
                      uint32_t fillTop, uint32_t fillBottom,
                      uint32_t borderCol = 0, float borderWidth = 0.0f,
                      float power = 4.2f, float softness = 1.0f,
                      float dashPeriod = 0.0f);

    void DrawSquircle(float x, float y, float w, float h, float radius,
                      uint32_t fillCol, uint32_t borderCol = 0,
                      float borderWidth = 0.0f, float power = 4.2f,
                      float dashPeriod = 0.0f);

    void DrawShadow(float x, float y, float w, float h, float radius,
                    float blur, uint32_t color, float power = 4.2f);

    void DrawCircle(float cx, float cy, float radius,
                    uint32_t fillCol, uint32_t borderCol = 0,
                    float borderWidth = 0.0f, float softness = 1.0f);

    void DrawLine(float x0, float y0, float x1, float y1,
                  float thickness, uint32_t color);

    void DrawSvg(const char* pathData, float viewBox,
                 float x, float y, float sizeDip,
                 float strokeWidthDip, uint32_t color);

    void DrawImage(uint64_t imageId, const uint8_t* rgba, int imgW, int imgH,
                   float x, float y, float w, float h,
                   float radius = 0.0f, uint32_t tint = 0xFFFFFFFF);

    void DrawText(const std::wstring& text, float x, float y, float w, float h,
                  float sizeDip, uint32_t color,
                  FontWeight weight = FontWeight::Regular,
                  TextAlign align = TextAlign::Leading,
                  FontKind kind = FontKind::UI);

    float MeasureTextWidth(const std::wstring& text, float sizeDip,
                           FontWeight weight = FontWeight::Regular,
                           FontKind kind = FontKind::UI);

    uint32_t LastDrawCalls() const { return lastDrawCalls_; }
    uint32_t LastInstanceCount() const { return lastInstanceCount_; }

    void AddLayoutGlyph(IDWriteFontFace* face, uint16_t index, float xDip, float yDip, float emSizeDip);

private:
    bool CreateRenderTarget();
    bool CreatePipeline();
    bool CreateCloudPipeline();
    bool EnsureCloudTargets();
    bool CreateAtlas();
    void LoadEmbeddedFont();
    void EnsureInstanceCapacity(size_t needed);
    const CachedGlyph& GetOrRasterizeGlyph(IDWriteFontFace* face, uint16_t glyphIndex,
                                           float emSizePx, int phaseX);
    const CachedSvg& GetOrRasterizeSvg(const char* pathData, float viewBox,
                                       float sizePx, float strokeWidthPx);
    const CachedIcon& GetOrUploadImage(uint64_t imageId, const uint8_t* rgba, int imgW, int imgH);
    bool AllocAtlasRect(int w, int h, int& outX, int& outY);
    void ResetAtlas();
    const CachedTextLayout& GetOrBuildLayout(const std::wstring& text, float maxW, float maxH,
                                             float sizeDip, FontWeight weight,
                                             TextAlign align, FontKind kind);
    void SnapClip(float& x0, float& y0, float& x1, float& y1) const;

    bool initialized_ = false;
    HWND hwnd_ = nullptr;
    uint32_t widthPx_ = 1;
    uint32_t heightPx_ = 1;
    float dpiScale_ = 1.0f;

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> ctx_;
    ComPtr<IDXGISwapChain1> swapChain_;
    ComPtr<ID3D11RenderTargetView> rtv_;

    ComPtr<ID3D11VertexShader> vs_;
    ComPtr<ID3D11PixelShader> ps_;
    ComPtr<ID3D11BlendState> blendState_;
    ComPtr<ID3D11RasterizerState> rastState_;
    ComPtr<ID3D11Buffer> cbScreen_;
    ComPtr<ID3D11Buffer> instanceBuf_;
    ComPtr<ID3D11ShaderResourceView> instanceSrv_;
    size_t instanceCap_ = 0;

    ComPtr<ID3D11VertexShader> cloudVs_;
    ComPtr<ID3D11PixelShader> cloudRaymarchPs_;
    ComPtr<ID3D11PixelShader> cloudCompositePs_;
    ComPtr<ID3D11Buffer> cbCloud_;
    ComPtr<ID3D11SamplerState> linearSampler_;
    ComPtr<ID3D11Texture2D> cloudTex_;
    ComPtr<ID3D11RenderTargetView> cloudRtv_;
    ComPtr<ID3D11ShaderResourceView> cloudSrv_;
    uint32_t cloudW_ = 0;
    uint32_t cloudH_ = 0;
    bool cloudActive_ = false;
    float cloudTime_ = 0.0f;
    float cloudOffsetY_ = 0.0f;
    float cloudOpacity_ = 0.0f;

    static constexpr int kAtlasSize = 2048;
    ComPtr<ID3D11Texture2D> atlasTex_;
    ComPtr<ID3D11ShaderResourceView> atlasSrv_;
    int atlasX_ = 1;
    int atlasY_ = 1;
    int atlasRowH_ = 0;

    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<IDWriteFontFileLoader> memFileLoader_;
    ComPtr<IDWriteFontCollectionLoader> memColLoader_;
    ComPtr<IDWriteFontCollection> customCollection_;
    std::vector<uint8_t> embeddedFontData_;
    std::wstring uiFontFamily_;
    std::wstring monoFontFamily_;
    std::wstring serifFontFamily_;
    std::wstring iconFontFamily_;

    std::vector<GfxInstance> instances_;
    struct ClipRect { float x0, y0, x1, y1; };
    std::vector<ClipRect> clipStack_;

    struct GlyphKey {
        uintptr_t facePtr;
        uint32_t glyphIndex;
        uint32_t sizeQ;
        uint8_t phase;
        bool operator==(const GlyphKey& o) const {
            return facePtr == o.facePtr && glyphIndex == o.glyphIndex &&
                   sizeQ == o.sizeQ && phase == o.phase;
        }
    };
    struct GlyphKeyHash {
        size_t operator()(const GlyphKey& k) const {
            uint64_t h = k.facePtr * 0x9e3779b97f4a7c15ULL;
            h ^= (uint64_t(k.glyphIndex) << 32) | (uint64_t(k.sizeQ) << 4) | k.phase;
            h ^= h >> 33;
            h *= 0xff51afd7ed558ccdULL;
            return size_t(h ^ (h >> 33));
        }
    };
    std::unordered_map<GlyphKey, CachedGlyph, GlyphKeyHash> glyphCache_;
    std::vector<ComPtr<IDWriteFontFace>> atlasFaceRefs_;

    struct SvgKey {
        uintptr_t pathPtr;
        uint32_t viewBoxQ;
        uint32_t sizeQ;
        uint32_t strokeQ;
        bool operator==(const SvgKey& o) const {
            return pathPtr == o.pathPtr && viewBoxQ == o.viewBoxQ &&
                   sizeQ == o.sizeQ && strokeQ == o.strokeQ;
        }
    };
    struct SvgKeyHash {
        size_t operator()(const SvgKey& k) const {
            uint64_t h = k.pathPtr * 0x9e3779b97f4a7c15ULL;
            h ^= (uint64_t(k.sizeQ) << 20) ^ (uint64_t(k.strokeQ) << 8) ^ k.viewBoxQ;
            return size_t(h ^ (h >> 33));
        }
    };
    std::unordered_map<SvgKey, CachedSvg, SvgKeyHash> svgCache_;
    std::unordered_map<uint64_t, CachedIcon> imageCache_;

    struct LayoutKey {
        std::wstring text;
        uint32_t sizeQ;
        uint32_t maxWQ;
        uint16_t weight;
        uint8_t align;
        uint8_t kind;
        bool operator==(const LayoutKey& o) const {
            return sizeQ == o.sizeQ && maxWQ == o.maxWQ && weight == o.weight &&
                   align == o.align && kind == o.kind && text == o.text;
        }
    };
    struct LayoutKeyHash {
        size_t operator()(const LayoutKey& k) const {
            size_t h = std::hash<std::wstring>{}(k.text);
            h ^= k.sizeQ * 2654435761U + k.maxWQ * 1597334677U + (k.weight << 4) + (k.align << 2) + k.kind;
            return h;
        }
    };
    std::unordered_map<LayoutKey, CachedTextLayout, LayoutKeyHash> layoutCache_;
    CachedTextLayout* activeBuildLayout_ = nullptr;

    uint64_t frameIndex_ = 0;
    uint32_t lastDrawCalls_ = 0;
    uint32_t lastInstanceCount_ = 0;
};