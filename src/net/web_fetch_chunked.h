// ChunkedDecoder::feed (web_fetch.h), a template over where the data goes.
// Included by web_fetch.h.
#pragma once

#include <cstddef>
#include <cstdint>

namespace net {

template <class Out>
ChunkedDecoder::Result ChunkedDecoder::feed(const uint8_t* in, size_t len, size_t& used, Out&& out) {
  size_t i = 0;
  auto sizeLineEnd = [&]() {
    if (digits_ == 0) return false;
    state_ = remaining_ == 0 ? State::Trailer : State::Data;
    lineBytes_ = 0;
    return true;
  };
  while (i < len && state_ != State::Done) {
    const uint8_t c = in[i];
    switch (state_) {
      case State::Size: {
        int v = -1;
        if (c >= '0' && c <= '9') v = c - '0';
        if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        if (v >= 0) {
          // 15 hex digits is past any body this would take.
          if (++digits_ > 15) return Result::Bad;
          remaining_ = remaining_ * 16 + static_cast<uint64_t>(v);
        } else if (c == ';' || c == ' ' || c == '\t') {
          state_ = State::Extension;
        } else if (c == '\r') {
          state_ = State::SizeLf;
        } else if (c == '\n') {
          if (!sizeLineEnd()) return Result::Bad;
        } else {
          return Result::Bad;
        }
        ++i;
        break;
      }
      case State::Extension:
        if (c == '\r') state_ = State::SizeLf;
        if (c == '\n' && !sizeLineEnd()) return Result::Bad;
        ++i;
        break;
      case State::SizeLf:
        if (c != '\n' || !sizeLineEnd()) return Result::Bad;
        ++i;
        break;
      case State::Data: {
        const size_t n = remaining_ < len - i ? static_cast<size_t>(remaining_) : len - i;
        if (!out(in + i, n)) return Result::Bad;
        i += n;
        remaining_ -= n;
        if (remaining_ == 0) state_ = State::DataCr;
        break;
      }
      case State::DataCr:
        if (c == '\r') {
          state_ = State::DataLf;
        } else if (c == '\n') {
          state_ = State::Size;
          digits_ = 0;
        } else {
          return Result::Bad;
        }
        ++i;
        break;
      case State::DataLf:
        if (c != '\n') return Result::Bad;
        state_ = State::Size;
        digits_ = 0;
        ++i;
        break;
      case State::Trailer:
        if (c == '\r') {
          state_ = State::TrailerLf;
        } else if (c == '\n') {
          if (lineBytes_ == 0) state_ = State::Done;
          lineBytes_ = 0;
        } else {
          ++lineBytes_;
        }
        ++i;
        break;
      case State::TrailerLf:
        if (c != '\n') return Result::Bad;
        state_ = lineBytes_ == 0 ? State::Done : State::Trailer;
        lineBytes_ = 0;
        ++i;
        break;
      case State::Done:
        break;
    }
  }
  used = i;
  return state_ == State::Done ? Result::Done : Result::More;
}

}  // namespace net
