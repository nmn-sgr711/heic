#include "class_factory.h"
#include "guids.h"
#include "heic_decoder.h"

#include <new>

HeicClassFactory::HeicClassFactory() {
    DllAddRef();
}

HeicClassFactory::~HeicClassFactory() {
    DllRelease();
}

IFACEMETHODIMP HeicClassFactory::QueryInterface(REFIID riid, void** ppv) {
    if (ppv == nullptr) {
        return E_POINTER;
    }
    *ppv = nullptr;

    if (riid == __uuidof(IUnknown) || riid == __uuidof(IClassFactory)) {
        *ppv = static_cast<IClassFactory*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

IFACEMETHODIMP_(ULONG) HeicClassFactory::AddRef() {
    return static_cast<ULONG>(ref_count_.fetch_add(1, std::memory_order_relaxed) + 1);
}

IFACEMETHODIMP_(ULONG) HeicClassFactory::Release() {
    const long remaining = ref_count_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0) {
        delete this;
    }
    return static_cast<ULONG>(remaining);
}

IFACEMETHODIMP HeicClassFactory::CreateInstance(
    IUnknown* pUnkOuter,
    REFIID riid,
    void** ppvObject) {
    if (ppvObject == nullptr) {
        return E_POINTER;
    }
    *ppvObject = nullptr;

    if (pUnkOuter != nullptr) {
        return CLASS_E_NOAGGREGATION;
    }

    auto* decoder = new (std::nothrow) HeicBitmapDecoder();
    if (decoder == nullptr) {
        return E_OUTOFMEMORY;
    }

    const HRESULT hr = decoder->QueryInterface(riid, ppvObject);
    decoder->Release();
    return hr;
}

IFACEMETHODIMP HeicClassFactory::LockServer(BOOL fLock) {
    if (fLock) {
        DllAddRef();
    } else {
        DllRelease();
    }
    return S_OK;
}
