#pragma once
#define MINIZ_NO_TIME
#define MINIZ_NO_DEFLATE_APIS
#define MINIZ_NO_ZLIB_APIS
#define MINIZ_USE_UNALIGNED_LOADS_AND_STORES 0
// The S31 linker pins tinfl_* to ROM addresses. Its decoder writes a
// different (larger) table layout into the caller's state. Keep the decoder
// and the archive reader on the same miniz ABI on every platform.
#define tinfl_decompress books_inflate
#define tinfl_decompress_mem_to_callback books_inflate_to_callback
#define tinfl_decompress_mem_to_heap books_inflate_to_heap
#define tinfl_decompress_mem_to_mem books_inflate_to_mem
#include "../../vendor/miniz/miniz.h"
