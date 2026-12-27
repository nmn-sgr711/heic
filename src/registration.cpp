#include "guids.h"

#include <shlobj.h>
#include <shlwapi.h>

#include <array>
#include <cstdint>
#include <cwchar>
#include <string>

namespace {

HRESULT SetRegString(HKEY root, const wchar_t* subkey, const wchar_t* name, const wchar_t* value) {
    HKEY key = nullptr;
    LSTATUS status = RegCreateKeyExW(
        root, subkey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        return HRESULT_FROM_WIN32(status);
    }

    const DWORD bytes = static_cast<DWORD>((wcslen(value) + 1) * sizeof(wchar_t));
    status = RegSetValueExW(
        key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value), bytes);
    RegCloseKey(key);
    return HRESULT_FROM_WIN32(status);
}

HRESULT SetRegDword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD value) {
    HKEY key = nullptr;
    LSTATUS status = RegCreateKeyExW(
        root, subkey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        return HRESULT_FROM_WIN32(status);
    }

    status = RegSetValueExW(
        key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
    return HRESULT_FROM_WIN32(status);
}

HRESULT SetRegBinary(
    HKEY root,
    const wchar_t* subkey,
    const wchar_t* name,
    const uint8_t* data,
    DWORD size) {
    HKEY key = nullptr;
    LSTATUS status = RegCreateKeyExW(
        root, subkey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        return HRESULT_FROM_WIN32(status);
    }

    status = RegSetValueExW(key, name, 0, REG_BINARY, data, size);
    RegCloseKey(key);
    return HRESULT_FROM_WIN32(status);
}

HRESULT CreateEmptyKey(HKEY root, const wchar_t* subkey) {
    HKEY key = nullptr;
    const LSTATUS status = RegCreateKeyExW(
        root, subkey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        return HRESULT_FROM_WIN32(status);
    }
    RegCloseKey(key);
    return S_OK;
}

HRESULT GetModulePath(std::wstring& out_path) {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(g_module, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        if (len < buf.size() - 1) {
            buf.resize(len);
            out_path = std::move(buf);
            return S_OK;
        }
        buf.resize(buf.size() * 2);
    }
}

struct BrandPattern {
    std::array<uint8_t, 8> bytes;
};

constexpr std::array<BrandPattern, 10> kHeifPatterns = {{
    { { 'f', 't', 'y', 'p', 'h', 'e', 'i', 'c' } },
    { { 'f', 't', 'y', 'p', 'h', 'e', 'i', 'x' } },
    { { 'f', 't', 'y', 'p', 'h', 'e', 'v', 'c' } },
    { { 'f', 't', 'y', 'p', 'h', 'e', 'v', 'x' } },
    { { 'f', 't', 'y', 'p', 'h', 'e', 'i', 'm' } },
    { { 'f', 't', 'y', 'p', 'h', 'e', 'i', 's' } },
    { { 'f', 't', 'y', 'p', 'h', 'e', 'v', 'm' } },
    { { 'f', 't', 'y', 'p', 'h', 'e', 'v', 's' } },
    { { 'f', 't', 'y', 'p', 'm', 'i', 'f', '1' } },
    { { 'f', 't', 'y', 'p', 'm', 's', 'f', '1' } },
}};

constexpr std::array<uint8_t, 8> kFullMask = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

HRESULT RegisterShellThumbnailHook(const wchar_t* ext, const wchar_t* content_type) {
    HRESULT hr = SetRegString(HKEY_CLASSES_ROOT, ext, L"PerceivedType", L"image");
    if (FAILED(hr)) {
        return hr;
    }
    hr = SetRegString(HKEY_CLASSES_ROOT, ext, L"Content Type", content_type);
    if (FAILED(hr)) {
        return hr;
    }
    const std::wstring shellex =
        std::wstring(ext) + L"\\ShellEx\\" + kIThumbnailProviderIidStr;
    return SetRegString(HKEY_CLASSES_ROOT, shellex.c_str(), nullptr, kPhotoThumbnailProviderClsidStr);
}

} // namespace

STDAPI DllRegisterServer() {
    std::wstring dll_path;
    HRESULT hr = GetModulePath(dll_path);
    if (FAILED(hr)) {
        return hr;
    }

    const std::wstring clsid_key = std::wstring(L"CLSID\\") + kClsidHeicWicDecoderStr;
    const std::wstring inproc_key = clsid_key + L"\\InprocServer32";
    const std::wstring formats_key = clsid_key + L"\\Formats\\" + kPixelFormat32bppBgraStr;
    const std::wstring catid_key =
        std::wstring(L"CLSID\\") + kCatidWicBitmapDecodersStr + L"\\Instance\\" + kClsidHeicWicDecoderStr;

    constexpr wchar_t kFriendlyName[] = L"HEIC/HEIF WIC Decoder (libheif)";

    // Core CLSID metadata required by WIC discovery.
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, clsid_key.c_str(), nullptr, kFriendlyName))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"FriendlyName", kFriendlyName))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"Author", L"HEIC WIC Codec"))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"Description", L"libheif + libde265 WIC decoder for .heic and .heif images"))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"Version", L"1.0.0.0"))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"SpecVersion", L"1.0.0.0"))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"Vendor", kVendorHeicWicCodecStr))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"ContainerFormat", kContainerFormatHeifStr))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"MimeTypes", L"image/heic,image/heif,image/heic-sequence,image/heif-sequence"))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"FileExtensions", L".heic,.heif"))) return hr;
    if (FAILED(hr = SetRegDword(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"SupportAnimation", 0))) return hr;
    if (FAILED(hr = SetRegDword(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"SupportChromaKey", 0))) return hr;
    if (FAILED(hr = SetRegDword(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"SupportLossless", 0))) return hr;
    if (FAILED(hr = SetRegDword(HKEY_CLASSES_ROOT, clsid_key.c_str(), L"SupportMultiframe", 1))) return hr;

    // COM in-proc server entry.
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, inproc_key.c_str(), nullptr, dll_path.c_str()))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, inproc_key.c_str(), L"ThreadingModel", L"Both"))) return hr;

    // Supported output pixel format.
    if (FAILED(hr = CreateEmptyKey(HKEY_CLASSES_ROOT, formats_key.c_str()))) return hr;

    // Byte signature patterns at offset 4 ('ftyp' + 4-byte HEIF/HEIC brand).
    for (size_t i = 0; i < kHeifPatterns.size(); ++i) {
        const std::wstring pattern_key = clsid_key + L"\\Patterns\\" + std::to_wstring(i);
        if (FAILED(hr = SetRegDword(HKEY_CLASSES_ROOT, pattern_key.c_str(), L"Position", 4))) return hr;
        if (FAILED(hr = SetRegDword(HKEY_CLASSES_ROOT, pattern_key.c_str(), L"Length", 8))) return hr;
        if (FAILED(hr = SetRegDword(HKEY_CLASSES_ROOT, pattern_key.c_str(), L"EndOfStream", 0))) return hr;
        if (FAILED(hr = SetRegBinary(
                HKEY_CLASSES_ROOT,
                pattern_key.c_str(),
                L"Pattern",
                kHeifPatterns[i].bytes.data(),
                static_cast<DWORD>(kHeifPatterns[i].bytes.size())))) return hr;
        if (FAILED(hr = SetRegBinary(
                HKEY_CLASSES_ROOT,
                pattern_key.c_str(),
                L"Mask",
                kFullMask.data(),
                static_cast<DWORD>(kFullMask.size())))) return hr;
    }

    // Register in CATID_WICBitmapDecoders.
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, catid_key.c_str(), L"CLSID", kClsidHeicWicDecoderStr))) return hr;
    if (FAILED(hr = SetRegString(HKEY_CLASSES_ROOT, catid_key.c_str(), L"FriendlyName", kFriendlyName))) return hr;

    // Bind Windows' built-in WIC Photo Thumbnail Provider so Explorer generates thumbnails.
    if (FAILED(hr = RegisterShellThumbnailHook(L".heic", L"image/heic"))) return hr;
    if (FAILED(hr = RegisterShellThumbnailHook(L".heif", L"image/heif"))) return hr;

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return S_OK;
}

STDAPI DllUnregisterServer() {
    const std::wstring clsid_key = std::wstring(L"CLSID\\") + kClsidHeicWicDecoderStr;
    const std::wstring catid_key =
        std::wstring(L"CLSID\\") + kCatidWicBitmapDecodersStr + L"\\Instance\\" + kClsidHeicWicDecoderStr;

    const LSTATUS s1 = SHDeleteKeyW(HKEY_CLASSES_ROOT, catid_key.c_str());
    const LSTATUS s2 = SHDeleteKeyW(HKEY_CLASSES_ROOT, clsid_key.c_str());

    // Only delete error if it is something other than "already missing".
    HRESULT hr = S_OK;
    if (s1 != ERROR_SUCCESS && s1 != ERROR_FILE_NOT_FOUND && s1 != ERROR_PATH_NOT_FOUND) {
        hr = HRESULT_FROM_WIN32(s1);
    } else if (s2 != ERROR_SUCCESS && s2 != ERROR_FILE_NOT_FOUND && s2 != ERROR_PATH_NOT_FOUND) {
        hr = HRESULT_FROM_WIN32(s2);
    }

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return hr;
}
