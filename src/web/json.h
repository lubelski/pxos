// A JSON reader for the answers web APIs send (docs/instapaper.md): it
// pulls one value at a time out of a text already in memory, the body a
// fetch left in PSRAM (net/web_fetch.h), and copies nothing it is not asked
// for. Pure C++, written for this project, no recursion: a value is walked
// with a loop and a small stack of bits, so no function's frame grows with
// the text's nesting (each is held to 1 KB on the device).
//
// How it is used: enterObject(), then member() for each key until it says
// false, reading or skip()ping each member's value before asking for the
// next; arrays the same with enterArray() and element(). Keys the caller
// does not know are skipped, so a field the API adds later does no harm.
//
// Strings are decoded: every escape JSON has, \uXXXX among them, with a
// surrogate pair joined into one character, all written as UTF-8. A lone
// surrogate, and \u0000 (which would end a C string), become U+FFFD. Bytes
// that are not escapes are passed through as they came. Three ways out:
//   - readString(): into a std::string, cut at `max` on a character's edge,
//     for short fields (a title, a URL);
//   - readStringTo(): in pieces to a function, runs of plain text straight
//     from the source, for writing a long string to a file;
//   - readStringInPlace(): over the source itself, which decoding never
//     outgrows (an escape is always longer than what it stands for), for a
//     long string kept in memory with no second copy: an article's body of
//     hundreds of KB stays in the fetch's own buffer.
// Numbers: integers into int64_t, any number into a double. true, false,
// null. Anything that is not JSON stops the reader: ok() turns false and
// every later call fails.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace json {

enum class Type : uint8_t { Object, Array, String, Number, Bool, Null, End, Bad };

// How deep objects and arrays may nest: deeper text is refused.
constexpr int kMaxDepth = 64;
// A key longer than this is cut (no API this reads has one).
constexpr size_t kKeyMax = 63;

class Reader {
 public:
  Reader(const char* text, size_t len) : p_(text), end_(text + len), text_(text) {}
  // Over text it may write: readStringInPlace() decodes into it.
  Reader(char* text, size_t len) : p_(text), end_(text + len), text_(text), writable_(text) {}
  explicit Reader(std::string_view text) : Reader(text.data(), text.size()) {}

  // The next value's type, without taking it. End when there is none (the
  // text's end, or a container's), Bad when the text is not JSON.
  Type peek();

  // An object's '{'. False when the next value is not an object.
  bool enterObject();
  // The object's next member: its key in `key` (valid until the next call),
  // its value next to read. False at the object's '}', which is taken, or
  // when the text is bad (ok() says which).
  bool member(std::string_view& key);
  // An array's '['.
  bool enterArray();
  // True when another element follows, next to read; false at the array's
  // ']', which is taken, or when the text is bad.
  bool element();

  bool readString(std::string& out, size_t max = SIZE_MAX);
  // `sink` gets the decoded string in pieces; false from it stops the read
  // (and the reader: ok() turns false).
  using Sink = bool (*)(void* ctx, const char* bytes, size_t len);
  bool readStringTo(Sink sink, void* ctx);
  // Only for a reader made over writable text: the string decoded into the
  // text at its own place, `out` pointing at it, `len` its bytes.
  bool readStringInPlace(char*& out, size_t& len);

  // An integer (a number with a fraction or exponent reads when its value
  // is whole), within int64_t's range.
  bool readInt(int64_t& out);
  bool readNumber(double& out);
  bool readBool(bool& out);
  bool readNull();
  // Any value, whatever it holds.
  bool skip();

  bool ok() const { return ok_; }
  // Where the reader is, in bytes from the text's start.
  size_t offset() const { return static_cast<size_t>(p_ - text_); }

 private:
  void space();
  bool fail() { return ok_ = false; }
  bool push(bool object);
  bool next(char close);  // the separator before a member or an element
  bool decode(Sink sink, void* ctx);
  bool scanNumber(const char*& start, size_t& len, bool& whole);

  const char* p_;
  const char* end_;
  const char* text_;
  char* writable_ = nullptr;
  bool ok_ = true;
  int depth_ = 0;
  uint64_t objects_ = 0;  // bit d: container d is an object
  uint64_t firsts_ = 0;   // bit d: container d has had no member yet
  char key_[kKeyMax + 1] = {};
};

}  // namespace json
