// Developer mode's `dev apps` commands that write to the card: one of a
// card app's files put there over the cable, a piece a line, or an app
// taken off it (docs/developer-mode.md). Pure C++; src/main.cpp sends the
// lines, and scripts/card_apps_steps.py writes them. Nothing but the two
// files of an app in /pxos/apps/ can be written or deleted
// (ui::CardAppSource).
#pragma once

#include <string>
#include <string_view>

#include "../ui/card_apps.h"

namespace dev {

class AppFiles {
 public:
  explicit AppFiles(ui::CardAppSource& card) : card_(card) {}

  // Carries out what follows "dev apps ":
  //   put KEY FILE start    begins a file
  //   put KEY FILE HEX      its next bytes, two figures a byte
  //   put KEY FILE end      writes it, and reads it back
  //   remove KEY            an app's files and its folder
  // False for anything else. `answer` is the line to log, and `changed`
  // says that the card's apps are no longer what they were.
  bool run(std::string_view text, std::string& answer, bool& changed);

 private:
  ui::CardAppSource& card_;
  std::string of_, bytes_;  // the file begun ("counter/main.lua"), and what has come of it
};

}  // namespace dev
