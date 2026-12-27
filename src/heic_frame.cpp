#include "heic_frame.h"
#include "guids.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <new>

HeicBitmapFrameDecode::HeicBitmapFrameDecode(
    std::shared_ptr<SharedHeifContext> context,
    heif_item_id item_id)
    : context_(std::move(context)), item_id_(item_id) {
    DllAddRef();
}

HeicBitmapFrameDecode::~HeicBitmapFrameDecode() {
    DllRelease();
}

HRESULT HeicBitmapFrameDecode::Initialize() {
    if (!context_) {
        return E_POINTER;
    }

    std::lock_guard<std::mutex> ctx_lock(context_->mutex);
    if (context_->ctx == nullptr) {
        return WINCODEC_ERR_WRONGSTATE;
    }

    heif_image_handle* handle = nullptr;
    const heif_error err = heif_context_get_image_handle(context_->ctx, item_id_, &handle);
    if (err.code != heif_error_Ok || handle == nullptr) {
        return WINCODEC_ERR_BADIMAGE;
    }

    const int raw_w = heif_image_handle_get_width(handle);
    const int raw_h = heif_image_handle_get_height(handle);
    exif_orientation_ = GetEffectiveExifOrientation(context_->ctx, handle);
    heif_image_handle_release(handle);

    if (raw_w <= 0 || raw_h <= 0) {
        return WINCODEC_ERR_BADIMAGE;
    }

    const bool swap_dims = OrientationSwapsDimensions(exif_orientation_);
    width_ = static_cast<uint32_t>(swap_dims ? raw_h : raw_w);
    height_ = static_cast<uint32_t>(swap_dims ? raw_w : raw_h);
    return S_OK;
}

IFACEMETHODIMP HeicBitmapFrameDecode::QueryInterface(REFIID riid, void** ppv) {
    if (ppv == nullptr) {
        return E_POINTER;
    }
    *ppv = nullptr;

    if (riid == __uuidof(IUnknown) ||
        riid == __uuidof(IWICBitmapSource) ||
        riid == __uuidof(IWICBitmapFrameDecode)) {
        *ppv = static_cast<IWICBitmapFrameDecode*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

IFACEMETHODIMP_(ULONG) HeicBitmapFrameDecode::AddRef() {
    return static_cast<ULONG>(ref_count_.fetch_add(1, std::memory_order_relaxed) + 1);
}

IFACEMETHODIMP_(ULONG) HeicBitmapFrameDecode::Release() {
    const long remaining = ref_count_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0) {
        delete this;
    }
    return static_cast<ULONG>(remaining);
}

IFACEMETHODIMP HeicBitmapFrameDecode::GetSize(UINT* puiWidth, UINT* puiHeight) {
    if (puiWidth == nullptr || puiHeight == nullptr) {
        return E_INVALIDARG;
    }
    *puiWidth = width_;
    *puiHeight = height_;
    return S_OK;
}

IFACEMETHODIMP HeicBitmapFrameDecode::GetPixelFormat(WICPixelFormatGUID* pPixelFormat) {
    if (pPixelFormat == nullptr) {
        return E_INVALIDARG;
    }
    *pPixelFormat = GUID_WICPixelFormat32bppBGRA;
    return S_OK;
}

IFACEMETHODIMP HeicBitmapFrameDecode::GetResolution(double* pDpiX, double* pDpiY) {
    if (pDpiX == nullptr || pDpiY == nullptr) {
        return E_INVALIDARG;
    }
    *pDpiX = 96.0;
    *pDpiY = 96.0;
    return S_OK;
}

IFACEMETHODIMP HeicBitmapFrameDecode::CopyPalette(IWICPalette* /*pIPalette*/) {
    return WINCODEC_ERR_PALETTEUNAVAILABLE;
}

HRESULT HeicBitmapFrameDecode::EnsureDecodedLocked() {
    if (decoded_) {
        return S_OK;
    }

    std::lock_guard<std::mutex> ctx_lock(context_->mutex);
    if (context_->ctx == nullptr) {
        return WINCODEC_ERR_WRONGSTATE;
    }

    heif_image_handle* handle = nullptr;
    heif_error err = heif_context_get_image_handle(context_->ctx, item_id_, &handle);
    if (err.code != heif_error_Ok || handle == nullptr) {
        return WINCODEC_ERR_BADIMAGE;
    }

    heif_decoding_options* opts = heif_decoding_options_alloc();
    if (opts != nullptr) {
        // Keep libheif's container transforms (clap, irot, imir) enabled.
        opts->ignore_transformations = 0;
    }

    heif_image* image = nullptr;
    err = heif_decode_image(
        handle,
        &image,
        heif_colorspace_RGB,
        heif_chroma_interleaved_RGBA,
        opts);

    if (opts != nullptr) {
        heif_decoding_options_free(opts);
    }
    heif_image_handle_release(handle);

    if (err.code != heif_error_Ok || image == nullptr) {
        return WINCODEC_ERR_BADIMAGE;
    }

    const int img_w = heif_image_get_width(image, heif_channel_interleaved);
    const int img_h = heif_image_get_height(image, heif_channel_interleaved);
    int src_stride = 0;
    const uint8_t* src_plane = heif_image_get_plane_readonly(
        image, heif_channel_interleaved, &src_stride);

    if (src_plane == nullptr || img_w <= 0 || img_h <= 0 || src_stride < img_w * 4) {
        heif_image_release(image);
        return WINCODEC_ERR_BADIMAGE;
    }

    try {
        pixels_ = RgbaToBgraWithOrientation(
            src_plane,
            static_cast<uint32_t>(img_w),
            static_cast<uint32_t>(img_h),
            static_cast<uint32_t>(src_stride),
            exif_orientation_);
    } catch (const std::bad_alloc&) {
        heif_image_release(image);
        return E_OUTOFMEMORY;
    }

    heif_image_release(image);

    if (pixels_.width == 0 || pixels_.height == 0 || pixels_.bgra.empty()) {
        return WINCODEC_ERR_BADIMAGE;
    }

    // Keep cached dimensions strictly synchronized with the decoded buffer.
    width_ = pixels_.width;
    height_ = pixels_.height;
    decoded_ = true;
    return S_OK;
}

IFACEMETHODIMP HeicBitmapFrameDecode::CopyPixels(
    const WICRect* prc,
    UINT cbStride,
    UINT cbBufferSize,
    BYTE* pbBuffer) {
    if (pbBuffer == nullptr) {
        return E_INVALIDARG;
    }

    WICRect rect{ 0, 0, static_cast<INT>(width_), static_cast<INT>(height_) };
    if (prc != nullptr) {
        if (prc->X < 0 || prc->Y < 0 || prc->Width < 0 || prc->Height < 0) {
            return E_INVALIDARG;
        }
        const int64_t end_x = static_cast<int64_t>(prc->X) + static_cast<int64_t>(prc->Width);
        const int64_t end_y = static_cast<int64_t>(prc->Y) + static_cast<int64_t>(prc->Height);
        if (end_x > static_cast<int64_t>(width_) || end_y > static_cast<int64_t>(height_)) {
            return E_INVALIDARG;
        }
        rect = *prc;
    }

    if (rect.Width == 0 || rect.Height == 0) {
        return S_OK;
    }

    const uint64_t row_bytes = static_cast<uint64_t>(rect.Width) * 4;
    if (cbStride < row_bytes) {
        return E_INVALIDARG;
    }

    const uint64_t required_size =
        static_cast<uint64_t>(rect.Height - 1) * static_cast<uint64_t>(cbStride) + row_bytes;
    if (cbBufferSize < required_size) {
        return WINCODEC_ERR_INSUFFICIENTBUFFER;
    }

    std::lock_guard<std::mutex> lock(decode_mutex_);
    const HRESULT hr = EnsureDecodedLocked();
    if (FAILED(hr)) {
        return hr;
    }

    if (static_cast<uint64_t>(rect.X) + static_cast<uint64_t>(rect.Width) > pixels_.width ||
        static_cast<uint64_t>(rect.Y) + static_cast<uint64_t>(rect.Height) > pixels_.height) {
        return E_INVALIDARG;
    }

    const size_t src_stride = static_cast<size_t>(pixels_.width) * 4;
    const uint8_t* src_start =
        pixels_.bgra.data() +
        static_cast<size_t>(rect.Y) * src_stride +
        static_cast<size_t>(rect.X) * 4;

    for (INT row = 0; row < rect.Height; ++row) {
        std::memcpy(
            pbBuffer + static_cast<size_t>(row) * cbStride,
            src_start + static_cast<size_t>(row) * src_stride,
            static_cast<size_t>(row_bytes));
    }

    return S_OK;
}

IFACEMETHODIMP HeicBitmapFrameDecode::GetMetadataQueryReader(
    IWICMetadataQueryReader** /*ppIMetadataQueryReader*/) {
    return WINCODEC_ERR_UNSUPPORTEDOPERATION;
}

IFACEMETHODIMP HeicBitmapFrameDecode::GetColorContexts(
    UINT /*cCount*/,
    IWICColorContext** ppIColorContexts,
    UINT* pcActualCount) {
    if (pcActualCount == nullptr) {
        return E_INVALIDARG;
    }
    *pcActualCount = 0;
    if (ppIColorContexts != nullptr) {
        return S_OK;
    }
    return S_OK;
}

IFACEMETHODIMP HeicBitmapFrameDecode::GetThumbnail(IWICBitmapSource** /*ppIThumbnail*/) {
    return WINCODEC_ERR_CODECNOTHUMBNAIL;
}
