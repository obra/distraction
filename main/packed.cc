#include "packed.h"
#include "books/zip.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

namespace evener::assets {
Buffer Packed::unpack() const {
    if (!data || !size || !compressed || glyphTableEnd > size) return {};
#ifdef ESP_PLATFORM
    Buffer bytes(static_cast<uint8_t*>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
#else
    Buffer bytes(static_cast<uint8_t*>(std::malloc(size)));
#endif
    // The inflater's tables are too large for the display task's stack.
    std::unique_ptr<tinfl_decompressor> state(new(std::nothrow) tinfl_decompressor);
    if (!bytes || !state) return {};
    tinfl_init(state.get());
    size_t in = compressed, out = size;
    auto status = tinfl_decompress(state.get(), data, &in, bytes.get(), bytes.get(), &out,
        TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    if (status != TINFL_STATUS_DONE || in != compressed || out != size) return {};
    // Restore the NTF1 metrics in place using the preceding glyph record.
    constexpr size_t header = 64, record = 20;
    for (size_t i = header + record; i < glyphTableEnd; ++i)
        bytes.get()[i] += bytes.get()[i-record];
    return bytes;
}
}
