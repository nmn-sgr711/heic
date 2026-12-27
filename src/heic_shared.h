#pragma once

#include <libheif/heif.h>

#include <cstdint>
#include <mutex>
#include <vector>

// Ensures libheif global initialization runs once outside DllMain loader lock.
inline void EnsureLibheifInitialized() noexcept {
    static std::once_flag init_flag;
    std::call_once(init_flag, []() {
        heif_init(nullptr);
    });
}

// Shared lifetime wrapper so frames safely outlive the decoder that created them.
struct SharedHeifContext {
    std::vector<uint8_t> encoded_bytes;
    heif_context* ctx = nullptr;
    std::mutex mutex;

    SharedHeifContext() = default;
    SharedHeifContext(const SharedHeifContext&) = delete;
    SharedHeifContext& operator=(const SharedHeifContext&) = delete;

    ~SharedHeifContext() {
        if (ctx != nullptr) {
            heif_context_free(ctx);
            ctx = nullptr;
        }
    }
};
