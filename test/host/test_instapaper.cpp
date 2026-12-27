// Host tests for Instapaper's side (src/web/instapaper.h) and the JSON
// reader under it (src/web/json.h): every escape, surrogate pairs, nesting,
// unknown fields skipped, bad text refused, the three ways a string comes
// out (in place among them, for an article's body); the token read from
// what was typed or saved on the card, kept in one store, the card's file
// removed only once it is kept, and nothing kept from a file that is not a
// token; the answers of /me, /bookmarks and /parse in the documented
// shapes; and how a check's end reads. The token is the placeholder
// "test-token-not-real" throughout.
//
// Build and run: scripts/host_test.sh

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../src/web/instapaper.h"
#include "../../src/web/json.h"
#include "instapaper_answers.h"

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

constexpr const char* kToken = "test-token-not-real";

// The one string value of `json` ("..." whole), decoded; "<bad>" when not.
std::string decoded(const std::string& json) {
  json::Reader r(json);
  std::string out;
  return r.readString(out) ? out : std::string("<bad>");
}

// --- The reader ---

void test_strings() {
  CHECK(decoded(R"("plain")") == "plain");
  CHECK(decoded(R"("")") == "");
  CHECK(decoded(R"("a\"b\\c\/d")") == "a\"b\\c/d");
  CHECK(decoded(R"("\b\f\n\r\t")") == "\b\f\n\r\t");
  CHECK(decoded(R"("caf\u00e9")") == "caf\xC3\xA9");
  CHECK(decoded(R"("\u20AC")") == "\xE2\x82\xAC");       // the euro sign, three bytes
  CHECK(decoded(R"("\u0041\u00DF")") == "A\xC3\x9F");
  // A surrogate pair is one character, four bytes: U+1F600.
  CHECK(decoded(R"("\ud83d\ude00")") == "\xF0\x9F\x98\x80");
  CHECK(decoded(R"("x\uD834\uDD1Ey")") == "x\xF0\x9D\x84\x9Ey");  // U+1D11E
  // Alone, either half is U+FFFD; so is \u0000.
  CHECK(decoded(R"("\ud83d")") == "\xEF\xBF\xBD");
  CHECK(decoded(R"("\ud83dx")") == "\xEF\xBF\xBDx");
  CHECK(decoded(R"("\ude00")") == "\xEF\xBF\xBD");
  CHECK(decoded(R"("\ud83d\u0041")") == "\xEF\xBF\xBD" "A");
  CHECK(decoded(R"("a\u0000b")") == "a\xEF\xBF\xBD" "b");
  // UTF-8 as sent passes through.
  CHECK(decoded("\"na\xC3\xAFve\"") == "na\xC3\xAFve");
  // Not JSON: a bad escape, short hex, a raw control character, no end.
  CHECK(decoded(R"("\x")") == "<bad>");
  CHECK(decoded(R"("\u12")") == "<bad>");
  CHECK(decoded(R"("\u12G4")") == "<bad>");
  CHECK(decoded("\"a\nb\"") == "<bad>");
  CHECK(decoded(R"("open)") == "<bad>");
  // Cut at max on a character's edge: never half a character.
  {
    json::Reader r(R"("ab\u00e9cd")");
    std::string out;
    CHECK(r.readString(out, 3) && out == "ab");
    json::Reader r2(R"("ab\u00e9cd")");
    CHECK(r2.readString(out, 4) && out == "ab\xC3\xA9");
    json::Reader r3("\"\xF0\x9F\x98\x80z\"");
    CHECK(r3.readString(out, 2) && out.empty());
  }
}

struct Pieces {
  std::string text;
  int calls = 0;
};
bool collectPieces(void* ctx, const char* bytes, size_t len) {
  Pieces& p = *static_cast<Pieces*>(ctx);
  p.text.append(bytes, len);
  ++p.calls;
  return true;
}
bool refusePieces(void*, const char*, size_t) { return false; }

void test_string_sinks() {
  // In pieces: runs of plain text straight from the source.
  {
    json::Reader r(R"("<p>one</p>\n<p>caf\u00e9 \ud83d\ude00</p>")");
    Pieces p;
    CHECK(r.readStringTo(collectPieces, &p));
    CHECK(p.text == "<p>one</p>\n<p>caf\xC3\xA9 \xF0\x9F\x98\x80</p>");
    CHECK(p.calls >= 4);
  }
  {
    json::Reader r(R"("x")");
    CHECK(!r.readStringTo(refusePieces, nullptr) && !r.ok());
  }
  // In place: the decoded string where the encoded one was, no copy.
  {
    std::string text = R"({"body":"<p>a\"b\" \u00e9\ud83d\ude00\n</p>","after":1})";
    json::Reader r(text.data(), text.size());
    std::string_view key;
    CHECK(r.enterObject() && r.member(key) && key == "body");
    char* at = nullptr;
    size_t len = 0;
    CHECK(r.readStringInPlace(at, len));
    CHECK(at == text.data() + 9);
    CHECK(std::string(at, len) == "<p>a\"b\" \xC3\xA9\xF0\x9F\x98\x80\n</p>");
    int64_t after = 0;
    CHECK(r.member(key) && key == "after" && r.readInt(after) && after == 1);
    CHECK(!r.member(key) && r.ok());
  }
  // Not over text that cannot be written.
  {
    const std::string text = R"("x")";
    json::Reader r(text.data(), text.size());
    char* at = nullptr;
    size_t len = 0;
    CHECK(!r.readStringInPlace(at, len) && r.ok());
  }
}

void test_values() {
  json::Reader r(R"([0, -12, 1755000000, 9223372036854775807, -9223372036854775808, 2.0, 0.25, -1.5e2, true, false, null])");
  CHECK(r.enterArray());
  int64_t i = 0;
  double d = 0;
  bool b = false;
  CHECK(r.element() && r.readInt(i) && i == 0);
  CHECK(r.element() && r.readInt(i) && i == -12);
  CHECK(r.element() && r.readInt(i) && i == 1755000000);
  CHECK(r.element() && r.readInt(i) && i == INT64_MAX);
  CHECK(r.element() && r.readInt(i) && i == INT64_MIN);
  CHECK(r.element() && r.readInt(i) && i == 2);  // whole, written with a fraction
  CHECK(r.element() && !r.readInt(i) && r.ok() && r.readNumber(d) && d == 0.25);  // left for another read
  CHECK(r.element() && r.readNumber(d) && d == -150);
  CHECK(r.element() && r.readBool(b) && b);
  CHECK(r.element() && r.readBool(b) && !b);
  CHECK(r.element() && r.readNull());
  CHECK(!r.element() && r.ok());
  // Past int64: left unread, then skipped.
  json::Reader big(R"([99999999999999999999, 1])");
  CHECK(big.enterArray() && big.element() && !big.readInt(i) && big.ok() && big.skip());
  CHECK(big.element() && big.readInt(i) && i == 1);
  // A value of another type is left to read.
  json::Reader other(R"(["s"])");
  CHECK(other.enterArray() && other.element() && !other.readInt(i) && !other.readBool(b) && !other.enterObject());
  std::string s;
  CHECK(other.ok() && other.readString(s) && s == "s" && !other.element());
  // Numbers that are not JSON's.
  for (const char* bad : {"[01]", "[1.]", "[-]", "[1e]", "[.5]", "[+1]", "[tru]", "[nul]"}) {
    json::Reader q(bad);
    CHECK(q.enterArray() && q.element());
    double x = 0;
    bool y = false;
    if (!q.readNumber(x) && q.ok() && !q.readBool(y) && q.ok()) q.readNull();
    q.element();
    CHECK(!q.ok());
  }
}

void test_structure() {
  // Unknown members of every kind skipped, nested as deep as they like.
  const std::string text = R"( {
    "skip1": {"a": [1, {"b": "]}"}, [[]]], "c": null},
    "skip2": [true, false, "x\"y", -0.5e-3],
    "want": "yes",
    "skip3": {},
    "n": 7
  } )";
  json::Reader r(text);
  std::string_view key;
  std::string want;
  int64_t n = 0;
  CHECK(r.enterObject());
  while (r.member(key)) {
    if (key == "want") {
      CHECK(r.readString(want));
    } else if (key == "n") {
      CHECK(r.readInt(n));
    } else {
      CHECK(r.skip());
    }
  }
  CHECK(r.ok() && want == "yes" && n == 7);
  CHECK(r.peek() == json::Type::End);
  // Keys with escapes are decoded.
  json::Reader k(R"({"ti\u0074le": 1})");
  CHECK(k.enterObject() && k.member(key) && key == "title");
  // Empty containers.
  json::Reader e(R"({"a": [], "b": {}})");
  CHECK(e.enterObject() && e.member(key) && e.enterArray() && !e.element());
  CHECK(e.member(key) && key == "b" && e.enterObject() && !e.member(key) && !e.member(key) && e.ok());
  // Not JSON: a missing comma, a trailing one, a missing colon, brackets
  // that do not match, a key that is not a string, text cut off.
  for (const char* bad : {R"({"a":1 "b":2})", R"({"a":1,})", R"({"a" 1})", R"({"a":[1}})", R"({a:1})",
                          R"({"a":{"b":)"}) {
    json::Reader q(bad);
    bool fine = q.enterObject();
    while (fine && q.member(key)) fine = q.skip();
    CHECK(!q.ok());
  }
  // skip() refuses brackets that do not match.
  json::Reader mis(R"([{"a":1]])");
  CHECK(!mis.skip() && !mis.ok());
  // Too deep: refused, not followed down.
  std::string deep(json::kMaxDepth + 1, '[');
  deep += std::string(json::kMaxDepth + 1, ']');
  json::Reader d(deep);
  int entered = 0;
  while (d.enterArray() && d.element()) ++entered;
  CHECK(!d.ok() && entered == json::kMaxDepth);
  json::Reader ds(deep);
  CHECK(!ds.skip());
  // A bad reader stays bad.
  json::Reader stuck("{,");
  CHECK(stuck.enterObject() && !stuck.member(key) && !stuck.ok());
  int64_t i = 0;
  CHECK(!stuck.readInt(i) && !stuck.skip() && stuck.peek() == json::Type::Bad);
}

// --- The token ---

struct MemoryStore : web::TokenStore {
  std::string kept;
  bool there = false;
  bool fails = false;
  int saves = 0;
  bool load(std::string& t) override {
    t = there ? kept : std::string();
    return there;
  }
  bool save(std::string_view t) override {
    ++saves;
    if (fails) return false;
    kept.assign(t.data(), t.size());
    there = true;
    return true;
  }
  void clear() override {
    kept.clear();
    there = false;
  }
};

struct MemoryFile : web::TokenFile {
  bool there = false;
  bool unreadable = false;
  bool removeFails = false;
  std::string text;
  Read read(std::string& out, size_t max) override {
    if (!there) return Read::Missing;
    if (text.size() > max) return Read::TooLarge;
    if (unreadable) return Read::Failed;
    out = text;
    return Read::Ok;
  }
  bool remove() override {
    if (removeFails) return false;
    there = false;
    text.clear();
    return true;
  }
};

void test_token_text() {
  std::string t;
  CHECK(web::tokenOf(kToken, t) == web::TokenResult::Saved && t == kToken);
  CHECK(web::tokenOf(std::string("  ") + kToken + "\r\n", t) == web::TokenResult::Saved && t == kToken);
  CHECK(web::tokenOf(std::string("\xEF\xBB\xBF") + kToken + "\n\n", t) == web::TokenResult::Saved && t == kToken);
  CHECK(web::tokenOf("\t\n  \r\n", t) == web::TokenResult::Empty && t.empty());
  CHECK(web::tokenOf("", t) == web::TokenResult::Empty);
  CHECK(web::tokenOf("two words", t) == web::TokenResult::BadCharacter && t.empty());
  CHECK(web::tokenOf("caf\xC3\xA9", t) == web::TokenResult::BadCharacter);
  CHECK(web::tokenOf("a\x01" "b", t) == web::TokenResult::BadCharacter);
  CHECK(web::tokenOf(std::string(web::kTokenMaxBytes, 'a'), t) == web::TokenResult::Saved);
  CHECK(web::tokenOf(std::string(web::kTokenMaxBytes + 1, 'a'), t) == web::TokenResult::TooLong);
  CHECK(std::strcmp(web::tokenResultWord(web::TokenResult::BadCharacter), "bad_character") == 0);
}

void test_account() {
  MemoryStore store;
  web::InstapaperAccount a(store);
  a.load();
  CHECK(!a.isSet() && a.token().empty());
  // Typed (or any route): one store.
  CHECK(a.set(std::string(kToken) + "\n") == web::TokenResult::Saved && a.isSet() && store.kept == kToken);
  CHECK(a.token() == kToken);
  // Something that is not a token leaves the one kept.
  CHECK(a.set("not one") == web::TokenResult::BadCharacter && store.kept == kToken && a.isSet());
  CHECK(a.set("   ") == web::TokenResult::Empty && store.kept == kToken);
  // A store that does not keep it: nothing changes, and it says so.
  store.fails = true;
  CHECK(a.set("another-placeholder") == web::TokenResult::NotSaved && store.kept == kToken);
  store.fails = false;
  a.clear();
  CHECK(!a.isSet() && !store.there);
  // Read back at the next boot.
  store.kept = kToken;
  store.there = true;
  web::InstapaperAccount b(store);
  b.load();
  CHECK(b.isSet());
  std::string s = "secret-ish";
  web::wipe(s);
  CHECK(s.empty());
}

void test_token_file() {
  MemoryStore store;
  web::InstapaperAccount a(store);
  MemoryFile f;
  // No file: nothing.
  CHECK(a.takeFile(f) == web::FileResult::None && !a.isSet());
  // A token saved by a text editor: taken, and the file removed.
  f.there = true;
  f.text = std::string(kToken) + "\n";
  CHECK(a.takeFile(f) == web::FileResult::Taken && a.isSet() && store.kept == kToken && !f.there);
  // Not removed: kept all the same, and said.
  store.clear();
  a.load();
  f.there = true;
  f.text = kToken;
  f.removeFails = true;
  CHECK(a.takeFile(f) == web::FileResult::TakenNotRemoved && store.kept == kToken && f.there);
  f.removeFails = false;
  // Files that are not a token leave the store and the file as they were.
  store.kept = "earlier-placeholder";
  struct Case {
    std::string text;
    web::FileResult result;
  };
  const Case cases[] = {{"\n \r\n", web::FileResult::Empty},
                        {"two words\n", web::FileResult::BadCharacter},
                        {std::string(web::kTokenMaxBytes + 1, 'a'), web::FileResult::TooLong},
                        {std::string(web::kTokenFileMaxBytes + 1, 'a'), web::FileResult::TooLarge}};
  for (const Case& c : cases) {
    f.there = true;
    f.text = c.text;
    CHECK(a.takeFile(f) == c.result && store.kept == "earlier-placeholder" && f.there && f.text == c.text);
  }
  f.text = kToken;
  f.unreadable = true;
  CHECK(a.takeFile(f) == web::FileResult::Unreadable && store.kept == "earlier-placeholder" && f.there);
  f.unreadable = false;
  store.fails = true;
  CHECK(a.takeFile(f) == web::FileResult::NotSaved && store.kept == "earlier-placeholder" && f.there);
  store.fails = false;
  CHECK(std::strcmp(web::fileResultWord(web::FileResult::TakenNotRemoved), "taken_not_removed") == 0);
}

// --- The answers, in the shapes Instapaper's reference gives ---

void test_answers() {
  web::Account acct;
  CHECK(web::parseAccount(R"({"id": 42, "username": "reader@example.test", "premium": true})", acct));
  CHECK(acct.id == 42 && acct.username == "reader@example.test" && acct.premium);
  CHECK(web::parseAccount(R"({"id":7,"username":null,"later_field":{"x":[1]}})", acct) && acct.id == 7 &&
        acct.username.empty());
  CHECK(!web::parseAccount(R"({"username":"no id"})", acct));
  CHECK(!web::parseAccount(R"({"error": {"code": 401, "message": "Authentication failed"}})", acct));
  CHECK(!web::parseAccount("<html>", acct));

  const std::string list = R"({"bookmarks":[
    {"id":12345,"url":"https://pages.example.test/a","title":"A \u201cquoted\u201d title",
     "progress":{"percentage":0.25,"timestamp":1755000100},"liked":false,"archived":false,
     "time":1755000000,"tags":[{"id":1,"name":"x"}],"category":0},
    {"id":12346,"url":"https://pages.example.test/b","title":"B","progress":{"percentage":0.0,"timestamp":0},
     "liked":true,"archived":false,"time":1755000001,"tags":[],"category":0,"description":"new field"},
    "not an object"
  ],"total":2})";
  web::BookmarkPage page;
  CHECK(web::parseBookmarks(list, page));
  CHECK(page.total == 2 && page.bookmarks.size() == 2);
  const web::Bookmark& b0 = page.bookmarks[0];
  CHECK(b0.id == 12345 && b0.url == "https://pages.example.test/a" &&
        b0.title == "A \xE2\x80\x9Cquoted\xE2\x80\x9D title" && b0.progress == 0.25 && b0.progressTime == 1755000100 &&
        !b0.liked && b0.time == 1755000000);
  CHECK(page.bookmarks[1].liked && page.bookmarks[1].title == "B");
  web::BookmarkPage one;
  CHECK(web::parseBookmarks(list, one, 1) && one.bookmarks.size() == 1 && one.total == 2);
  CHECK(!web::parseBookmarks(R"({"total":0})", one));
  CHECK(!web::parseBookmarks(R"({"bookmarks":[{"id":1,}]})", one));

  // The parse: the body decoded in place, in the buffer given.
  std::string parse = R"({"metadata":{"title":"Lamps","author":{"name":"A. Placeholder","url":"https://x.test"},
    "site":"pages.example.test"},"content":{"body":"<p>The keeper\u2019s lamp.<\/p>\n<p>Two.</p>",
    "images":[{"src":"https://x.test/i.png"}],"words":1234,"paywalled":false,"direction":"ltr"}})";
  web::Article art;
  CHECK(web::parseArticleInPlace(parse.data(), parse.size(), art));
  CHECK(art.title == "Lamps" && art.author == "A. Placeholder" && art.words == 1234 && !art.paywalled &&
        art.direction == "ltr" && art.hasBody);
  CHECK(std::string(parse.data() + art.bodyAt, art.bodyBytes) == "<p>The keeper\xE2\x80\x99s lamp.</p>\n<p>Two.</p>");
  std::string noBody = R"({"metadata":{"title":"T"},"content":{"words":0}})";
  CHECK(web::parseArticleInPlace(noBody.data(), noBody.size(), art) && !art.hasBody);
  // A large body (300 KB, an escape every few bytes) stays in its buffer.
  std::string large = "{\"content\":{\"body\":\"";
  std::string expect;
  for (int i = 0; i < 30000; ++i) {
    large += "<p>x\\u00e9</p>";
    expect += "<p>x\xC3\xA9</p>";
  }
  large += "\"}}";
  web::Article big;
  CHECK(web::parseArticleInPlace(large.data(), large.size(), big) && big.bodyBytes == expect.size() &&
        std::memcmp(large.data() + big.bodyAt, expect.data(), expect.size()) == 0);

  CHECK(web::instapaperBookmarksUrl(1, 0) == "https://www.instapaper.com/api/2/bookmarks?limit=1");
  CHECK(web::instapaperBookmarksUrl(900, 25) == "https://www.instapaper.com/api/2/bookmarks?limit=500&offset=25");
  CHECK(web::instapaperParseUrl(12345) == "https://www.instapaper.com/api/2/bookmarks/12345/parse");
}

void test_checks() {
  web::Account a;
  const char* body = R"({"id":42,"username":"reader@example.test","premium":false})";
  CHECK(web::checkOf(true, "none", 200, body, a) == web::Check::Accepted && a.username == "reader@example.test");
  CHECK(web::checkOf(false, "status", 401, R"({"error":{"code":401}})", a) == web::Check::NotAccepted);
  CHECK(web::checkOf(false, "status", 403, "", a) == web::Check::Refused);
  CHECK(web::checkOf(false, "status", 429, "", a) == web::Check::RateLimited);
  CHECK(web::checkOf(false, "status", 500, "", a) == web::Check::Failed);
  CHECK(web::checkOf(false, "dns", 0, "", a) == web::Check::Failed);
  CHECK(web::checkOf(true, "none", 200, "<html>", a) == web::Check::Unreadable);
  CHECK(std::strcmp(web::checkWord(web::Check::RateLimited), "rate_limited") == 0);
}


// --- The Browser's list and its articles ---

void test_list_entries() {
  CHECK(web::instapaperPageName(1001) == "instapaper_1001.html");
  int64_t id = 0;
  CHECK(web::instapaperIdOf("instapaper_1001.html", id) && id == 1001);
  CHECK(!web::instapaperIdOf("instapaper_.html", id) && !web::instapaperIdOf("instapaper_12a.html", id));
  CHECK(!web::instapaperIdOf("instapaper-1001.html", id) && !web::instapaperIdOf("instapaper_1001.txt", id));
  CHECK(!web::instapaperIdOf("pages.example.test.html", id) && !web::instapaperIdOf("instapaper_0.html", id));
  // A fetched page's name never has the underscore.
  CHECK(net::webFileName("https://instapaper_1001/", "text/html").find('_') == std::string::npos);

  web::BookmarkPage page;
  CHECK(web::parseBookmarks(instapaper_answers::kBookmarks, page));
  std::vector<web::ListEntry> list;
  web::instapaperEntries(page, 50, list);
  // Newest first, whatever the answer's order.
  CHECK(list.size() == 3 && list[0].name == "instapaper_1001.html" && list[1].name == "instapaper_1002.html" &&
        list[2].name == "instapaper_1003.html");
  CHECK(list[0].url == "https://pages.example.test/lamps" && list[0].title == "The lamp keeper's year");
  CHECK(list[2].title == "Notes on \"tides\" \xE2\x80\x94 a placeholder" && list[0].place == 0);
  web::instapaperEntries(page, 2, list);
  CHECK(list.size() == 2 && list[1].name == "instapaper_1002.html");
  // No tab or line in a field (a list's line would break), no id passed over.
  web::BookmarkPage odd;
  web::Bookmark b;
  b.id = 7;
  b.title = "a\tb\nc";
  b.url = "https://x.test/\t";
  odd.bookmarks.push_back(b);
  b.id = 0;
  odd.bookmarks.push_back(b);
  web::instapaperEntries(odd, 50, list);
  CHECK(list.size() == 1 && list[0].title == "a b c" && list[0].url == "https://x.test/ ");
  // Through the list's text and back.
  std::vector<web::ListEntry> back;
  web::instapaperEntries(page, 50, list);
  CHECK(web::parseList(web::listText(list), back) && back.size() == 3 && back[2].title == list[2].title);
}

std::string bodyOf(const net::WebBody& b, size_t start, size_t len) {
  return std::string(reinterpret_cast<const char*>(b.data()) + start, len);
}
void fill(net::WebBody& b, const std::string& text) {
  b.clear();
  CHECK(b.append(reinterpret_cast<const uint8_t*>(text.data()), text.size(), 1 << 22) == net::WebBody::Append::Ok);
}

void test_article_page() {
  net::WebBody body;
  size_t start = 0, len = 0;
  std::string title;
  // The documented shape: the head fits before the body, in the same buffer.
  fill(body, instapaper_answers::kParse1001);
  const uint8_t* before = body.data();
  CHECK(std::strcmp(web::instapaperArticlePage(body, start, len, title), "none") == 0);
  CHECK(body.data() == before && start > 0);  // no copy, no growth
  const std::string page = bodyOf(body, start, len);
  CHECK(title == "The lamp keeper's year");
  CHECK(page.rfind("<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\"><title>The lamp keeper's year</title>", 0) == 0);
  CHECK(page.find("<main>\n<h1>The lamp keeper's year</h1>\n<p>A. Placeholder</p>\n<p>The keeper\xE2\x80\x99s year") !=
        std::string::npos);
  CHECK(page.find("<a href=\"/links\">the list of every lamp</a>") != std::string::npos);
  CHECK(page.size() > 20 && page.compare(page.size() - 23, 23, "\n</main></body></html>\n") == 0);
  // The body last in the answer, a long title before it: the buffer grows.
  fill(body, "{\"metadata\":{\"title\":\"" + std::string(300, 'T') + " <&> \\\"q\\\"\"},\"content\":{\"direction\":\"rtl\","
             "\"body\":\"<p>x</p>\"}}");
  CHECK(std::strcmp(web::instapaperArticlePage(body, start, len, title), "none") == 0);
  const std::string grown = bodyOf(body, start, len);
  CHECK(grown.find("<html dir=\"rtl\">") != std::string::npos);
  CHECK(grown.find("<title>" + std::string(300, 'T') + " &lt;&amp;&gt; &quot;q&quot;</title>") != std::string::npos);
  CHECK(grown.find("</h1>\n<p>x</p>\n</main></body></html>\n") != std::string::npos);
  // The body first, a short head: the buffer grows before it.
  fill(body, "{\"content\":{\"body\":\"<p>only</p>\"}}");
  CHECK(std::strcmp(web::instapaperArticlePage(body, start, len, title), "none") == 0);
  const std::string first = bodyOf(body, start, len);
  CHECK(start == 0 && first.find("<title></title></head><body><main>\n<p>only</p>\n</main>") != std::string::npos);
  // Not the answer.
  for (const char* bad : {"", "[]", "{\"content\":{\"words\":3}}", "{\"content\":{\"body\":", "<html>"}) {
    fill(body, bad);
    CHECK(std::strcmp(web::instapaperArticlePage(body, start, len, title), "unreadable") == 0);
  }
}

}  // namespace

int main() {
  test_strings();
  test_string_sinks();
  test_values();
  test_structure();
  test_token_text();
  test_account();
  test_token_file();
  test_answers();
  test_checks();
  test_list_entries();
  test_article_page();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
