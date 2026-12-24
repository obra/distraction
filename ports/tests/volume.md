# Small-board EPUB reader

These notes are for firmware developers testing A4 and X4 builds.

From the repository root, run `python3 ports/tests/volume.py`. Add one or
more EPUB paths to exercise your own books. The script compiles a host reader
with address and undefined-behavior sanitizers. It checks the bundled
*The Tidal Railway* and a generated book whose compressed XHTML member expands
to more than 1 MiB. The script reads each additional EPUB
from start to finish, checks a backward read at the end of each window and
verifies the result is nonempty UTF-8 text.

## Storage and positions

Create the private app directory before opening a book. Use one active
`Volume` per cache directory. `open(":railway", directory)` reads the
compiled-in book. Other paths name an EPUB on the card. Both require writable
storage for `volume.txt`. Its two header lines identify the cache format
and record CRC32 checksums of the source and extracted text. They are
excluded from `size()` and `read()`.

Opening scans the source and verifies the cached text on a hit. It avoids
inflation on a hit. On a miss, the reader invalidates the signature, writes
text in spine order, flushes the file and commits the signature. Interrupted
text imports rebuild on the next open. A missing or corrupt ownership marker
on an existing file blocks import to protect unrelated files. The checksums
detect accidental changes. They do not authenticate content.

The cache contains readable book text after power-off. Opening another title
replaces it. No ZIP member name is ever used for a filesystem write. Save
the position with the book identity as a byte offset at a UTF-8 character
boundary. The caller must handle split characters at the edges of a raw
`read()` window (up to 16 KiB). Offsets survive typography changes. A changed
book or changed extraction rules can invalidate them.

## Supported input and limits

The reader follows the first rootfile and the linear text spine. It handles
stored and deflated UTF-8 XHTML, basic paragraph boundaries, common entities
and percent-encoded references. It skips non-text and non-linear items.
It has no CSS layout, images, interactive links, navigation tree, DRM or full
XML/HTML parser. CSS-hidden text can appear. Whitespace collapses even in
preformatted blocks. Unrecognized named entities remain literal.

- The source limit is 128 MiB. The ZIP directory and miniz bookkeeping must
  fit a 17 KiB allocator budget, so books with many files can fail early.
- The container is limited to 64 KiB, the OPF to 1 MiB and each chapter to
  8 MiB after inflation. The import allowance is 24 MiB total, charging
  the larger of compressed and uncompressed sizes for each member read.
- The reader accepts up to 256 manifest items with 4 KiB of combined ID
  storage, 512 linear text references, 2 KiB metadata tags and member
  paths up to 383 bytes. It never retains a whole chapter in RAM.

Both ESP toolchains reported 9,392 bytes of decoder state and buffered
input, 9,308 bytes of reader state, plus a 32,768-byte dictionary. With the
full ZIP allowance these allocations total 68,876 bytes. A compile-time
check limits these structures and the ZIP allowance to 68 KiB. Allow extra
space for stdio, paths, the allocator and the worker stack. During import
the largest contiguous request is 32 KiB. The decoder, directory and reader
are released before pagination. Verify free heap, largest free block,
stack high-water mark and card latency on each board.
