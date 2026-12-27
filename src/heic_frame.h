#pragma once

#include "exif_orientation.h"
#include "heic_shared.h"

#include <wincodec.h>
#include <atomic>
#include <memory>
#include <mutex>

class HeicBitmapFrameDecode final : public IWICBitmapFrameDecode {
public:
    HeicBitmapFrameDecode(std::shared_ptr<SharedHeifContext> context, heif_item_id item_id);

    HRESULT Initialize();

    // IUnknown
    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    IFACEMETHODIMP_(ULONG) AddRef() override;
    IFACEMETHODIMP_(ULONG) Release() override;

    // IWICBitmapSource
    IFACEMETHODIMP GetSize(UINT* puiWidth, UINT* puiHeight) override;
    IFACEMETHODIMP GetPixelFormat(WICPixelFormatGUID* pPixelFormat) override;
    IFACEMETHODIMP GetResolution(double* pDpiX, double* pDpiY) override;
    IFACEMETHODIMP CopyPalette(IWICPalette* pIPalette) override;
    IFACEMETHODIMP CopyPixels(
        const WICRect* prc,
        UINT cbStride,
        UINT cbBufferSize,
        BYTE* pbBuffer) override;

    // IWICBitmapFrameDecode
    IFACEMETHODIMP GetMetadataQueryReader(IWICMetadataQueryReader** ppIMetadataQueryReader) override;
    IFACEMETHODIMP GetColorContexts(
        UINT cCount,
        IWICColorContext** ppIColorContexts,
        UINT* pcActualCount) override;
    IFACEMETHODIMP GetThumbnail(IWICBitmapSource** ppIThumbnail) override;

private:
    ~HeicBitmapFrameDecode();

    HRESULT EnsureDecodedLocked();

    std::atomic<long> ref_count_{1};
    std::shared_ptr<SharedHeifContext> context_;
    heif_item_id item_id_ = 0;

    uint32_t width_ = 0;
    uint32_t height_ = 0;
    uint16_t exif_orientation_ = 1;

    std::mutex decode_mutex_;
    bool decoded_ = false;
    ImageBuffer pixels_;
};
