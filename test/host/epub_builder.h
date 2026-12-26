// Building EPUBs in the host tests, from strings: a ZIP writer whose
// entries are stored or deflated with fixed Huffman codes (a small LZ77 of
// its own, so lengths and distances are exercised), and a book made of
// chapters written here. Every text in the tests is the tests' own. Header
// only.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../../src/book/zip.h"

namespace epub_builder {

// Deflate's bits, least significant first.
class BitWriter {
 public:
  void bits(uint32_t v, int n) {
    for (int i = 0; i < n; ++i) {
      cur_ |= static_cast<uint8_t>(((v >> i) & 1) << used_);
      if (++used_ == 8) {
        out.push_back(cur_);
        cur_ = 0;
        used_ = 0;
      }
    }
  }
  // A Huffman code, its first bit first.
  void code(uint32_t c, int len) {
    for (int i = len - 1; i >= 0; --i) bits((c >> i) & 1, 1);
  }
  void flush() {
    if (used_) out.push_back(cur_);
    cur_ = 0;
    used_ = 0;
  }
  std::vector<uint8_t> out;

 private:
  uint8_t cur_ = 0;
  int used_ = 0;
};

inline void fixedLiteral(BitWriter& w, int v) {
  if (v < 144) {
    w.code(0x30 + v, 8);
  } else if (v < 256) {
    w.code(0x190 + v - 144, 9);
  } else if (v < 280) {
    w.code(v - 256, 7);
  } else {
    w.code(0xC0 + v - 280, 8);
  }
}

// One fixed-Huffman block, the last: greedy matches of 3 to 258 bytes up to
// 32 KB back.
inline std::vector<uint8_t> deflateFixed(const std::string& data) {
  static const int kLenBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                   31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static const int kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const int kDistBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
  static const int kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
  BitWriter w;
  w.bits(1, 1);  // last
  w.bits(1, 2);  // fixed
  const size_t n = data.size();
  size_t i = 0;
  while (i < n) {
    size_t bestLen = 0, bestDist = 0;
    const size_t from = i > 32768 ? i - 32768 : 0;
    for (size_t j = from; j < i; ++j) {
      size_t l = 0;
      while (l < 258 && i + l < n && data[j + l] == data[i + l]) ++l;
      if (l > bestLen) {
        bestLen = l;
        bestDist = i - j;
      }
    }
    if (bestLen >= 3) {
      int li = 28;
      while (kLenBase[li] > static_cast<int>(bestLen)) --li;
      fixedLiteral(w, 257 + li);
      w.bits(static_cast<uint32_t>(bestLen - static_cast<size_t>(kLenBase[li])), kLenExtra[li]);
      int di = 29;
      while (kDistBase[di] > static_cast<int>(bestDist)) --di;
      w.code(static_cast<uint32_t>(di), 5);
      w.bits(static_cast<uint32_t>(bestDist - static_cast<size_t>(kDistBase[di])), kDistExtra[di]);
      i += bestLen;
    } else {
      fixedLiteral(w, static_cast<unsigned char>(data[i]));
      ++i;
    }
  }
  fixedLiteral(w, 256);
  w.flush();
  return w.out;
}

class ZipWriter {
 public:
  // method 0 (stored) or 8 (deflate, fixed codes).
  void add(const std::string& name, const std::string& data, int method = 8) {
    Entry e;
    e.name = name;
    e.method = method;
    e.size = static_cast<uint32_t>(data.size());
    e.crc = book::crc32(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    std::vector<uint8_t> body = method == 8 ? deflateFixed(data) : std::vector<uint8_t>(data.begin(), data.end());
    e.compressed = static_cast<uint32_t>(body.size());
    e.offset = static_cast<uint32_t>(out_.size());
    u32(out_, 0x04034b50);
    u16(out_, 20);
    u16(out_, 0);
    u16(out_, static_cast<uint16_t>(method));
    u16(out_, 0);
    u16(out_, 0);
    u32(out_, e.crc);
    u32(out_, e.compressed);
    u32(out_, e.size);
    u16(out_, static_cast<uint16_t>(name.size()));
    u16(out_, 0);
    out_.insert(out_.end(), name.begin(), name.end());
    out_.insert(out_.end(), body.begin(), body.end());
    entries_.push_back(e);
  }
  std::vector<uint8_t> finish() {
    std::vector<uint8_t> z = out_;
    const uint32_t dirAt = static_cast<uint32_t>(z.size());
    for (const Entry& e : entries_) {
      u32(z, 0x02014b50);
      u16(z, 20);
      u16(z, 20);
      u16(z, 0);
      u16(z, static_cast<uint16_t>(e.method));
      u16(z, 0);
      u16(z, 0);
      u32(z, e.crc);
      u32(z, e.compressed);
      u32(z, e.size);
      u16(z, static_cast<uint16_t>(e.name.size()));
      u16(z, 0);
      u16(z, 0);
      u16(z, 0);
      u16(z, 0);
      u32(z, 0);
      u32(z, e.offset);
      z.insert(z.end(), e.name.begin(), e.name.end());
    }
    const uint32_t dirSize = static_cast<uint32_t>(z.size()) - dirAt;
    u32(z, 0x06054b50);
    u16(z, 0);
    u16(z, 0);
    u16(z, static_cast<uint16_t>(entries_.size()));
    u16(z, static_cast<uint16_t>(entries_.size()));
    u32(z, dirSize);
    u32(z, dirAt);
    u16(z, 0);
    return z;
  }

 private:
  struct Entry {
    std::string name;
    int method = 8;
    uint32_t crc = 0, size = 0, compressed = 0, offset = 0;
  };
  static void u16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back(static_cast<uint8_t>(x));
    v.push_back(static_cast<uint8_t>(x >> 8));
  }
  static void u32(std::vector<uint8_t>& v, uint32_t x) {
    u16(v, static_cast<uint16_t>(x));
    u16(v, static_cast<uint16_t>(x >> 16));
  }
  std::vector<uint8_t> out_;
  std::vector<Entry> entries_;
};

// A chapter's XHTML around `body`.
inline std::string xhtml(const std::string& title, const std::string& body) {
  return "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE html>\n"
         "<html xmlns=\"http://www.w3.org/1999/xhtml\" xmlns:epub=\"http://www.idpf.org/2007/ops\">\n"
         "<head><title>" + title + "</title><style>p { text-indent: 1em; }</style></head>\n<body>\n" + body +
         "\n</body>\n</html>\n";
}

// A book: its chapters' titles and XHTML bodies, an EPUB 3 navigation
// document and an EPUB 2 NCX listing them, in OEBPS/.
struct BookSpec {
  std::string title = "The Lamp Keeper's Log";
  std::string author = "A. Placeholder";
  std::vector<std::pair<std::string, std::string>> chapters;  // title, body
  bool nav = true, ncx = true;
  // The navigation document's entries, each a title and the chapter it is
  // in (from 0), where they are not the chapters.
  std::vector<std::pair<std::string, int>> entries = {};
  int method = 8;
  // A cover picture (its bytes, stored), and the way the OPF names it:
  // EPUB 2's <meta name="cover">, EPUB 3's cover-image property, or a
  // cover page the <guide> points at.
  enum class Cover { None, Meta, CoverImage, Guide };
  Cover coverWay = Cover::None;
  std::string cover;
  std::string coverFile = "images/cover.jpg", coverType = "image/jpeg";
  // More files in OEBPS/ (pictures in the text): a path, its bytes, and
  // how it is packed (0 stored, 8 deflated).
  struct File {
    std::string path, bytes;
    int method = 0;
  };
  std::vector<File> files = {};
};

inline std::vector<uint8_t> makeEpub(const BookSpec& b) {
  ZipWriter z;
  z.add("mimetype", "application/epub+zip", 0);
  z.add("META-INF/container.xml",
        "<?xml version=\"1.0\"?>\n<container version=\"1.0\" "
        "xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">\n<rootfiles>\n"
        "<rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/>\n"
        "</rootfiles>\n</container>\n",
        b.method);
  std::string manifest, spine, navList, ncxPoints;
  for (size_t i = 0; i < b.chapters.size(); ++i) {
    const std::string id = "ch" + std::to_string(i + 1);
    const std::string file = "text/" + id + ".xhtml";
    manifest += "<item id=\"" + id + "\" href=\"" + file + "\" media-type=\"application/xhtml+xml\"/>\n";
    spine += "<itemref idref=\"" + id + "\"/>\n";
    if (b.entries.empty()) navList += "<li><a href=\"" + file + "\">" + b.chapters[i].first + "</a></li>\n";
    ncxPoints += "<navPoint id=\"np" + std::to_string(i + 1) + "\"><navLabel><text>" + b.chapters[i].first +
                 "</text></navLabel><content src=\"" + file + "\"/></navPoint>\n";
    z.add("OEBPS/" + file, xhtml(b.chapters[i].first, b.chapters[i].second), b.method);
  }
  for (size_t i = 0; i < b.entries.size(); ++i)
    navList += "<li><a href=\"text/ch" + std::to_string(b.entries[i].second + 1) + ".xhtml#e" + std::to_string(i) + "\">" +
               b.entries[i].first + "</a></li>\n";
  std::string coverMeta, guide;
  if (b.coverWay != BookSpec::Cover::None) {
    const bool image3 = b.coverWay == BookSpec::Cover::CoverImage;
    manifest += "<item id=\"cover-img\" href=\"" + b.coverFile + "\" media-type=\"" + b.coverType + "\"" +
                (image3 ? " properties=\"cover-image\"" : "") + "/>\n";
    z.add("OEBPS/" + b.coverFile, b.cover, 0);
    if (b.coverWay == BookSpec::Cover::Meta) coverMeta = "<meta name=\"cover\" content=\"cover-img\"/>\n";
    if (b.coverWay == BookSpec::Cover::Guide) {
      manifest += "<item id=\"cover-page\" href=\"text/cover.xhtml\" media-type=\"application/xhtml+xml\"/>\n";
      z.add("OEBPS/text/cover.xhtml", xhtml("Cover", "<div><img src=\"../" + b.coverFile + "\" alt=\"\"/></div>"),
            b.method);
      guide = "<guide>\n<reference type=\"cover\" title=\"Cover\" href=\"text/cover.xhtml\"/>\n</guide>\n";
    }
  }
  for (size_t i = 0; i < b.files.size(); ++i) {
    manifest += "<item id=\"f" + std::to_string(i) + "\" href=\"" + b.files[i].path + "\" media-type=\"image/png\"/>\n";
    z.add("OEBPS/" + b.files[i].path, b.files[i].bytes, b.files[i].method);
  }
  if (b.nav) manifest += "<item id=\"nav\" href=\"nav.xhtml\" properties=\"nav\" media-type=\"application/xhtml+xml\"/>\n";
  if (b.ncx) manifest += "<item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>\n";
  z.add("OEBPS/content.opf",
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\">\n"
        "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n<dc:title>" + b.title + "</dc:title>\n<dc:creator>" +
            b.author + "</dc:creator>\n<dc:language>en</dc:language>\n" + coverMeta + "</metadata>\n<manifest>\n" + manifest +
            "</manifest>\n<spine" + (b.ncx ? " toc=\"ncx\"" : "") + ">\n" + spine + "</spine>\n" + guide + "</package>\n",
        b.method);
  if (b.nav)
    z.add("OEBPS/nav.xhtml",
          xhtml("Contents", "<nav epub:type=\"toc\"><h1>Contents</h1><ol>\n" + navList + "</ol></nav>"), b.method);
  if (b.ncx)
    z.add("OEBPS/toc.ncx",
          "<?xml version=\"1.0\"?>\n<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\">\n"
          "<navMap>\n" + ncxPoints + "</navMap>\n</ncx>\n",
          b.method);
  return z.finish();
}

}  // namespace epub_builder
