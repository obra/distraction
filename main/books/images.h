#pragma once
#include "zip.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
// Composite on paper and downsample to one luminance per output pixel.
// The caller owns the returned buffer, including on the microcontroller.
uint8_t* book_image(const uint8_t* bytes, size_t length, int* width, int* height, bool (*stop)(void));
// Stream large members into the reduction bins. Unsupported JPEG encodings
// can be retried with the scan decoder, interrupted reads cannot.
uint8_t* book_png(mz_zip_reader_extract_iter_state* stream, int* width, int* height, bool (*stop)(void));
uint8_t* book_jpeg(mz_zip_reader_extract_iter_state* stream, int* width, int* height, bool (*stop)(void), bool* unsupported);
#ifdef __cplusplus
}
#endif
