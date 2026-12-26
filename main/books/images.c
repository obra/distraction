#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_GIF
#define STBI_MAX_DIMENSIONS 4096
#define STB_IMAGE_IMPLEMENTATION
#include "../../vendor/stb/stb_image.h"

#include "images.h"

// Namespace the decoder separately from the S31 ROM's JDEC layout.
#define jd_prepare book_jpeg_prepare
#define jd_decomp book_jpeg_decode
#include "../../vendor/tjpgd/src/tjpgd.h"
#undef JD_FORMAT
#define JD_FORMAT 2
#include "../../vendor/tjpgd/src/tjpgd.c"

typedef struct {
    const uint8_t* cursor;
    size_t remaining;
    int w, h, dw, dh;
    uint32_t* bins;
    size_t samples;
    int done;
    bool (*stop)(void);
} Picture;

// Block decoders and interlaced PNGs can deliver samples out of order.
// Accumulate directly at final size. The maximum reduction is checked
// before decoding so count and luminance fit in 12 and 20 bits.
static void sample(Picture* p, unsigned x, unsigned y, unsigned gray) {
    if (x >= (unsigned)p->w || y >= (unsigned)p->h) return;
    size_t pos = (y*p->dh/p->h)*p->dw + x*p->dw/p->w;
    p->bins[pos] += (1u<<20) + gray;
    ++p->samples;
}

// An opaque grayscale byte contains one to eight samples, most significant first.
// The allowed depths divide eight, so each level maps exactly to a paper value.
static void png_gray(Picture* p, unsigned x, unsigned y, unsigned depth, unsigned count, uint8_t pixels) {
    unsigned mask = (1u<<depth)-1;
    unsigned scale = 255/mask;
    for (unsigned i=0; i<count; ++i) {
        unsigned value = (pixels >> (8-depth)) & mask;
        sample(p,x+i,y,value*scale);
        pixels <<= depth;
    }
}

// pngle and the ZIP reader must share the same inflater on the S31.
#define PNGLE_NO_GAMMA_CORRECTION
#include "../generated/pngle.inc"

static void png_sample(pngle_t* png, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t rgba[4]) {
    (void)w;
    (void)h;
    unsigned gray = (77*rgba[0] + 150*rgba[1] + 29*rgba[2]) >> 8;
    sample(pngle_get_user_data(png), x, y, 255-(255-gray)*rgba[3]/255);
}
static void png_end(pngle_t* png) {
    Picture* p = pngle_get_user_data(png);
    p->done = 1;
}

static size_t jpeg_read(JDEC* jpeg, uint8_t* buffer, size_t count) {
    Picture* p = jpeg->device;
    if (count > p->remaining) count = p->remaining;
    if (buffer) memcpy(buffer, p->cursor, count);
    p->cursor += count;
    p->remaining -= count;
    return count;
}
static int jpeg_block(JDEC* jpeg, void* pixels, JRECT* box) {
    Picture* p = jpeg->device;
    if (!box->left && p->stop && p->stop()) return 0;
    uint8_t* gray = pixels;
    for (int y=box->top; y<=box->bottom; ++y)
        for (int x=box->left; x<=box->right; ++x)
            sample(jpeg->device, x, y, *gray++);
    return 1;
}

static void decode(Picture* p) {
    if (p->cursor[0] == 137) {
        pngle_t* png = pngle_new();
        if (!png) return;
        pngle_set_user_data(png, p);
        pngle_set_draw_callback(png, png_sample);
        pngle_set_done_callback(png, png_end);
        if (pngle_feed(png,p->cursor,p->remaining) < 0) p->done = 0;
        pngle_destroy(png);
        return;
    }
    if (p->cursor[0] == 0xff) {
        JDEC jpeg = {0};
        uint32_t pool[1024];
        Picture input = *p;
        if (jd_prepare(&jpeg,jpeg_read,pool,sizeof(pool),&input) == JDR_OK &&
            jpeg.width == p->w && jpeg.height == p->h) {
            int scale = 0;
            while (scale < 3 && input.w/2 >= p->dw && input.h/2 >= p->dh) {
                input.w /= 2;
                input.h /= 2;
                ++scale;
            }
            input.done = jd_decomp(&jpeg,jpeg_block,scale) == JDR_OK;
            *p = input;
            return;
        }
    }
    // Progressive JPEG and the first GIF frame need a full raster.
    if (p->w > 800000/p->h) return;
    int w, h, channels;
    uint8_t* gray = stbi_load_from_memory(p->cursor,p->remaining,&w,&h,&channels,2);
    if (!gray) return;
    for (int y=0; y<h; ++y) {
        if (p->stop && p->stop()) {
            stbi_image_free(gray);
            return;
        }
        for (int x=0; x<w; ++x) {
            uint8_t* value = gray+2*(y*w+x);
            sample(p,x,y,255-(255-value[0])*value[1]/255);
        }
    }
    p->done = 1;
    stbi_image_free(gray);
}

uint8_t* book_image(const uint8_t* bytes, size_t length, int* width, int* height, bool (*stop)(void)) {
    int w, h, channels;
    if (!length || length > 2*1024*1024 || *width < 1 || *height < 1 ||
        !stbi_info_from_memory(bytes,length,&w,&h,&channels) ||
        w<=0 || h<=0 || w>4096 || h>4096) return NULL;
    int dw = MIN(w,MIN(*width,w*(*height)/h));
    int dh = MIN(h,MIN(*height,h*(*width)/w));
    if (!dw) dw = 1;
    if (!dh) dh = 1;
    if (((w+dw-1)/dw)*((h+dh-1)/dh) >= 4096) return NULL;
    Picture p = {.cursor=bytes,.remaining=length,.w=w,.h=h,.dw=dw,.dh=dh,.stop=stop};
    p.bins = calloc(dw*dh,sizeof(uint32_t));
    if (!p.bins) return NULL;
    decode(&p);
    // Compact in place after the decoder has released its scanline buffers.
    uint8_t* gray = (uint8_t*)p.bins;
    if (p.done && p.samples == (size_t)p.w*p.h) {
        for (int i=0; i<dw*dh; ++i) {
            if (!(i%4096) && stop && stop()) { free(gray); return NULL; }
            unsigned count = p.bins[i] >> 20;
            if (!count) { free(gray); return NULL; }
            gray[i] = ((p.bins[i]&0xfffff)+count/2)/count;
        }
        *width = dw;
        *height = dh;
        return gray;
    }
    free(gray);
    return NULL;
}
