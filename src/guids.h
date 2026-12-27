#pragma once

#include <windows.h>
#include <atomic>

// Unique CLSID for this WIC HEIC/HEIF decoder.
// {8F4B9A2E-6C3D-4E1B-9A75-2D8F0C4E7B31}
inline constexpr GUID kClsidHeicWicDecoder = {
    0x8f4b9a2e, 0x6c3d, 0x4e1b,
    { 0x9a, 0x75, 0x2d, 0x8f, 0x0c, 0x4e, 0x7b, 0x31 }
};
inline constexpr wchar_t kClsidHeicWicDecoderStr[] =
    L"{8F4B9A2E-6C3D-4E1B-9A75-2D8F0C4E7B31}";

// Vendor GUID for WIC decoder metadata.
// {5A2C8E14-9D37-4B62-8F10-3E7A9C1D4B52}
inline constexpr wchar_t kVendorHeicWicCodecStr[] =
    L"{5A2C8E14-9D37-4B62-8F10-3E7A9C1D4B52}";

// Standard Microsoft GUID_ContainerFormatHeif from wincodec.h.
// {E1E62521-6787-405B-A339-500715B5763F}
inline constexpr GUID kContainerFormatHeif = {
    0xe1e62521, 0x6787, 0x405b,
    { 0xa3, 0x39, 0x50, 0x07, 0x15, 0xb5, 0x76, 0x3f }
};
inline constexpr wchar_t kContainerFormatHeifStr[] =
    L"{E1E62521-6787-405B-A339-500715B5763F}";

// CATID_WICBitmapDecoders from wincodec.h.
// {7ED96837-96F0-4812-B211-F13C24117ED3}
inline constexpr wchar_t kCatidWicBitmapDecodersStr[] =
    L"{7ED96837-96F0-4812-B211-F13C24117ED3}";

// GUID_WICPixelFormat32bppBGRA from wincodec.h.
// {6FDDC324-4E03-4BFE-B185-3D77768DC90F}
inline constexpr wchar_t kPixelFormat32bppBgraStr[] =
    L"{6FDDC324-4E03-4BFE-B185-3D77768DC90F}";

// Windows Shell thumbnail handler interface and built-in WIC photo provider.
inline constexpr wchar_t kIThumbnailProviderIidStr[] =
    L"{E357FCCD-A995-4576-B01F-234630154E96}";
inline constexpr wchar_t kPhotoThumbnailProviderClsidStr[] =
    L"{C7657C4A-9F68-40FA-A4DF-96BC08EB3551}";

extern HMODULE g_module;
extern std::atomic<long> g_dll_ref_count;

inline void DllAddRef() noexcept {
    g_dll_ref_count.fetch_add(1, std::memory_order_relaxed);
}

inline void DllRelease() noexcept {
    g_dll_ref_count.fetch_sub(1, std::memory_order_acq_rel);
}
