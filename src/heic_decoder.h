#pragma once

#include "heic_shared.h"

#include <wincodec.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

class HeicBitmapDecoder final : public IWICBitmapDecoder {
public:
    HeicBitmapDecoder();

    // IUnknown
    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    IFACEMETHODIMP_(ULONG) AddRef() override;
    IFACEMETHODIMP_(ULONG) Release() override;

    // IWICBitmapDecoder
    IFACEMETHODIMP QueryCapability(IStream* pIStream, DWORD* pdwCapability) override;
    IFACEMETHODIMP Initialize(IStream* pIStream, WICDecodeOptions cacheOptions) override;
    IFACEMETHODIMP GetContainerFormat(GUID* pguidContainerFormat) override;
    IFACEMETHODIMP GetDecoderInfo(IWICBitmapDecoderInfo** ppIDecoderInfo) override;
    IFACEMETHODIMP CopyPalette(IWICPalette* pIPalette) override;
    IFACEMETHODIMP GetMetadataQueryReader(IWICMetadataQueryReader** ppIMetadataQueryReader) override;
    IFACEMETHODIMP GetPreview(IWICBitmapSource** ppIBitmapSource) override;
    IFACEMETHODIMP GetColorContexts(
        UINT cCount,
        IWICColorContext** ppIColorContexts,
        UINT* pcActualCount) override;
    IFACEMETHODIMP GetThumbnail(IWICBitmapSource** ppIThumbnail) override;
    IFACEMETHODIMP GetFrameCount(UINT* pCount) override;
    IFACEMETHODIMP GetFrame(UINT index, IWICBitmapFrameDecode** ppIBitmapFrame) override;

private:
    ~HeicBitmapDecoder();

    std::atomic<long> ref_count_{1};
    std::mutex mutex_;
    std::shared_ptr<SharedHeifContext> context_;
    std::vector<heif_item_id> image_ids_;
};
