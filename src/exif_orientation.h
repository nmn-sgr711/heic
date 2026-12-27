#pragma once

#include <cstdint>
#include <span>
#include <vector>

struct heif_context;
struct heif_image_handle;

struct ImageBuffer {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> bgra;
};

// Parses EXIF orientation (TIFF tag 0x0112) from a raw HEIF "Exif" metadata block.
// Handles HEIF's 4-byte TIFF header offset prefix, optional "Exif\0\0" header,
// and both little-endian ("II") and big-endian ("MM") TIFF structures.
// Returns a value in [1, 8]; defaults to 1 if missing or malformed.
uint16_t ParseExifOrientation(std::span<const uint8_t> exif_bytes) noexcept;

// Returns true if the orientation swaps image width and height (5, 6, 7, 8).
constexpr bool OrientationSwapsDimensions(uint16_t orientation) noexcept {
    return orientation >= 5 && orientation <= 8;
}

// Returns true if the HEIF item already defines container-level irot or imir
// transformation properties (which libheif applies automatically by default).
bool HasHeifContainerOrientationTransform(
    const heif_context* ctx,
    const heif_image_handle* handle) noexcept;

// Determines the residual EXIF orientation that still needs to be applied after
// libheif decodes the image (with ignore_transformations = 0).
// Returns 1 if the container already carries irot/imir transforms so portrait
// iPhone photos are not double-rotated.
uint16_t GetEffectiveExifOrientation(
    const heif_context* ctx,
    const heif_image_handle* handle);

// Converts interleaved straight RGBA pixels into straight BGRA pixels while
// applying the requested EXIF orientation (1..8) in a single pass.
ImageBuffer RgbaToBgraWithOrientation(
    const uint8_t* src_rgba,
    uint32_t width,
    uint32_t height,
    uint32_t src_stride,
    uint16_t orientation);
