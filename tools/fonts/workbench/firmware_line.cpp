// Draws one line of text with the firmware's own Surface::text, for checking
// the font workbench's drawing against it (docs/fonts.md, "The font
// workbench"). Prints "W H" and then H rows of 0 and 1 (1 is ink), the text's
// box: its advance wide, the font's line tall.
//
//   c++ -std=c++20 -Isrc/ui -o .pio/host/firmware_line tools/fonts/workbench/firmware_line.cpp \
//     src/ui/gfx.cpp src/ui/font_data_*.cpp
//   .pio/host/firmware_line compact/standard "AVAWAY Wave NoW"
//
// Fonts: <set>/standard or <set>/bold for classic, thin, compact and block.
// MIT License, this project's own work.
#include <cstdio>
#include <string>
#include <vector>

#include "font_data.h"
#include "gfx.h"

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: firmware_line SET/STYLE TEXT\n");
    return 2;
  }
  using namespace ui::fonts;
  const std::string name = argv[1];
  struct Named {
    const char* name;
    const ui::Font* font;
  };
  const Named all[] = {{"classic/standard", &classic::kStandard}, {"classic/bold", &classic::kBold},
                       {"thin/standard", &thin::kStandard},       {"thin/bold", &thin::kBold},
                       {"compact/standard", &compact::kStandard}, {"compact/bold", &compact::kBold},
                       {"block/standard", &block::kStandard},     {"block/bold", &block::kBold}};
  const ui::Font* f = nullptr;
  for (const Named& n : all)
    if (name == n.name) f = n.font;
  if (!f) {
    std::fprintf(stderr, "firmware_line: no font %s\n", name.c_str());
    return 2;
  }
  std::vector<uint8_t> pixels(ui::kScreenW * ui::kScreenH);
  ui::Surface s(pixels.data(), ui::RenderMode::Mono, ui::Orientation::RightEdgeDown);
  s.clear(ui::kWhite);
  const int w = s.textWidth(*f, argv[2]);
  s.text(*f, 0, 0, argv[2], ui::kBlack);
  std::printf("%d %d\n", w, f->lineHeight);
  for (int y = 0; y < f->lineHeight; ++y) {
    for (int x = 0; x < w; ++x) std::putchar(x < s.width() && s.at(x, y) == ui::kBlack ? '1' : '0');
    std::putchar('\n');
  }
  return 0;
}
