#include "screen.h"
#include "generated/body/font.h"
#include <fstream>
#include <string_view>

using evener::Screen;

// Render fixed frames at build time. Neither frame can contain live user data.
static bool render(const plus_font::Font& font, const char* file, std::string_view title,
                   std::string_view instruction) {
    std::vector<uint8_t> pixels(Screen::bytes), native(Screen::nativeBytes);
    plus_font::Surface1bpp surface{pixels.data(), pixels.size(), Screen::width, Screen::height,
                                  Screen::stride, true};
    auto line = [&](int baseline, std::string_view text) {
        const int width = plus_font::MeasureText(font, text.data(), text.size()).width;
        if (width > Screen::width - 60) return false;
        const auto result = plus_font::DrawText(font, surface, text.data(), text.size(),
                                                (Screen::width - width) / 2, baseline, true);
        return result.status == plus_font::Status::Ok && !result.missing_glyphs;
    };
    if (!line(120, "EVENER") || !line(578, title) || !line(655, instruction)) return false;
    Screen::rotate(pixels.data(), native.data());
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(native.data()), native.size());
    out.close();
    return out.good();
}

int main() {
    plus_font::Font font;
    return font.Open(plus_font_data, plus_font_data_size) &&
           render(font, "main/assets/app_lockscreen.bin", "Screen locked", "Press power to return.") &&
           render(font, "main/assets/app_deep_sleep.bin", "Sleeping", "Hold power for 5 seconds to wake.")
           ? 0 : 1;
}
