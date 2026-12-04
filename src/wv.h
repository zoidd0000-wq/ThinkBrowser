#pragma once
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <functional>
#include <tuple>
#include <string>

#ifndef _COM_Outptr_
#define _COM_Outptr_
#endif
#ifndef DECLSPEC_XFGVIRT
#define DECLSPEC_XFGVIRT(a, b)
#endif
#include "WebView2.h"

#define IIDS(X) \
    X(ICoreWebView2, 0x76eceacb, 0x0462, 0x4d94, 0xac, 0x83, 0x42, 0x3a, 0x67, 0x93, 0x77, 0x5e) \
    X(ICoreWebView2_3, 0xA0D6DF20, 0x3B92, 0x416D, 0xAA, 0x0C, 0x43, 0x7A, 0x9C, 0x72, 0x78, 0x57) \
    X(ICoreWebView2_8, 0xE9632730, 0x6E1E, 0x43AB, 0xB7, 0xB8, 0x7B, 0x2C, 0x9E, 0x62, 0xE0, 0x94) \
    X(ICoreWebView2_15, 0x517B2D1D, 0x7DAE, 0x4A66, 0xA4, 0xF4, 0x10, 0x35, 0x2F, 0xFB, 0x95, 0x18) \
    X(ICoreWebView2_19, 0x6921f954, 0x79b0, 0x437f, 0xa9, 0x97, 0xc8, 0x58, 0x11, 0x89, 0x7c, 0x68) \
    X(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, 0x4e8a3389, 0xc9d8, 0x4bd2, 0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d) \
    X(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, 0x6c4819f3, 0xc9b7, 0x4260, 0x81, 0x27, 0xc9, 0xf5, 0xbd, 0xe7, 0xf6, 0x8c) \
    X(ICoreWebView2NavigationStartingEventHandler, 0x9adbe429, 0xf36d, 0x432b, 0x9d, 0xdc, 0xf8, 0x88, 0x1f, 0xbd, 0x76, 0xe3) \
    X(ICoreWebView2NavigationCompletedEventHandler, 0xd33a35bf, 0x1c49, 0x4f98, 0x93, 0xab, 0x00, 0x6e, 0x05, 0x33, 0xfe, 0x1c) \
    X(ICoreWebView2SourceChangedEventHandler, 0x3c067f9f, 0x5388, 0x4772, 0x8b, 0x48, 0x79, 0xf7, 0xef, 0x1a, 0xb3, 0x7c) \
    X(ICoreWebView2DocumentTitleChangedEventHandler, 0xf5f2b923, 0x953e, 0x4042, 0x9f, 0x95, 0xf3, 0xa1, 0x18, 0xe1, 0xaf, 0xd4) \
    X(ICoreWebView2NewWindowRequestedEventHandler, 0xd4c185fe, 0xc81c, 0x4989, 0x97, 0xaf, 0x2d, 0x3f, 0xa7, 0xab, 0x56, 0x51) \
    X(ICoreWebView2FaviconChangedEventHandler, 0x2913da94, 0x833d, 0x4de0, 0x8d, 0xca, 0x90, 0x0f, 0xc5, 0x24, 0xa1, 0xa4) \
    X(ICoreWebView2GetFaviconCompletedHandler, 0xa2508329, 0x7da8, 0x49d7, 0x8c, 0x05, 0xfa, 0x12, 0x5e, 0x4a, 0xee, 0x8d) \
    X(ICoreWebView2HistoryChangedEventHandler, 0xc79a420c, 0xefd9, 0x4058, 0x92, 0x95, 0x3e, 0x8b, 0x4b, 0xca, 0xb6, 0x45) \
    X(ICoreWebView2ContainsFullScreenElementChangedEventHandler, 0xe45d98b1, 0xafef, 0x45be, 0x8b, 0xaf, 0x6c, 0x77, 0x28, 0x86, 0x7f, 0x73) \
    X(ICoreWebView2AcceleratorKeyPressedEventHandler, 0xb29c7e28, 0xfa79, 0x41a8, 0x8e, 0x44, 0x65, 0x81, 0x1c, 0x76, 0xdc, 0xb2) \
    X(ICoreWebView2IsDocumentPlayingAudioChangedEventHandler, 0x5def109a, 0x2f4b, 0x49fa, 0xb7, 0xf6, 0x11, 0xc3, 0x9e, 0x51, 0x33, 0x28) \
    X(ICoreWebView2FocusChangedEventHandler, 0x05ea24bd, 0x6452, 0x4926, 0x90, 0x14, 0x4b, 0x82, 0xb4, 0x98, 0x13, 0x5d) \
    X(ICoreWebView2TrySuspendCompletedHandler, 0x00f206a7, 0x9d17, 0x4605, 0x91, 0xf6, 0x4e, 0x8e, 0x4d, 0xe1, 0x92, 0xe3) \
    X(ICoreWebView2WindowCloseRequestedEventHandler, 0x5c19e9e0, 0x092f, 0x486b, 0xaf, 0xfa, 0xca, 0x82, 0x31, 0x91, 0x30, 0x39)

template <class T> const IID& iid();
#define X(n, a, b, c, ...) template <> inline const IID& iid<n>() { static const IID v = { a, b, c, { __VA_ARGS__ } }; return v; }
IIDS(X)
#undef X

template <class T> T* qi(IUnknown* u) {
    T* r = nullptr;
    if (u) u->QueryInterface(iid<T>(), (void**)&r);
    return r;
}

template <class T> void rel(T*& p) { if (p) { p->Release(); p = nullptr; } }

template <class R, class C, class... A> std::tuple<A...> argsOf(R (C::*)(A...));

template <class I, class T> struct Impl;
template <class I, class... A> struct Impl<I, std::tuple<A...>> : I {
    std::function<HRESULT(A...)> fn;
    LONG rc = 1;
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&rc); }
    ULONG STDMETHODCALLTYPE Release() override {
        LONG r = InterlockedDecrement(&rc);
        if (!r) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** o) override {
        if (IsEqualIID(id, IID_IUnknown) || IsEqualIID(id, iid<I>())) {
            *o = static_cast<I*>(this);
            AddRef();
            return S_OK;
        }
        *o = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE Invoke(A... a) override { return fn(a...); }
};

template <class I, class F> I* mk(F f) {
    auto* h = new Impl<I, decltype(argsOf(&I::Invoke))>();
    h->fn = std::move(f);
    return h;
}

#define SUB(obj, ev, I, ...) \
    do { I* h_ = mk<I>(__VA_ARGS__); EventRegistrationToken tk_; (obj)->add_##ev(h_, &tk_); h_->Release(); } while (0)

using EnvFn = HRESULT (STDAPICALLTYPE*)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);