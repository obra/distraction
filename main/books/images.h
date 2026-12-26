#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
// Composite on paper and downsample to one luminance per output pixel.
// The caller owns the returned buffer, including on the microcontroller.
uint8_t* book_image(const uint8_t* bytes, size_t length, int* width, int* height, bool (*stop)(void));
#ifdef __cplusplus
}
#endif
