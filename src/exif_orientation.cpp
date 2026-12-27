#include "exif_orientation.h"

#include <libheif/heif.h>
#if defined(LIBHEIF_NUMERIC_VERSION) && LIBHEIF_NUMERIC_VERSION >= 0x01110000
#include <libheif/heif_properties.h>
#endif

#include <cstring>
#include <vector>

namespace {

uint16_t ReadU16(std::span<const uint8_t> data, size_t offset, bool little_endian) noexcept {
    if (offset + 2 > data.size()) {
        return 0;
    }
    if (little_endian) {
        return static_cast<uint16_t>(data[offset]) |
               (static_cast<uint16_t>(data[offset + 1]) << 8);
    }
    return (static_cast<uint16_t>(data[offset]) << 8) |
           static_cast<uint16_t>(data[offset + 1]);
}

uint32_t ReadU32(std::span<const uint8_t> data, size_t offset, bool little_endian) noexcept {
    if (offset + 4 > data.size()) {
        return 0;
    }
    if (little_endian) {
        return static_cast<uint32_t>(data[offset]) |
               (static_cast<uint32_t>(data[offset + 1]) << 8) |
               (static_cast<uint32_t>(data[offset + 2]) << 16) |
               (static_cast<uint32_t>(data[offset + 3]) << 24);
    }
    return (static_cast<uint32_t>(data[offset]) << 24) |
           (static_cast<uint32_t>(data[offset + 1]) << 16) |
           (static_cast<uint32_t>(data[offset + 2]) << 8) |
           static_cast<uint32_t>(data[offset + 3]);
}

uint16_t ParseTiffOrientation(std::span<const uint8_t> tiff) noexcept {
    if (tiff.size() < 8) {
        return 1;
    }

    bool little_endian = false;
    if (tiff[0] == 'I' && tiff[1] == 'I') {
        little_endian = true;
    } else if (tiff[0] == 'M' && tiff[1] == 'M') {
        little_endian = false;
    } else {
        return 1;
    }

    constexpr uint16_t kTiffMagic = 0x002A;
    if (ReadU16(tiff, 2, little_endian) != kTiffMagic) {
        return 1;
    }

    const uint32_t ifd0_offset = ReadU32(tiff, 4, little_endian);
    if (ifd0_offset < 8 || static_cast<size_t>(ifd0_offset) + 2 > tiff.size()) {
        return 1;
    }

    const uint16_t entry_count = ReadU16(tiff, ifd0_offset, little_endian);
    size_t entry_pos = static_cast<size_t>(ifd0_offset) + 2;

    constexpr uint16_t kTagOrientation = 0x0112;
    constexpr uint16_t kTypeShort = 3;

    for (uint16_t i = 0; i < entry_count; ++i, entry_pos += 12) {
        if (entry_pos + 12 > tiff.size()) {
            break;
        }
        const uint16_t tag = ReadU16(tiff, entry_pos, little_endian);
        if (tag != kTagOrientation) {
            continue;
        }
        const uint16_t type = ReadU16(tiff, entry_pos + 2, little_endian);
        const uint32_t count = ReadU32(tiff, entry_pos + 4, little_endian);
        if (type == kTypeShort && count == 1) {
            const uint16_t orientation = ReadU16(tiff, entry_pos + 8, little_endian);
            if (orientation >= 1 && orientation <= 8) {
                return orientation;
            }
        }
        break;
    }

    return 1;
}

bool StartsWithTiffHeader(std::span<const uint8_t> data) noexcept {
    if (data.size() < 4) {
        return false;
    }
    return (data[0] == 'I' && data[1] == 'I' && data[2] == 0x2A && data[3] == 0x00) ||
           (data[0] == 'M' && data[1] == 'M' && data[2] == 0x00 && data[3] == 0x2A);
}

} // namespace

uint16_t ParseExifOrientation(std::span<const uint8_t> exif_bytes) noexcept {
    if (exif_bytes.size() < 8) {
        return 1;
    }

    // 1. Raw TIFF block (rare, but easy to support).
    if (StartsWithTiffHeader(exif_bytes)) {
        return ParseTiffOrientation(exif_bytes);
    }

    // 2. "Exif\0\0" prefix directly at start.
    if (exif_bytes.size() >= 14 &&
        std::memcmp(exif_bytes.data(), "Exif\0\0", 6) == 0 &&
        StartsWithTiffHeader(exif_bytes.subspan(6))) {
        return ParseTiffOrientation(exif_bytes.subspan(6));
    }

    // 3. Standard HEIF EXIF item format (ISO/IEC 23008-12 Annex A.2.1):
    //    4-byte big-endian offset from byte 4 to the start of the TIFF header.
    const uint32_t tiff_offset_after_prefix = ReadU32(exif_bytes, 0, false);
    const size_t tiff_start = 4 + static_cast<size_t>(tiff_offset_after_prefix);
    if (tiff_start < exif_bytes.size() && StartsWithTiffHeader(exif_bytes.subspan(tiff_start))) {
        return ParseTiffOrientation(exif_bytes.subspan(tiff_start));
    }

    return 1;
}

bool HasHeifContainerOrientationTransform(
    const heif_context* ctx,
    const heif_image_handle* handle) noexcept {
#if defined(LIBHEIF_NUMERIC_VERSION) && LIBHEIF_NUMERIC_VERSION >= 0x01110000
    if (ctx == nullptr || handle == nullptr) {
        return false;
    }

    const heif_item_id item_id = heif_image_handle_get_item_id(handle);
    const int total = heif_item_get_transformation_properties(ctx, item_id, nullptr, 0);
    if (total <= 0) {
        return false;
    }

    std::vector<heif_property_id> props(static_cast<size_t>(total));
    const int count = heif_item_get_transformation_properties(ctx, item_id, props.data(), total);
    for (int i = 0; i < count; ++i) {
        const heif_item_property_type type = heif_item_get_property_type(ctx, item_id, props[i]);
        if (type == heif_item_property_type_transform_rotation ||
            type == heif_item_property_type_transform_mirror) {
            return true;
        }
    }
    return false;
#else
    (void)ctx;
    (void)handle;
    // Older libheif versions still apply irot/imir automatically on decode.
    // Without property inspection APIs, assume container transforms are authoritative
    // to prevent double-rotating portrait iPhone photos.
    return true;
#endif
}

uint16_t GetEffectiveExifOrientation(
    const heif_context* ctx,
    const heif_image_handle* handle) {
    if (ctx == nullptr || handle == nullptr) {
        return 1;
    }

    // Per MIAF/HEIF (and iOS HEIC output), container irot/imir transforms are
    // authoritative and already applied by libheif during heif_decode_image().
    // Applying EXIF Orientation on top would double-rotate portrait iPhone photos.
    if (HasHeifContainerOrientationTransform(ctx, handle)) {
        return 1;
    }

    const int block_count = heif_image_handle_get_number_of_metadata_blocks(handle, "Exif");
    if (block_count <= 0) {
        return 1;
    }

    std::vector<heif_item_id> block_ids(static_cast<size_t>(block_count));
    const int fetched = heif_image_handle_get_list_of_metadata_block_IDs(
        handle, "Exif", block_ids.data(), block_count);

    for (int i = 0; i < fetched; ++i) {
        const size_t size = heif_image_handle_get_metadata_size(handle, block_ids[i]);
        if (size < 8) {
            continue;
        }
        std::vector<uint8_t> exif_data(size);
        const heif_error err = heif_image_handle_get_metadata(
            handle, block_ids[i], exif_data.data());
        if (err.code == heif_error_Ok) {
            const uint16_t orientation = ParseExifOrientation(exif_data);
            if (orientation != 1) {
                return orientation;
            }
        }
    }

    return 1;
}

ImageBuffer RgbaToBgraWithOrientation(
    const uint8_t* src_rgba,
    uint32_t width,
    uint32_t height,
    uint32_t src_stride,
    uint16_t orientation) {
    ImageBuffer out;
    if (src_rgba == nullptr || width == 0 || height == 0) {
        return out;
    }

    if (orientation < 1 || orientation > 8) {
        orientation = 1;
    }

    const bool swap_dims = OrientationSwapsDimensions(orientation);
    out.width = swap_dims ? height : width;
    out.height = swap_dims ? width : height;

    const size_t dst_stride = static_cast<size_t>(out.width) * 4;
    out.bgra.resize(dst_stride * static_cast<size_t>(out.height));

    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t* src_row = src_rgba + static_cast<size_t>(y) * src_stride;
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t dx = x;
            uint32_t dy = y;
            switch (orientation) {
                case 1: // Identity
                    dx = x;
                    dy = y;
                    break;
                case 2: // Flip horizontal
                    dx = width - 1 - x;
                    dy = y;
                    break;
                case 3: // Rotate 180
                    dx = width - 1 - x;
                    dy = height - 1 - y;
                    break;
                case 4: // Flip vertical
                    dx = x;
                    dy = height - 1 - y;
                    break;
                case 5: // Transpose
                    dx = y;
                    dy = x;
                    break;
                case 6: // Rotate 90 CW
                    dx = height - 1 - y;
                    dy = x;
                    break;
                case 7: // Transverse
                    dx = height - 1 - y;
                    dy = width - 1 - x;
                    break;
                case 8: // Rotate 270 CW (90 CCW)
                    dx = y;
                    dy = width - 1 - x;
                    break;
                default:
                    break;
            }

            const uint8_t* sp = src_row + static_cast<size_t>(x) * 4;
            uint8_t* dp = out.bgra.data() + static_cast<size_t>(dy) * dst_stride + static_cast<size_t>(dx) * 4;
            // RGBA -> BGRA
            dp[0] = sp[2];
            dp[1] = sp[1];
            dp[2] = sp[0];
            dp[3] = sp[3];
        }
    }

    return out;
}
