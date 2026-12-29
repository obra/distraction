// Each progressive JPEG scan contributes coefficients to the same blocks.
// Advance all luminance scans together, retaining only one MCU row. The
// Huffman tables and restart interval can change between scans.
enum { max_luminance_scans = 12 };
typedef struct {
    stbi__context source;
    stbi__jpeg decoder;
} Scan;

static bool progressive_scans(Picture* p, stbi__jpeg* header, Scan** scans) {
    stbi__context source = {0};
    stbi__start_mem(&source,p->cursor,p->remaining);
    header->s = &source;
    if (!stbi__decode_jpeg_header(header,STBI__SCAN_header) || !header->progressive ||
        (source.img_n != 1 && source.img_n != 3) || header->rgb == 3) return false;
    for (int i=1; i<source.img_n; ++i) {
        if (header->img_comp[i].h > header->img_comp[0].h ||
            header->img_comp[i].v > header->img_comp[0].v) return false;
    }
    int count = 0;
    int marker = stbi__get_marker(header);
    while (!stbi__EOI(marker)) {
        if (marker == STBI__MARKER_none || (p->stop && p->stop())) return false;
        if (!stbi__SOS(marker)) {
            if (!stbi__process_marker(header,marker)) return false;
            marker = stbi__get_marker(header);
            continue;
        }
        if (!stbi__process_scan_header(header) ||
            (header->scan_n > 1 && header->spec_start)) return false;
        bool luminance = false;
        for (int i=0; i<header->scan_n; ++i) {
            if (header->order[i] == 0) luminance = true;
        }
        if (luminance) {
            if (count == max_luminance_scans || (!count && (header->spec_start || header->succ_high))) return false;
            Scan* scan = malloc(sizeof(Scan));
            if (!scan) return false;
            scans[count++] = scan;
            scan->source = source;
            scan->decoder = *header;
            scan->decoder.s = &scan->source;
            stbi__jpeg_reset(&scan->decoder);
        }
        do {
            marker = stbi__skip_jpeg_junk_at_end(header);
        } while (STBI__RESTART(marker));
    }
    return count && header->dequant[header->img_comp[0].tq][0];
}

static bool next_mcu(stbi__jpeg* j) {
    if (!j->todo) {
        if (j->code_bits < 24) stbi__grow_buffer_unsafe(j);
        if (!STBI__RESTART(j->marker)) return false;
        stbi__jpeg_reset(j);
    }
    --j->todo;
    return true;
}

static bool scan_row(stbi__jpeg* j, short* strip, int stride, int columns, int rows) {
    if (j->scan_n == 1) {
        int ac = j->img_comp[0].ha;
        for (int y=0; y<rows; ++y) {
            for (int x=0; x<columns; ++x) {
                short* block = strip + 64*(y*stride+x);
                if (!next_mcu(j)) return false;
                if (j->spec_start) {
                    if (!stbi__jpeg_decode_block_prog_ac(j,block,&j->huff_ac[ac],j->fast_ac[ac]))
                        return false;
                } else if (!stbi__jpeg_decode_block_prog_dc(j,block,&j->huff_dc[j->img_comp[0].hd],0))
                    return false;
            }
        }
        return true;
    }

    // Interleaved DC scans include padding blocks and chroma. Consume both
    // to keep the entropy stream aligned, discarding the chroma coefficients.
    short chroma[64] = {0};
    for (int col=0; col<stride; col+=j->img_comp[0].h) {
        if (!next_mcu(j)) return false;
        for (int k=0; k<j->scan_n; ++k) {
            int n = j->order[k];
            for (int y=0; y<j->img_comp[n].v; ++y) {
                for (int x=0; x<j->img_comp[n].h; ++x) {
                    short* block = n ? chroma : strip + 64*(y*stride+col+x);
                    if (!stbi__jpeg_decode_block_prog_dc(j,block,&j->huff_dc[j->img_comp[n].hd],n))
                        return false;
                }
            }
        }
    }
    return true;
}

static void progressive_pixels(Picture* p) {
    Scan* scans[max_luminance_scans] = {0};
    stbi__jpeg* header = calloc(1,sizeof(stbi__jpeg));
    short* strip = NULL;
    if (!header || !progressive_scans(p,header,scans)) goto done;
    int h = header->img_comp[0].h, v = header->img_comp[0].v;
    int columns = (p->w+7)/8, rows = (p->h+7)/8;
    int stride = (columns+h-1)/h*h;
    size_t bytes = stride*v*64*sizeof(short);
    strip = malloc(bytes);
    if (!strip) goto done;
    for (int top=0; top<rows; top+=v) {
        if (p->stop && p->stop()) goto done;
        memset(strip,0,bytes);
        int height = v < rows-top ? v : rows-top;
        for (int i=0; i<max_luminance_scans && scans[i]; ++i)
            if (!scan_row(&scans[i]->decoder,strip,stride,columns,height)) goto done;
        for (int row=0; row<height; ++row) {
            for (int col=0; col<columns; ++col) {
                short* block = strip + 64*(row*stride+col);
                uint8_t pixels[64];
                stbi__jpeg_dequantize(block,header->dequant[header->img_comp[0].tq]);
                stbi__idct_block(pixels,8,block);
                for (int i=0; i<64; ++i)
                    sample(p,col*8+i%8,(top+row)*8+i/8,pixels[i]);
            }
        }
    }
    p->done = 1;
done:
    free(strip);
    free(header);
    for (int i=0; i<max_luminance_scans; ++i) free(scans[i]);
}
