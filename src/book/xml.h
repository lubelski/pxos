// A forgiving reader of XML and XHTML, for an EPUB's container, package,
// table of contents and chapters (docs/reader.md). Original code for this
// project. Pure C++.
//
// It walks a buffer one piece at a time: a start tag (with its attributes
// as written, read on demand), an end tag, or text between tags. Comments,
// processing instructions and the doctype are skipped; CDATA is text. It
// checks nothing a book could get wrong: an unclosed tag ends the input,
// and tags that do not nest are passed on as they come, for the caller to
// make what sense it can.
//
// Text is decoded from UTF-8 with the entities of XML and HTML 4 by name
// (&amp; &eacute; &mdash; ...) and by number (&#233; &#xE9;). A byte that
// is not UTF-8 is taken as Latin-1 (and the C1 range as Windows-1252),
// which is what a book that is not UTF-8 nearly always is.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace book {

struct XmlToken {
  enum class Kind : uint8_t { StartTag, EndTag, Text, End };
  Kind kind = Kind::End;
  std::string_view name;   // a tag's name as written, "dc:title"
  std::string_view attrs;  // a start tag's attributes, as written
  std::string_view text;   // Text: raw, entities not yet decoded
  bool selfClosing = false;
  bool cdata = false;      // Text from a CDATA section: no entities in it
};

class XmlReader {
 public:
  XmlReader(const char* data, size_t len) : p_(data), end_(data + len) {}
  explicit XmlReader(std::string_view s) : XmlReader(s.data(), s.size()) {}
  // The next piece; Kind::End at the end.
  XmlToken next();

 private:
  const char* p_;
  const char* end_;
};

// A name without its namespace prefix: "dc:title" is "title".
std::string_view localName(std::string_view name);
// ASCII letters compared without case.
bool sameName(std::string_view a, std::string_view b);
// The attribute `name` (its local name, without case) of a start tag's
// attributes, decoded, in `out`. False when it is not there.
bool attr(std::string_view attrs, std::string_view name, std::string& out);

// Appends `raw` to `out`, decoded: entities, and bytes that are not UTF-8
// (above). With `collapse`, each run of spaces, tabs and line ends is one
// space, as HTML shows text; `out`'s last byte counts as the run's start,
// so text appended in pieces collapses across them.
template <class String>
void appendText(String& out, std::string_view raw, bool collapse, bool entities = true);

// One character's UTF-8 bytes appended to `out`.
template <class String>
void appendUtf8(String& out, uint32_t c);

// Decodes `raw` (entities, not UTF-8 bytes) into a std::string, with spaces
// collapsed and trimmed: for titles and names.
std::string plainText(std::string_view raw);

}  // namespace book

#include "xml_text.h"
