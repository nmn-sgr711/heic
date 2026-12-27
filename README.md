# Minimal WIC HEIC/HEIF Codec (`wic_heic_codec.dll`)

A minimal C++20 / CMake Windows Imaging Component (WIC) decoder DLL powered by **libheif** + **libde265** so Windows Explorer and Photos can decode and thumbnail `.heic` and `.heif` images natively.

## What's Included

- `CMakeLists.txt` — builds `wic_heic_codec.dll` (uses **vcpkg** by default, or optional `-DWIC_HEIC_USE_FETCHCONTENT=ON`).
- `exports.def` — exports `DllGetClassObject`, `DllCanUnloadNow`, `DllRegisterServer`, `DllUnregisterServer`.
- `src/class_factory.*` — `IClassFactory` implementation.
- `src/heic_decoder.*` — `IWICBitmapDecoder` (`GetContainerFormat`, `QueryCapability`, `Initialize`, `GetFrameCount`, `GetFrame`, `GetDecoderInfo`).
- `src/heic_frame.*` — `IWICBitmapFrameDecode` (`GetSize`, `GetPixelFormat`, `GetResolution`, `CopyPixels`), outputting `GUID_WICPixelFormat32bppBGRA`.
- `src/exif_orientation.*` — safe TIFF/EXIF Orientation (`0x0112`) parser and single-pass RGBA→BGRA transform (orientations `1`–`8`). Checks `libheif` item transformation properties (`irot`/`imir`) on libheif `>= 1.17.0` so portrait iPhone photos are **not** double-rotated.
- `src/registration.cpp` — `DllRegisterServer` / `DllUnregisterServer` registering the CLSID, `FileExtensions`, `Patterns`, `CATID_WICBitmapDecoders`, and Windows' built-in WIC Photo Thumbnail Provider (`{C7657C4A-9F68-40FA-A4DF-96BC08EB3551}`).
- `register_heic_wic.reg` — standalone manual registration script equivalent to `regsvr32`.

## 1. Build with MSVC + vcpkg (Recommended)

Run from an **x64 Native Tools Command Prompt for VS 2022**:

```bat
:: Install libheif with libde265 HEVC decoding support (no x265 encoder needed)
vcpkg install libheif[libde265]:x64-windows

:: Configure and build Release DLL
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
  -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake

cmake --build build --config Release
```

The post-build step copies `libheif` and `libde265` runtime DLLs next to `build\Release\wic_heic_codec.dll`.

### Optional: Build with FetchContent (no vcpkg)

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DWIC_HEIC_USE_FETCHCONTENT=ON
cmake --build build --config Release
```

## 2. Register the Codec (Administrator)

Run from an **elevated** Command Prompt or PowerShell:

```bat
regsvr32 "%CD%\build\Release\wic_heic_codec.dll"
```

Keep `build\Release\` in place (or copy `wic_heic_codec.dll` along with its adjacent `heif.dll` / `de265.dll` to a permanent folder before running `regsvr32`).

To **unregister**:

```bat
regsvr32 /u "%CD%\build\Release\wic_heic_codec.dll"
```

Alternatively, edit the DLL path inside `register_heic_wic.reg` and double-click it to import.

## 3. Restart `explorer.exe` & Test Thumbnails

From PowerShell or Command Prompt:

```bat
taskkill /f /im explorer.exe && start explorer.exe
```

If old blank thumbnails are still cached, clear the Explorer thumbnail cache first:

```bat
taskkill /f /im explorer.exe
del /a /q "%LocalAppData%\Microsoft\Windows\Explorer\thumbcache_*.db"
start explorer.exe
```

Open a folder containing `.heic` or `.heif` photos (including portrait iPhone photos) with **Large icons** / **Extra large icons** enabled.

## Notes

- **Orientation safety:** By default `libheif` applies HEIF container `irot`/`imir`/`clap` transforms during `heif_decode_image()`. On `libheif >= 1.17.0`, `GetEffectiveExifOrientation()` inspects `heif_item_get_transformation_properties()` and only applies EXIF tag `0x0112` when no container rotation/mirror transform exists—preventing double-rotation on iPhone HEICs.
- **Unregistering:** `DllUnregisterServer` removes the decoder CLSID and `CATID_WICBitmapDecoders` entry cleanly; `.heic`/`.heif` `PerceivedType` and `ShellEx` thumbnail provider values are left intact in case another HEIF codec is installed.
- **Permissions / 64-bit:** Register the **x64** DLL with `C:\Windows\System32\regsvr32.exe` for 64-bit Explorer and Photos.
