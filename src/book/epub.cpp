#include "epub.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../picture/picture.h"
#include "xml.h"

namespace book {

namespace {

using Kind = XmlToken::Kind;

bool is(std::string_view name, const char* what) { return sameName(localName(name), what); }

bool oneOf(std::string_view name, const char* const* list) {
  for (const char* const* p = list; *p; ++p)
    if (sameName(name, *p)) return true;
  return false;
}

// Elements whose start and end each end a block.
constexpr const char* kBlockTags[] = {
    "p",       "div",     "h1",     "h2",      "h3",         "h4",   "h5",     "h6",     "li",      "ul",
    "ol",      "dl",      "dt",     "dd",      "blockquote", "pre",  "hr",     "table",  "tr",      "thead",
    "tbody",   "tfoot",   "caption", "section", "article",   "header", "footer", "aside", "nav",     "figure",
    "figcaption", "address", "main", "body",   "html",       "center", "details", "summary", "hgroup", nullptr};
// Elements whose content is not text to read.
constexpr const char* kSkipTags[] = {"head", "script", "style", "svg", "math", "title", "noscript", "rp", nullptr};

int headingLevel(std::string_view name) {
  if (name.size() == 2 && (name[0] == 'h' || name[0] == 'H') && name[1] >= '1' && name[1] <= '6') return name[1] - '0';
  return 0;
}

constexpr const char* kNoText = "(This part of the book has no text.)";
// The most pictures in a chapter whose sizes are read; any after are shown
// by their alt text. Each costs a read of the card as the chapter opens.
constexpr size_t kMaxChapterPictures = 400;
constexpr const char* kNoMemory = "There is not enough memory to open this book.";

}  // namespace

void parseChapter(std::string_view xhtml, Chapter& out) {
  out.clear();
  XmlReader r(xhtml);
  size_t blockStart = 0;
  int heading = 0;       // the open heading's level
  bool item = false;     // the block began with a list item's marker
  std::string marker;    // a list item's marker, waiting for its first text
  int pre = 0;           // open <pre> elements
  int quote = 0;         // open <blockquote> elements
  std::string skipName;  // the element being skipped, and how deep
  int skipDepth = 0;
  struct List {
    bool ordered;
    int next;
  };
  std::vector<List> lists;
  std::string piece;
  bool svgPictured = false;  // the SVG being skipped gave its picture

  auto flush = [&]() {
    while (out.text.size() > blockStart && (out.text.back() == ' ' || out.text.back() == '\n')) out.text.pop_back();
    if (out.text.size() > blockStart) {
      Block b;
      b.kind = heading ? BlockKind::Heading : item ? BlockKind::ListItem : BlockKind::Paragraph;
      b.level = static_cast<uint8_t>(heading);
      b.quote = static_cast<uint8_t>(quote > 255 ? 255 : quote);
      b.start = static_cast<uint32_t>(blockStart);
      b.len = static_cast<uint32_t>(out.text.size() - blockStart);
      out.blocks.push_back(b);
    }
    blockStart = out.text.size();
    item = false;
  };

  // A picture: a block of its own, as CrossPoint Reader makes one, with
  // the text before it a block too, and any after it another.
  auto picture = [&](std::string_view attrs) {
    std::string src, alt;
    if (!attr(attrs, "src", src) && !attr(attrs, "href", src)) return;
    if (src.empty()) return;
    attr(attrs, "alt", alt);
    flush();
    std::string a;
    appendText(a, alt, true);
    while (!a.empty() && a.back() == ' ') a.pop_back();
    const size_t lead = a.find_first_not_of(' ');
    out.text.append(lead == std::string::npos ? std::string(kNoAltText) : a.substr(lead));
    Block b;
    b.kind = BlockKind::Picture;
    b.quote = static_cast<uint8_t>(quote > 255 ? 255 : quote);
    b.start = static_cast<uint32_t>(blockStart);
    b.len = static_cast<uint32_t>(out.text.size() - blockStart);
    out.blocks.push_back(b);
    Picture p;
    p.srcStart = static_cast<uint32_t>(out.sources.size());
    p.srcLen = static_cast<uint32_t>(src.size());
    out.sources.append(src);
    out.pictures.push_back(p);
    blockStart = out.text.size();
  };

  for (XmlToken t = r.next(); t.kind != Kind::End; t = r.next()) {
    if (skipDepth > 0) {
      // An SVG's first <image>, as a cover page or a plate wraps its
      // picture to scale it: the picture, and the rest of the SVG nothing.
      if (t.kind == Kind::StartTag && !svgPictured && sameName(skipName, "svg") && is(t.name, "image")) {
        picture(t.attrs);
        svgPictured = true;
      }
      if (t.kind == Kind::StartTag && !t.selfClosing && sameName(localName(t.name), skipName)) ++skipDepth;
      if (t.kind == Kind::EndTag && sameName(localName(t.name), skipName)) --skipDepth;
      continue;
    }
    if (t.kind == Kind::Text) {
      piece.assign("x");  // so a leading space is kept, then dropped below
      if (pre > 0) {
        appendText(piece, t.text, false, !t.cdata);
      } else {
        appendText(piece, t.text, true, !t.cdata);
      }
      piece.erase(0, 1);
      for (char& c : piece)
        if (c == '\t') c = ' ';
      const bool empty = out.text.size() == blockStart;
      size_t from = 0;
      // A block starts with its first letter; a space after a space or a
      // line break is one too many.
      if (empty || out.text.back() == ' ' || out.text.back() == '\n')
        while (from < piece.size() && piece[from] == ' ') ++from;
      if (from >= piece.size()) continue;
      if (empty && !marker.empty()) {
        out.text.append(marker);
        marker.clear();
        item = true;
      }
      out.text.append(piece, from, std::string::npos);
      continue;
    }
    const std::string_view name = localName(t.name);
    if (t.kind == Kind::StartTag && oneOf(name, kSkipTags)) {
      if (!t.selfClosing) {
        skipName.assign(name);
        skipDepth = 1;
        svgPictured = false;
      }
      continue;
    }
    if (t.kind == Kind::StartTag && sameName(name, "img")) {
      picture(t.attrs);
      continue;
    }
    if (sameName(name, "br")) {
      if (t.kind == Kind::StartTag && out.text.size() > blockStart) {
        while (out.text.size() > blockStart && out.text.back() == ' ') out.text.pop_back();
        out.text.push_back('\n');
      }
      continue;
    }
    if (sameName(name, "td") || sameName(name, "th")) {
      // Cells side by side, a space apart.
      if (out.text.size() > blockStart && out.text.back() != ' ' && out.text.back() != '\n') out.text.push_back(' ');
      continue;
    }
    if (!oneOf(name, kBlockTags)) continue;  // inline: its text flows on
    flush();
    const bool start = t.kind == Kind::StartTag;
    const int level = headingLevel(name);
    if (level) heading = start && !t.selfClosing ? level : 0;
    if (sameName(name, "pre") && !t.selfClosing) pre = start ? pre + 1 : (pre > 0 ? pre - 1 : 0);
    if (sameName(name, "blockquote") && !t.selfClosing) quote = start ? quote + 1 : (quote > 0 ? quote - 1 : 0);
    if (sameName(name, "ul") || sameName(name, "ol")) {
      if (start && !t.selfClosing) {
        lists.push_back({sameName(name, "ol"), 1});
        std::string v;
        if (lists.back().ordered && attr(t.attrs, "start", v)) lists.back().next = std::atoi(v.c_str());
      } else if (!start && !lists.empty()) {
        lists.pop_back();
      }
    }
    if (sameName(name, "li")) {
      if (start && !t.selfClosing) {
        if (!lists.empty() && lists.back().ordered) {
          marker = std::to_string(lists.back().next++) + ". ";
        } else {
          marker = "• ";
        }
      } else {
        marker.clear();
      }
    }
  }
  flush();
  if (out.blocks.empty()) {
    out.text.assign(kNoText);
    Block b;
    b.len = static_cast<uint32_t>(out.text.size());
    out.blocks.push_back(b);
  }
}

std::string resolvePath(const std::string& base, const std::string& href) {
  std::string h = href.substr(0, href.find_first_of("#?"));
  // %XX, as a URL writes a space or a letter outside ASCII.
  std::string decoded;
  for (size_t i = 0; i < h.size(); ++i) {
    if (h[i] == '%' && i + 2 < h.size()) {
      auto hex = [](char c) {
        return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
      };
      const int a = hex(h[i + 1]), b = hex(h[i + 2]);
      if (a >= 0 && b >= 0) {
        decoded.push_back(static_cast<char>(a * 16 + b));
        i += 2;
        continue;
      }
    }
    decoded.push_back(h[i]);
  }
  std::string joined;
  if (!decoded.empty() && decoded[0] == '/') {
    joined = decoded.substr(1);
  } else {
    const size_t slash = base.rfind('/');
    joined = (slash == std::string::npos ? std::string() : base.substr(0, slash + 1)) + decoded;
  }
  std::vector<std::string> parts;
  size_t at = 0;
  while (at <= joined.size()) {
    size_t e = joined.find('/', at);
    if (e == std::string::npos) e = joined.size();
    const std::string part = joined.substr(at, e - at);
    if (part == "..") {
      if (!parts.empty()) parts.pop_back();
    } else if (!part.empty() && part != ".") {
      parts.push_back(part);
    }
    at = e + 1;
  }
  std::string out;
  for (size_t i = 0; i < parts.size(); ++i) {
    if (i) out += '/';
    out += parts[i];
  }
  return out;
}

bool Book::fail(const char* code, const char* sentence) {
  errorCode_ = code;
  error_ = sentence;
  return false;
}

bool Book::open(Source& src) {
  title_.clear();
  author_.clear();
  spine_.clear();
  navPath_.clear();
  ncxPath_.clear();
  contents_.clear();
  contentsRead_ = false;
  coverPath_.clear();
  coverPage_.clear();
  coverSource_ = "none";
  coverRead_ = true;
  errorCode_ = "none";
  error_.clear();
  if (!zip_.open(src)) {
    switch (zip_.error()) {
      case ZipError::ReadFailed:
        return fail("read_failed", "The card could not be read.");
      case ZipError::NotZip:
        return fail("not_zip", "This file is not an EPUB book.");
      case ZipError::Zip64:
      case ZipError::TooMany:
        return fail("too_large", "This book is too large to open.");
      default:
        return fail("damaged", "This book is damaged.");
    }
  }
  store::Text buf;
  if (!zip_.extract("META-INF/container.xml", buf, 64 * 1024)) {
    if (zip_.error() == ZipError::NoMemory) return fail("no_memory", kNoMemory);
    return fail(zip_.error() == ZipError::ReadFailed ? "read_failed" : "no_container",
                zip_.error() == ZipError::ReadFailed ? "The card could not be read."
                                                     : "This file is not an EPUB book: it has no container.");
  }
  std::string opfPath;
  {
    XmlReader r(buf.data(), buf.size());
    for (XmlToken t = r.next(); t.kind != Kind::End && opfPath.empty(); t = r.next())
      if (t.kind == Kind::StartTag && is(t.name, "rootfile")) attr(t.attrs, "full-path", opfPath);
  }
  if (opfPath.empty()) return fail("no_package", "This book is damaged: it names no package.");
  opfPath = resolvePath("", opfPath);
  if (!zip_.extract(opfPath, buf, kMaxPackageBytes)) {
    if (zip_.error() == ZipError::TooLarge) return fail("too_large", "This book is too large to open.");
    if (zip_.error() == ZipError::ReadFailed) return fail("read_failed", "The card could not be read.");
    if (zip_.error() == ZipError::NoMemory) return fail("no_memory", kNoMemory);
    return fail("no_package", "This book is damaged: its package is missing.");
  }
  struct Item {
    std::string id, href, type, props;
  };
  std::vector<Item> items;
  std::vector<std::string> idrefs;
  std::string tocId, coverId, guideCover;
  {
    XmlReader r(buf.data(), buf.size());
    std::string* capture = nullptr;
    std::string_view captureEnd;
    std::string raw;
    for (XmlToken t = r.next(); t.kind != Kind::End; t = r.next()) {
      if (capture) {
        if (t.kind == Kind::Text) raw.append(t.text);
        if (t.kind == Kind::EndTag && sameName(localName(t.name), captureEnd)) {
          *capture = plainText(raw);
          capture = nullptr;
        }
        continue;
      }
      if (t.kind != Kind::StartTag) continue;
      const std::string_view name = localName(t.name);
      if ((sameName(name, "title") && title_.empty()) || (sameName(name, "creator") && author_.empty())) {
        if (t.selfClosing) continue;
        capture = sameName(name, "title") ? &title_ : &author_;
        captureEnd = sameName(name, "title") ? "title" : "creator";
        raw.clear();
      } else if (sameName(name, "item")) {
        Item it;
        attr(t.attrs, "id", it.id);
        std::string href;
        attr(t.attrs, "href", href);
        it.href = resolvePath(opfPath, href);
        attr(t.attrs, "media-type", it.type);
        attr(t.attrs, "properties", it.props);
        items.push_back(it);
      } else if (sameName(name, "spine")) {
        attr(t.attrs, "toc", tocId);
      } else if (sameName(name, "itemref")) {
        std::string id;
        if (attr(t.attrs, "idref", id)) idrefs.push_back(id);
      } else if (sameName(name, "meta") && coverId.empty()) {
        std::string metaName;
        if (attr(t.attrs, "name", metaName) && metaName == "cover") attr(t.attrs, "content", coverId);
      } else if (sameName(name, "reference") && guideCover.empty()) {
        std::string type, href;
        if (attr(t.attrs, "type", type) && (type == "cover" || type == "cover-page") && attr(t.attrs, "href", href))
          guideCover = resolvePath(opfPath, href);
      }
    }
  }
  buf.clear();
  buf.shrink_to_fit();
  for (const std::string& id : idrefs) {
    for (const Item& it : items) {
      if (it.id != id) continue;
      // The reading order's documents; anything else (a picture) is passed over.
      if (it.type.find("html") != std::string::npos || it.type.find("xml") != std::string::npos || it.type.empty())
        spine_.push_back(it.href);
      break;
    }
    if (static_cast<int>(spine_.size()) >= kMaxSpine) break;
  }
  for (const Item& it : items) {
    if (navPath_.empty() && (" " + it.props + " ").find(" nav ") != std::string::npos) navPath_ = it.href;
    if (!tocId.empty() && it.id == tocId) ncxPath_ = it.href;
  }
  if (ncxPath_.empty())
    for (const Item& it : items)
      if (it.type == "application/x-dtbncx+xml") {
        ncxPath_ = it.href;
        break;
      }
  // The cover: <meta name="cover">'s item when it is a picture, else the
  // item marked cover-image, else the guide's cover page, read later.
  for (const Item& it : items)
    if (!coverId.empty() && it.id == coverId && it.type.rfind("image/", 0) == 0) {
      coverPath_ = it.href;
      coverSource_ = "meta";
      break;
    }
  if (coverPath_.empty())
    for (const Item& it : items)
      if ((" " + it.props + " ").find(" cover-image ") != std::string::npos) {
        coverPath_ = it.href;
        coverSource_ = "cover-image";
        break;
      }
  if (coverPath_.empty()) coverPage_ = guideCover;
  coverRead_ = !coverPath_.empty() || coverPage_.empty();
  if (spine_.empty()) return fail("no_spine", "This book has no chapters to read.");
  // Protected: a chapter listed as encrypted (fonts alone may be, to
  // obfuscate them, and do not matter here).
  if (zip_.find("META-INF/encryption.xml") >= 0 && zip_.extract("META-INF/encryption.xml", buf, kMaxPackageBytes)) {
    XmlReader r(buf.data(), buf.size());
    for (XmlToken t = r.next(); t.kind != Kind::End; t = r.next()) {
      std::string uri;
      if (t.kind == Kind::StartTag && is(t.name, "CipherReference") && attr(t.attrs, "URI", uri) &&
          spineIndexOf(resolvePath("", uri)) >= 0)
        return fail("protected", "This book is protected (DRM) and can't be read here.");
    }
  }
  return true;
}

const std::string& Book::coverPath() {
  if (coverRead_) return coverPath_;
  coverRead_ = true;
  store::Text page;
  if (!zip_.extract(coverPage_, page, kMaxPackageBytes)) return coverPath_;
  XmlReader r(page.data(), page.size());
  for (XmlToken t = r.next(); t.kind != Kind::End; t = r.next()) {
    if (t.kind != Kind::StartTag) continue;
    const std::string_view name = localName(t.name);
    std::string src;
    if ((sameName(name, "img") && attr(t.attrs, "src", src)) ||
        (sameName(name, "image") && (attr(t.attrs, "xlink:href", src) || attr(t.attrs, "href", src)))) {
      coverPath_ = resolvePath(coverPage_, src);
      coverSource_ = "guide";
      break;
    }
  }
  return coverPath_;
}

bool Book::readFile(const std::string& path, store::Text& out, size_t maxBytes) {
  out.clear();
  return !path.empty() && zip_.extract(path, out, maxBytes);
}

bool Book::fileEntry(const std::string& path, ZipEntry& out) const {
  const int i = path.empty() ? -1 : zip_.find(path);
  if (i < 0) return false;
  out = zip_.entry(i);
  return true;
}

int Book::spineIndexOf(const std::string& path) const {
  for (size_t i = 0; i < spine_.size(); ++i)
    if (spine_[i] == path) return static_cast<int>(i);
  return -1;
}

const std::vector<ContentsEntry>& Book::contents() {
  if (contentsRead_) return contents_;
  contentsRead_ = true;
  if (!navPath_.empty()) readNav(navPath_);
  if (contents_.empty() && !ncxPath_.empty()) readNcx(ncxPath_);
  return contents_;
}

void Book::readNav(const std::string& path) {
  store::Text buf;
  if (!zip_.extract(path, buf, kMaxPackageBytes)) return;
  // The nav whose epub:type is toc; failing one, the first nav.
  for (int pass = 0; pass < 2 && contents_.empty(); ++pass) {
    XmlReader r(buf.data(), buf.size());
    int navDepth = 0, ol = 0;
    bool inLink = false;
    std::string href, raw;
    for (XmlToken t = r.next(); t.kind != Kind::End; t = r.next()) {
      const std::string_view name = localName(t.name);
      if (navDepth == 0) {
        if (t.kind == Kind::StartTag && sameName(name, "nav") && !t.selfClosing) {
          std::string type;
          attr(t.attrs, "epub:type", type);
          if (pass == 1 || (" " + type + " ").find(" toc ") != std::string::npos) navDepth = 1;
        }
        continue;
      }
      if (t.kind == Kind::StartTag && sameName(name, "nav") && !t.selfClosing) ++navDepth;
      if (t.kind == Kind::EndTag && sameName(name, "nav") && --navDepth == 0) break;
      if (sameName(name, "ol") && !t.selfClosing) ol += t.kind == Kind::StartTag ? 1 : (ol > 0 ? -1 : 0);
      if (t.kind == Kind::StartTag && sameName(name, "a") && !t.selfClosing) {
        inLink = true;
        href.clear();
        raw.clear();
        attr(t.attrs, "href", href);
      } else if (t.kind == Kind::Text && inLink) {
        raw.append(t.text);
      } else if (t.kind == Kind::EndTag && sameName(name, "a") && inLink) {
        inLink = false;
        const int spine = spineIndexOf(resolvePath(path, href));
        std::string title = plainText(raw);
        if (spine >= 0 && !title.empty() && static_cast<int>(contents_.size()) < kMaxContents)
          contents_.push_back({title, spine, ol > 0 ? ol - 1 : 0});
      }
    }
  }
}

void Book::readNcx(const std::string& path) {
  store::Text buf;
  if (!zip_.extract(path, buf, kMaxPackageBytes)) return;
  XmlReader r(buf.data(), buf.size());
  int depth = 0;
  bool inLabel = false, inText = false;
  std::string raw, title;
  for (XmlToken t = r.next(); t.kind != Kind::End; t = r.next()) {
    const std::string_view name = localName(t.name);
    if (sameName(name, "navPoint") && !t.selfClosing) {
      depth += t.kind == Kind::StartTag ? 1 : (depth > 0 ? -1 : 0);
      title.clear();
      continue;
    }
    if (depth == 0) continue;
    if (sameName(name, "navLabel") && !t.selfClosing) inLabel = t.kind == Kind::StartTag;
    if (inLabel && sameName(name, "text") && !t.selfClosing) {
      inText = t.kind == Kind::StartTag;
      if (inText) raw.clear();
      if (!inText) title = plainText(raw);
      continue;
    }
    if (t.kind == Kind::Text && inText) raw.append(t.text);
    if (t.kind == Kind::StartTag && sameName(name, "content")) {
      std::string src;
      attr(t.attrs, "src", src);
      const int spine = spineIndexOf(resolvePath(path, src));
      if (spine >= 0 && !title.empty() && static_cast<int>(contents_.size()) < kMaxContents)
        contents_.push_back({title, spine, depth - 1});
    }
  }
}

uint32_t Book::chapterBytes(int i) const {
  if (i < 0 || i >= spineCount()) return 0;
  const int z = zip_.find(spine_[static_cast<size_t>(i)]);
  return z < 0 ? 0 : zip_.entry(z).size;
}

bool Book::loadChapter(int i, Chapter& out) {
  out.clear();
  if (i < 0 || i >= spineCount()) return fail("no_chapter", "This book has no such chapter.");
  store::Text xhtml;
  if (!zip_.extract(spine_[static_cast<size_t>(i)], xhtml, kMaxChapterBytes)) {
    switch (zip_.error()) {
      case ZipError::TooLarge: {
        const int z = zip_.find(spine_[static_cast<size_t>(i)]);
        char s[120];
        std::snprintf(s, sizeof(s), "This chapter is too large to open: %u KB, and the most is %u KB.",
                      static_cast<unsigned>((zip_.entry(z).size + 1023) / 1024),
                      static_cast<unsigned>(kMaxChapterBytes / 1024));
        errorCode_ = "chapter_too_large";
        error_ = s;
        return false;
      }
      case ZipError::ReadFailed:
        return fail("read_failed", "The card could not be read.");
      case ZipError::NoMemory:
        return fail("no_memory", kNoMemory);
      case ZipError::Missing:
        return fail("chapter_missing", "This book is damaged: a chapter is missing.");
      case ZipError::Encrypted:
        return fail("protected", "This book is protected (DRM) and can't be read here.");
      default:
        return fail("chapter_damaged", "This book is damaged: a chapter does not read.");
    }
  }
  parseChapter(std::string_view(xhtml.data(), xhtml.size()), out);
  measurePictures(i, out);
  return true;
}

void Book::measurePictures(int spine, Chapter& c) {
  pictureBytesRead_ = 0;
  if (c.pictures.empty()) return;
  store::Text paths;
  store::Text head;
  for (size_t i = 0; i < c.pictures.size(); ++i) {
    const std::string path = resolvePath(spine_[static_cast<size_t>(spine)], std::string(c.source(i)));
    Picture& p = c.pictures[i];
    p.srcStart = static_cast<uint32_t>(paths.size());
    p.srcLen = static_cast<uint32_t>(path.size());
    paths.append(path);
    if (i >= kMaxChapterPictures) continue;
    const int z = zip_.find(path);
    if (z < 0 || zip_.entry(z).size > kMaxPictureBytes) continue;
    for (const size_t want : {size_t{8 * 1024}, size_t{128 * 1024}}) {
      if (!zip_.extractStart(z, head, want)) break;
      pictureBytesRead_ += static_cast<uint32_t>(head.size());
      int w = 0, h = 0;
      picture::Format f = picture::Format::Unknown;
      const picture::Result r =
          picture::measure(reinterpret_cast<const uint8_t*>(head.data()), head.size(), w, h, f);
      if (r == picture::Result::Ok) {
        p.width = static_cast<uint16_t>(w);
        p.height = static_cast<uint16_t>(h);
        break;
      }
      if (r != picture::Result::Short || head.size() >= zip_.entry(z).size) break;
    }
  }
  c.sources.swap(paths);
}

}  // namespace book
