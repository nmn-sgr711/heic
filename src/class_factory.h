#pragma once

#include <unknwn.h>
#include <atomic>

class HeicClassFactory final : public IClassFactory {
public:
    HeicClassFactory();

    // IUnknown
    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    IFACEMETHODIMP_(ULONG) AddRef() override;
    IFACEMETHODIMP_(ULONG) Release() override;

    // IClassFactory
    IFACEMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppvObject) override;
    IFACEMETHODIMP LockServer(BOOL fLock) override;

private:
    ~HeicClassFactory();

    std::atomic<long> ref_count_{1};
};
