// Every Preferences panel, page by page, upright and turned, in the tests'
// font: renders for comparing the panels' layouts with each other
// (survey-<held>-<panel>-p<page>.png). It checks only that each opens.

// The page count in the App's description (" page=2/3 "), or 1.
int surveyPages(const Rig& r) {
  const std::string w = r.where();
  const size_t at = w.find(" page=");
  if (at == std::string::npos) return 1;
  const size_t slash = w.find('/', at);
  return slash == std::string::npos ? 1 : std::atoi(w.c_str() + slash + 1);
}

// Each page of what is on screen, the scroll bar's Down between them.
void surveyPagesOf(Rig& r, const char* held, const char* name, bool upright) {
  const int pages = surveyPages(r);
  for (int p = 1; p <= pages; ++p) {
    char file[80];
    std::snprintf(file, sizeof(file), "survey-%s-%s-p%d", held, name, p);
    renderBoth(r.app, r.t, file);
    if (p == pages) break;
    if (upright) {
      r.tap(kScrollDownX, kScrollDownY);
    } else {
      r.downKey();
    }
  }
}

void test_prefs_survey() {
  using O = Orientation;
  // Every panel and page, by number (App::PrefsPanel); the sleep record
  // holds each as its number plus 9.
  static const char* const kNames[] = {"wifi",    "screen",       "text",        "keyboard", "date_time", "power",
                                       "storage", "developer",    "buttons",     "floating_bar", "black_border"};
  for (const O o : {O::Upright, O::RightEdgeUp}) {
    const bool upright = o == O::Upright;
    const char* held = upright ? "upright" : "turned";
    ResumeState at;
    at.screen = 3;  // Preferences
    at.clockMs = kDefaultClockSeconds * 1000;
    {
      Rig r(heldAs(o));
      at.prefsIndex = true;
      r.app.restore(at, r.t, at.clockMs);
      CHECK(r.at("screen=prefs:index"));
      surveyPagesOf(r, held, "index", upright);
      at.prefsIndex = false;
    }
    for (int p = 0; p < 11; ++p) {
      TestStore store;
      TestStorage st(fake_card::Mode::Fat32, &store);
      const bool storage = p == 6;
      Rig r(heldAs(o), storage ? &store : nullptr, storage ? &st : nullptr);
      FakeWifi w;
      r.app.setWifi(&w);
      if (storage) {
        settingsApp = &r.app;
        st.boot();
      }
      if (p == 0) {
        w.on = true;
        w.finishScan();
      }
      at.prefsPanel = static_cast<uint8_t>(9 + p);
      r.app.restore(at, r.t, at.clockMs);
      if (p == 0) r.app.wifiChanged();
      CHECK(r.at((std::string("screen=prefs:") + kNames[p]).c_str()));
      surveyPagesOf(r, held, kNames[p], upright);
      if (storage) {
        // Restore…'s list, from the store's page (the last).
        toLastPage(r);
        if (upright) {
          r.tap(prefsCtl(3).x, prefsCtl(3).y);
        } else {
          tapSeen(r, r.app.screenPoint(r.app.prefsControlAt(3)).x, r.app.screenPoint(r.app.prefsControlAt(3)).y);
        }
        r.pump(st);
        // Restore's list draws the same in every layout of the panel; a
        // layout that moves Restore… past the tests' tap shows no list.
        if (r.at("screen=restore")) {
          char file[64];
          std::snprintf(file, sizeof(file), "survey-%s-restore-p1", held);
          renderBoth(r.app, r.t, file);
        }
        settingsApp = nullptr;
      }
    }
  }
}

