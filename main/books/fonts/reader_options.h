#include <freetype/config/ftoption.h>
// EPUB font members are already decompressed by the archive reader.
#undef FT_CONFIG_OPTION_USE_ZLIB
#undef FT_CONFIG_OPTION_MAC_FONTS
#undef FT_CONFIG_OPTION_GUESSING_EMBEDDED_RFORK
#ifdef BOOK_OUTLINES_ONLY
// Fonts::lookup never requests color layers. Keep the interpreter because
// some composite fonts need positioning instructions even with NO_HINTING.
#undef TT_CONFIG_OPTION_COLOR_LAYERS
#undef TT_SUPPORT_COLRV1
#endif
