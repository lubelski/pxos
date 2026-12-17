#include "thumbnail.h"

#include <algorithm>

namespace wx {

const char* cardWayName(CardWay w) {
  switch (w) {
    case CardWay::Scaled:
      return "scaled";
    case CardWay::Dithered:
      return "dithered";
    case CardWay::Drawn:
      return "drawn";
  }
  return "?";
}

namespace {
// What each of `d` cells takes from `s` source cells along one axis: the
// first source cell, and how much of each cell it covers, in parts of 1.
struct Span {
  int first;
  std::vector<float> weights;
};
std::vector<Span> spans(int s, int d) {
  std::vector<Span> out(static_cast<size_t>(d));
  const float k = static_cast<float>(s) / d;
  for (int i = 0; i < d; ++i) {
    const float a = i * k, b = (i + 1) * k;
    Span& sp = out[static_cast<size_t>(i)];
    sp.first = static_cast<int>(a);
    for (int j = sp.first; j < s && j < b; ++j) {
      const float lo = std::max(a, static_cast<float>(j)), hi = std::min(b, static_cast<float>(j + 1));
      if (hi > lo) sp.weights.push_back((hi - lo) / k);
    }
  }
  return out;
}
}  // namespace

std::vector<uint8_t> scaleDown(const uint8_t* src, int sw, int sh, int dw, int dh) {
  const std::vector<Span> xs = spans(sw, dw), ys = spans(sh, dh);
  // Across first, into floats a row of the source high.
  std::vector<float> across(static_cast<size_t>(dw) * sh);
  for (int y = 0; y < sh; ++y)
    for (int x = 0; x < dw; ++x) {
      const Span& sp = xs[static_cast<size_t>(x)];
      float v = 0;
      for (size_t j = 0; j < sp.weights.size(); ++j) v += sp.weights[j] * src[static_cast<size_t>(y) * sw + sp.first + j];
      across[static_cast<size_t>(y) * dw + x] = v;
    }
  std::vector<uint8_t> out(static_cast<size_t>(dw) * dh);
  for (int y = 0; y < dh; ++y) {
    const Span& sp = ys[static_cast<size_t>(y)];
    for (int x = 0; x < dw; ++x) {
      float v = 0;
      for (size_t j = 0; j < sp.weights.size(); ++j) v += sp.weights[j] * across[(sp.first + j) * dw + x];
      out[static_cast<size_t>(y) * dw + x] = static_cast<uint8_t>(std::clamp(v + 0.5f, 0.0f, 255.0f));
    }
  }
  return out;
}

void cutAtHalf(std::vector<uint8_t>& px) {
  for (uint8_t& p : px) p = p >= 128 ? ui::kWhite : ui::kBlack;
}

void ditherAtkinson(std::vector<uint8_t>& px, int w, int h) {
  std::vector<int> v(px.begin(), px.end());
  const auto spread = [&](int x, int y, int e) {
    if (x >= 0 && x < w && y < h) v[static_cast<size_t>(y) * w + x] += e;
  };
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      int& p = v[static_cast<size_t>(y) * w + x];
      const int out = p >= 128 ? 255 : 0;
      // Three quarters of the error, an eighth to each of six neighbours:
      // what is lost keeps light areas clean and contrast high.
      const int e = (p - out) / 8;
      p = out;
      spread(x + 1, y, e);
      spread(x + 2, y, e);
      spread(x - 1, y + 1, e);
      spread(x, y + 1, e);
      spread(x + 1, y + 1, e);
      spread(x, y + 2, e);
    }
  for (size_t i = 0; i < px.size(); ++i) px[i] = static_cast<uint8_t>(v[i]);
}

void blit(ui::Surface& s, const std::vector<uint8_t>& px, int w, int h, int x, int y) {
  for (int j = 0; j < h; ++j)
    for (int i = 0; i < w; ++i) {
      const uint8_t t = px[static_cast<size_t>(j) * w + i];
      if (t != ui::kWhite) s.fill({x + i, y + j, 1, 1}, t);
    }
}

}  // namespace wx
