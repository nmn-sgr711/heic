#include "heic_decoder.h"
#include "guids.h"
#include "heic_frame.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <new>

namespace {

constexpr size_t kMaxStreamBytes = 256u * 1024u * 1024u; // 256 MiB safety cap

HRESULT ReadStreamToVector(IStream* stream, std::vector<uint8_t>& out) {
    if (stream == nullptr) {
        return E_INVALIDARG;
    }

    LARGE_INTEGER zero{};
    HRESULT hr = stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    if (FAILED(hr)) {
        return hr;
    }

    STATSTG stat{};
    if (SUCCEEDED(stream->Stat(&stat, STATFLAG_NONAME)) && stat.cbSize.QuadPart > 0) {
        const uint64_t hinted = stat.cbSize.QuadPart;
        if (hinted > kMaxStreamBytes) {
            return WINCODEC_ERR_IMAGESIZEOUTOFRANGE;
        }
        out.reserve(static_cast<size_t>(hinted));
    }

    std::array<uint8_t, 65536> chunk{};
    for (;;) {
        ULONG bytes_read = 0;
        hr = stream->Read(chunk.data(), static_cast<ULONG>(chunk.size()), &bytes_read);
        if (FAILED(hr)) {
            return hr;
        }
        if (bytes_read == 0) {
            break;
        }
        if (out.size() + bytes_read > kMaxStreamBytes) {
            return WINCODEC_ERR_IMAGESIZEOUTOFRANGE;
        }
        out.insert(out.end(), chunk.data(), chunk.data() + bytes_read);
    }

    return out.empty() ? WINCODEC_ERR_STREAMREAD : S_OK;
}

} // namespace

HeicBitmapDecoder::HeicBitmapDecoder() {
    EnsureLibheifInitialized();
    DllAddRef();
}

HeicBitmapDecoder::~HeicBitmapDecoder() {
    DllRelease();
}

IFACEMETHODIMP HeicBitmapDecoder::QueryInterface(REFIID riid, void** ppv) {
    if (ppv == nullptr) {
        return E_POINTER;
    }
    *ppv = nullptr;

    if (riid == __uuidof(IUnknown) || riid == __uuidof(IWICBitmapDecoder)) {
        *ppv = static_cast<IWICBitmapDecoder*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

IFACEMETHODIMP_(ULONG) HeicBitmapDecoder::AddRef() {
    return static_cast<ULONG>(ref_count_.fetch_add(1, std::memory_order_relaxed) + 1);
}

IFACEMETHODIMP_(ULONG) HeicBitmapDecoder::Release() {
    const long remaining = ref_count_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0) {
        delete this;
    }
    return static_cast<ULONG>(remaining);
}

IFACEMETHODIMP HeicBitmapDecoder::QueryCapability(IStream* pIStream, DWORD* pdwCapability) {
    if (pIStream == nullptr || pdwCapability == nullptr) {
        return E_INVALIDARG;
    }
    *pdwCapability = 0;

    LARGE_INTEGER zero{};
    ULARGE_INTEGER original_pos{};
    HRESULT hr = pIStream->Seek(zero, STREAM_SEEK_CUR, &original_pos);
    if (FAILED(hr)) {
        return hr;
    }

    std::array<uint8_t, 64> header{};
    ULONG bytes_read = 0;
    hr = pIStream->Read(header.data(), static_cast<ULONG>(header.size()), &bytes_read);

    // Always restore stream position per IWICBitmapDecoder::QueryCapability contract.
    LARGE_INTEGER restore_pos{};
    restore_pos.QuadPart = static_cast<LONGLONG>(original_pos.QuadPart);
    pIStream->Seek(restore_pos, STREAM_SEEK_SET, nullptr);

    if (FAILED(hr) || bytes_read < 12) {
        return FAILED(hr) ? hr : WINCODEC_ERR_UNKNOWNIMAGEFORMAT;
    }

    const heif_filetype_result type =
        heif_check_filetype(header.data(), static_cast<int>(bytes_read));

    if (type == heif_filetype_yes_supported) {
        *pdwCapability = WICBitmapDecoderCapabilityCanDecodeAllImages;
        return S_OK;
    }
    if (type == heif_filetype_maybe) {
        *pdwCapability = WICBitmapDecoderCapabilityCanDecodeSomeImages;
        return S_OK;
    }
    return WINCODEC_ERR_UNKNOWNIMAGEFORMAT;
}

IFACEMETHODIMP HeicBitmapDecoder::Initialize(
    IStream* pIStream,
    WICDecodeOptions /*cacheOptions*/) {
    if (pIStream == nullptr) {
        return E_INVALIDARG;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (context_) {
        return WINCODEC_ERR_WRONGSTATE;
    }

    auto shared = std::make_shared<SharedHeifContext>();
    try {
        const HRESULT hr = ReadStreamToVector(pIStream, shared->encoded_bytes);
        if (FAILED(hr)) {
            return hr;
        }
    } catch (const std::bad_alloc&) {
        return E_OUTOFMEMORY;
    }

    shared->ctx = heif_context_alloc();
    if (shared->ctx == nullptr) {
        return E_OUTOFMEMORY;
    }

    const heif_error err = heif_context_read_from_memory_without_copy(
        shared->ctx,
        shared->encoded_bytes.data(),
        shared->encoded_bytes.size(),
        nullptr);
    if (err.code != heif_error_Ok) {
        return WINCODEC_ERR_BADHEADER;
    }

    const int top_level_count = heif_context_get_number_of_top_level_images(shared->ctx);
    std::vector<heif_item_id> ids;
    if (top_level_count > 0) {
        ids.resize(static_cast<size_t>(top_level_count));
        const int fetched = heif_context_get_list_of_top_level_image_IDs(
            shared->ctx, ids.data(), top_level_count);
        ids.resize(static_cast<size_t>(std::max(0, fetched)));
    }

    // Ensure the primary image is always placed at frame index 0.
    heif_item_id primary_id = 0;
    const heif_error primary_err = heif_context_get_primary_image_ID(shared->ctx, &primary_id);
    if (primary_err.code == heif_error_Ok) {
        const auto it = std::find(ids.begin(), ids.end(), primary_id);
        if (it != ids.end()) {
            std::iter_swap(ids.begin(), it);
        } else {
            ids.insert(ids.begin(), primary_id);
        }
    }

    if (ids.empty()) {
        return WINCODEC_ERR_BADIMAGE;
    }

    context_ = std::move(shared);
    image_ids_ = std::move(ids);
    return S_OK;
}

IFACEMETHODIMP HeicBitmapDecoder::GetContainerFormat(GUID* pguidContainerFormat) {
    if (pguidContainerFormat == nullptr) {
        return E_INVALIDARG;
    }
    *pguidContainerFormat = kContainerFormatHeif;
    return S_OK;
}

IFACEMETHODIMP HeicBitmapDecoder::GetDecoderInfo(IWICBitmapDecoderInfo** ppIDecoderInfo) {
    if (ppIDecoderInfo == nullptr) {
        return E_INVALIDARG;
    }
    *ppIDecoderInfo = nullptr;

    IWICImagingFactory* factory = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory));
    if (FAILED(hr)) {
        return hr;
    }

    IWICComponentInfo* comp_info = nullptr;
    hr = factory->CreateComponentInfo(kClsidHeicWicDecoder, &comp_info);
    factory->Release();
    if (FAILED(hr)) {
        return hr;
    }

    hr = comp_info->QueryInterface(IID_PPV_ARGS(ppIDecoderInfo));
    comp_info->Release();
    return hr;
}

IFACEMETHODIMP HeicBitmapDecoder::CopyPalette(IWICPalette* /*pIPalette*/) {
    return WINCODEC_ERR_PALETTEUNAVAILABLE;
}

IFACEMETHODIMP HeicBitmapDecoder::GetMetadataQueryReader(
    IWICMetadataQueryReader** /*ppIMetadataQueryReader*/) {
    return WINCODEC_ERR_UNSUPPORTEDOPERATION;
}

IFACEMETHODIMP HeicBitmapDecoder::GetPreview(IWICBitmapSource** /*ppIBitmapSource*/) {
    return WINCODEC_ERR_UNSUPPORTEDOPERATION;
}

IFACEMETHODIMP HeicBitmapDecoder::GetColorContexts(
    UINT /*cCount*/,
    IWICColorContext** /*ppIColorContexts*/,
    UINT* pcActualCount) {
    if (pcActualCount == nullptr) {
        return E_INVALIDARG;
    }
    *pcActualCount = 0;
    return S_OK;
}

IFACEMETHODIMP HeicBitmapDecoder::GetThumbnail(IWICBitmapSource** /*ppIThumbnail*/) {
    return WINCODEC_ERR_CODECNOTHUMBNAIL;
}

IFACEMETHODIMP HeicBitmapDecoder::GetFrameCount(UINT* pCount) {
    if (pCount == nullptr) {
        return E_INVALIDARG;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (!context_) {
        *pCount = 0;
        return WINCODEC_ERR_WRONGSTATE;
    }
    *pCount = static_cast<UINT>(image_ids_.size());
    return S_OK;
}

IFACEMETHODIMP HeicBitmapDecoder::GetFrame(
    UINT index,
    IWICBitmapFrameDecode** ppIBitmapFrame) {
    if (ppIBitmapFrame == nullptr) {
        return E_INVALIDARG;
    }
    *ppIBitmapFrame = nullptr;

    std::shared_ptr<SharedHeifContext> shared;
    heif_item_id item_id = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!context_) {
            return WINCODEC_ERR_WRONGSTATE;
        }
        if (index >= image_ids_.size()) {
            return WINCODEC_ERR_FRAMEMISSING;
        }
        shared = context_;
        item_id = image_ids_[index];
    }

    auto* frame = new (std::nothrow) HeicBitmapFrameDecode(std::move(shared), item_id);
    if (frame == nullptr) {
        return E_OUTOFMEMORY;
    }

    const HRESULT hr = frame->Initialize();
    if (FAILED(hr)) {
        frame->Release();
        return hr;
    }

    *ppIBitmapFrame = frame;
    return S_OK;
}
