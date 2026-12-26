// Host tests for a fetched web page read for the Reader (src/web/
// html_page.h, web_pages.h): tag soup into blocks, raw text elements,
// entities, charsets, characters the fonts lack, the article found
// cheaply, a link list page kept as its list, links and their URLs, the
// title, the sidecar, and pages read from a model card. Every page here is
// written for the tests.
//
// Build and run: scripts/host_test.sh

#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "../../src/web/html_page.h"
#include "../../src/web/web_lists.h"
#include "../../src/web/web_pages.h"
#include "fake_card.h"
#include "web_pages.h"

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

bool same(const char* a, const char* b) { return std::strcmp(a, b) == 0; }

struct Read {
  book::Chapter c;
  web::PageLinks links;
  web::PageInfo info;
  std::string block(size_t i) const {
    if (i >= c.blocks.size()) return "<none>";
    return std::string(c.text.data() + c.blocks[i].start, c.blocks[i].len);
  }
  std::string linkText(size_t i) const {
    return std::string(c.text.data() + links.list[i].start, links.list[i].len);
  }
  std::string link(size_t i) const { return std::string(links.url(i)); }
  // Every block, one a line, for a failure's message.
  std::string all() const {
    std::string out;
    for (size_t i = 0; i < c.blocks.size(); ++i) out += block(i) + "\n";
    return out;
  }
};

Read parse(const std::string& html, const std::string& url = "https://pages.example.test/a/page.html",
           const std::string& type = "text/html") {
  Read r;
  web::parsePage(html, url, type, r.c, r.links, r.info);
  return r;
}

// A paragraph's worth of words, so a page passes the extraction's guard.
std::string words(int n, const char* word = "tide") {
  std::string out;
  for (int i = 0; i < n; ++i) out += std::string(i ? " " : "") + word;
  return out;
}

void test_tag_soup() {
  // Blocks from paragraphs, headings and items, unclosed and misnested.
  Read r = parse("<h2>Tides<p>First <b>bold <i>both</b> italic</i> plain<p>Second<li>an item<div>after</div>");
  CHECK(r.c.blocks.size() == 5);
  CHECK(r.block(0) == "Tides" && r.c.blocks[0].kind == book::BlockKind::Heading && r.c.blocks[0].level == 2);
  CHECK(r.block(1) == "First bold both italic plain" && r.c.blocks[1].kind == book::BlockKind::Paragraph);
  CHECK(r.block(2) == "Second");
  CHECK(r.block(3) == "• an item" && r.c.blocks[3].kind == book::BlockKind::ListItem);
  CHECK(r.block(4) == "after");

  // Raw text: a script's or style's '<' and tags are not the page's.
  r = parse("<p>One</p><script>if (a<b) { document.write('<p>no</p>'); }</script><style>p>b{}</style>"
            "<p>Two</p><script>never closed <p>gone");
  CHECK(r.c.blocks.size() == 2 && r.block(0) == "One" && r.block(1) == "Two");
  // A '<' that starts no tag is text; comments, doctypes and PIs are not.
  r = parse("<!DOCTYPE html><?xml version='1.0'?><p>1 < 2 and 3 <4 <!-- a <p>comment --> &lt;tag&gt;</p>");
  CHECK(r.block(0) == "1 < 2 and 3 <4 <tag>");
  // An attribute's '>' in quotes does not end its tag; an unquoted one may.
  r = parse("<p title=\"a > b\" class=x>Kept</p><p data-x='1>2'>Also</p>");
  CHECK(r.block(0) == "Kept" && r.block(1) == "Also");
  // An end tag closing nothing open is ignored; a tag cut off ends the page.
  r = parse("</div></p><p>Here</p></span></li><p>There <a href=\"/x\"");
  CHECK(r.c.blocks.size() == 2 && r.block(0) == "Here" && r.block(1) == "There");
  // Void elements, self-closed or not; <br> a line break; <hr> a break.
  r = parse("<p>Line one<br>Line two<br/>Line three<img src=x.png>!</p><hr><p>Next<wbr>word</p>");
  CHECK(r.block(0) == "Line one\nLine two\nLine three!" && r.block(1) == "Nextword");
  // Ordered lists count, from their start; nested lists their own.
  r = parse("<ol start=3><li>three<li>four<ol><li>inner</ol><li>five</ol>");
  CHECK(r.block(0) == "3. three" && r.block(1) == "4. four" && r.block(2) == "1. inner" && r.block(3) == "5. five");
  // Table rows a block each, cells a space apart; a quote marked; <pre> as written.
  r = parse("<table><tr><th>Port<th>High<tr><td>North</td><td>06:12</td></table>"
            "<blockquote><p>Quoted</blockquote><pre>\n  a   b\n  c</pre><p>after</p>");
  CHECK(r.block(0) == "Port High" && r.block(1) == "North 06:12");
  CHECK(r.block(2) == "Quoted" && r.c.blocks[2].quote == 1);
  CHECK(r.block(3) == "  a   b\n  c" && r.c.blocks[3].quote == 0);
  // Spaces collapse; a block of only spaces or no-break spaces is none.
  r = parse("<p>  many \n\t spaces   here  </p><p>&nbsp;</p><div> &nbsp; &#160; </div><p>end</p>");
  CHECK(r.c.blocks.size() == 2 && r.block(0) == "many spaces here" && r.block(1) == "end");
  // Hidden, and controls: dropped with what is in them.
  r = parse("<p>seen</p><div hidden><p>unseen</p></div><span aria-hidden=\"true\">icon</span>"
            "<select><option>choice</select><button>Press</button><textarea>typed <p>x</textarea>"
            "<svg><text>drawn</text></svg><template><p>later</p></template><noscript>Turn on scripts</noscript>"
            "<p>also</p>");
  CHECK(r.c.blocks.size() == 2 && r.block(0) == "seen" && r.block(1) == "also");
  // A heading never closed ends at the next paragraph.
  r = parse("<h3>Unclosed<p>Body text");
  CHECK(r.c.blocks[0].kind == book::BlockKind::Heading && r.c.blocks[1].kind == book::BlockKind::Paragraph);
  // Upper case tags and attributes, as old pages write them.
  r = parse("<HTML><BODY><P ALIGN=CENTER>Old <A HREF=\"x.html\">style</A><P>Next</BODY></HTML>");
  CHECK(r.block(0) == "Old style" && r.block(1) == "Next" && r.links.size() == 1 &&
        r.link(0) == "https://pages.example.test/a/x.html");
  // Nothing at all: a block saying so.
  r = parse("<html><head><title>Empty</title></head><body> </body></html>");
  CHECK(r.c.blocks.size() == 1 && r.block(0) == "(This page has no text to show.)" && r.links.size() == 0);
  r = parse("");
  CHECK(r.c.blocks.size() == 1);
}

void test_entities() {
  Read r = parse("<p>&amp; &lt; &gt; &quot; &apos; &nbsp;| &copy; &eacute; &mdash; &hellip; &euro; &trade;</p>");
  CHECK(r.block(0) == "& < > \" ' \xC2\xA0| \xC2\xA9 \xC3\xA9 \xE2\x80\x94 \xE2\x80\xA6 \xE2\x82\xAC \xE2\x84\xA2");
  // Numeric, decimal and hex; a C1 one as Windows-1252's; a bad one U+FFFD.
  r = parse("<p>&#65;&#x42;&#X43; &#8217; &#x2014; &#150; &#0; &#xD800; &#1114112;</p>");
  CHECK(r.block(0) == "ABC \xE2\x80\x99 \xE2\x80\x94 \xE2\x80\x93 \xEF\xBF\xBD \xEF\xBF\xBD \xEF\xBF\xBD");
  // HTML 4's Greek and arrows, and HTML 5 names pages use.
  r = parse("<p>&lambda; &Omega; &rarr; &le; &ne; &check; &star; &hyphen;</p>");
  CHECK(r.block(0) == "\xCE\xBB \xCE\xA9 \xE2\x86\x92 \xE2\x89\xA4 \xE2\x89\xA0 \xE2\x9C\x93 \xE2\x98\x86 -");
  // Old names without their ';' (in text, as browsers read them: &notit;
  // is "¬it;"), and what is not an entity left as written.
  r = parse("<p>AT&T &copy 2026 &amp more &nbsp;x &notit; &zzz; & alone &#; &#xZ;</p>");
  CHECK(r.block(0) == "AT&T \xC2\xA9 2026 & more \xC2\xA0x \xC2\xACit; &zzz; & alone &#; &#xZ;");
  // In an attribute: an address's &amp; is '&', and an old name with no
  // ';' before '=' or a letter is left as written (a query's &copy=3).
  r = parse("<p><a href=\"/s?a=1&amp;b=2&copy=3&reg;x\">s</a></p>");
  CHECK(r.links.size() == 1 && r.link(0) == "https://pages.example.test/s?a=1&b=2&copy=3%C2%AEx");
}

void test_characters() {
  // The Unicode spaces as a space, the hyphens as '-', invisible marks
  // dropped; what the fonts have kept; the rest left for the fonts' box.
  Read r = parse(
      "<p>a\xE2\x80\x83" "b\xE2\x80\x89" "c\xE2\x80\xAF" "d e\xE2\x80\x90" "f\xE2\x80\x91g "
      "h\xE2\x80\x8Bi\xC2\xAD" "j\xE2\x80\x8E" "k\xEF\xB8\x8F l\xE2\x81\xA0m \xE2\x80\x9C" "q\xE2\x80\x9D "
      "\xE2\x80\xB2 \xE2\x80\xB9x\xE2\x80\xBA \xF0\x9F\x92\xA1</p>");
  CHECK(r.block(0) == "a b c\xC2\xA0" "d e-f-g hijk lm \xE2\x80\x9Cq\xE2\x80\x9D ' <x> \xF0\x9F\x92\xA1");
}

void test_charsets() {
  // UTF-8 by default; a byte that is not UTF-8 read as Windows-1252's.
  Read r = parse("<p>caf\xC3\xA9 and caf\xE9</p>", "", "");
  CHECK(r.block(0) == "caf\xC3\xA9 and caf\xC3\xA9" && same(r.info.decodedAs, "utf-8") && r.info.charset.empty());
  // Declared in the Content-Type.
  r = parse("<p>caf\xE9 \x93quoted\x94 \x80 \xA4</p>", "", "text/html; charset=ISO-8859-1");
  CHECK(r.block(0) == "caf\xC3\xA9 \xE2\x80\x9Cquoted\xE2\x80\x9D \xE2\x82\xAC \xC2\xA4");
  CHECK(r.info.charset == "iso-8859-1" && same(r.info.decodedAs, "windows-1252") && r.info.charsetKnown);
  r = parse("<p>\xA4 \xBD \xA6</p>", "", "text/html;charset=\"iso-8859-15\"");
  CHECK(r.block(0) == "\xE2\x82\xAC \xC5\x93 \xC5\xA0" && same(r.info.decodedAs, "iso-8859-15"));
  // Declared in a <meta>, either form; the Content-Type's wins over it.
  r = parse("<head><meta charset=windows-1252></head><p>\x96 caf\xE9</p>", "", "text/html");
  CHECK(r.block(0) == "\xE2\x80\x93 caf\xC3\xA9" && r.info.charset == "windows-1252");
  r = parse("<meta http-equiv=content-type content='text/html; charset=latin1'><p>\xE9</p>", "", "");
  CHECK(r.block(0) == "\xC3\xA9" && r.info.charset == "latin1");
  r = parse("<meta charset=windows-1252><p>caf\xC3\xA9</p>", "", "text/html; charset=utf-8");
  CHECK(r.block(0) == "caf\xC3\xA9" && same(r.info.decodedAs, "utf-8"));
  // A UTF-8 byte order mark says UTF-8 whatever is declared.
  r = parse("\xEF\xBB\xBF<p>caf\xC3\xA9</p>", "", "text/html; charset=iso-8859-1");
  CHECK(r.block(0) == "caf\xC3\xA9" && same(r.info.decodedAs, "utf-8"));
  // One not decoded here: read as UTF-8, and said so.
  r = parse("<p>plain words</p>", "", "text/html; charset=Shift_JIS");
  CHECK(r.block(0) == "plain words" && r.info.charset == "shift_jis" && !r.info.charsetKnown &&
        same(r.info.decodedAs, "utf-8"));
  // The title in the charset too.
  CHECK(web::pageTitle("<title>Caf\xE9  &amp;\n bar</title>", "text/html; charset=windows-1252") ==
        "Caf\xC3\xA9 & bar");
  CHECK(web::charsetOf("text/html; Charset = 'UTF-8' ; x=y") == "utf-8");
  CHECK(web::charsetOf("text/html") == "");
}

void test_links() {
  Read r = parse(
      "<p>See <a href=\"next.html\">the next</a>, <a href='/top'>the top</a>, <a href=\"../up/\">up</a>, "
      "<a href=\"?q=1\">a query</a>, <a href=\"//other.example.test/x\">another site</a>, "
      "<a href=\"http://plain.example.test\">plain</a> and "
      "<a href=\"https://pages.example.test/a/page.html#part\">a part</a>.</p>"
      "<p><a href=\"#here\">here</a> <a href=\"javascript:void(0)\">script</a> <a href=\"mailto:a@example.test\">mail</a> "
      "<a href=\"ftp://files.example.test/\">ftp</a> <a name=\"anchor\">named</a> <a href=\"\">empty</a> "
      "<a href=\"/pic\"><img src=pic.png></a> <a href=\" /spaced path \">spaced</a></p>");
  CHECK(r.links.size() == 8);
  CHECK(r.linkText(0) == "the next" && r.link(0) == "https://pages.example.test/a/next.html");
  CHECK(r.linkText(1) == "the top" && r.link(1) == "https://pages.example.test/top");
  CHECK(r.link(2) == "https://pages.example.test/up/");
  CHECK(r.link(3) == "https://pages.example.test/a/page.html?q=1");
  CHECK(r.link(4) == "https://other.example.test/x");
  CHECK(r.link(5) == "http://plain.example.test/");
  CHECK(r.linkText(6) == "a part" && r.link(6) == "https://pages.example.test/a/page.html");
  CHECK(r.linkText(7) == "spaced" && r.link(7) == "https://pages.example.test/spaced%20path");
  // #here, javascript:, mailto:, ftp:, empty, and the picture's: not kept.
  CHECK(r.info.linksDropped == 6);
  CHECK(r.block(1) == "here script mail ftp named empty spaced");
  // A link's range is its text, trimmed; one wrapping a block or two is one
  // run; one left open ends at its item's end.
  r = parse("<ul><li><a href=\"/1\">  one  </a><li><a href=\"/2\"><p>two</p><div>parts</div></a> tail"
            "<li><a href=\"/3\">open<li>next</ul>");
  CHECK(r.links.size() == 3);
  CHECK(r.linkText(0) == "one" && r.block(0) == "• one");
  CHECK(r.linkText(1) == "two parts" && r.block(1) == "• two parts tail");
  CHECK(r.linkText(2) == "open" && r.block(3) == "• next");
  // A link inside a link: the first ends where the second starts.
  r = parse("<p><a href=\"/a\">first <a href=\"/b\">second</a> after</p>");
  CHECK(r.links.size() == 2 && r.linkText(0) == "first" && r.linkText(1) == "second");
  // <base href>, read against the page's URL; with no URL, only absolute ones.
  r = parse("<head><base href=\"/docs/\"></head><p><a href=\"intro\">intro</a></p>");
  CHECK(r.links.size() == 1 && r.link(0) == "https://pages.example.test/docs/intro");
  r = parse("<p><a href=\"rel\">rel</a> <a href=\"https://abs.example.test/\">abs</a></p>", "");
  CHECK(r.links.size() == 1 && r.link(0) == "https://abs.example.test/" && r.info.linksDropped == 1);
  // An address longer than a fetch takes is not kept.
  r = parse("<p><a href=\"/" + std::string(600, 'x') + "\">long</a></p>");
  CHECK(r.links.size() == 0 && r.info.linksDropped == 1);
  // Links in a heading, and the links in text order.
  r = parse("<h2><a href=\"/h\">Head</a></h2><p>a <a href=\"/p\">b</a></p>");
  CHECK(r.links.size() == 2 && r.links.list[0].start < r.links.list[1].start && r.linkText(0) == "Head");
}

void test_extraction() {
  const std::string chrome = "<header><h1>Site</h1><nav><a href=\"/\">Home</a> <a href=\"/a\">All</a></nav></header>";
  const std::string side = "<aside><h2>Elsewhere</h2><p>" + words(30, "aside") + "</p></aside>";
  const std::string foot = "<footer><p>" + words(20, "footer") + "</p></footer>";
  // <main> with most of the text: just it.
  Read r = parse("<body>" + chrome + "<main><h1>Story</h1><p>" + words(200) + "</p></main>" + side + foot + "</body>");
  CHECK(same(r.info.extract, "main") && r.block(0) == "Story" && r.c.blocks.size() == 2);
  // role="main" does as well.
  r = parse("<body>" + chrome + "<div role=main><p>" + words(200) + "</p></div>" + side + "</body>");
  CHECK(same(r.info.extract, "main") && r.c.blocks.size() == 1);
  // The largest <article> when it is most of the articles' text.
  r = parse("<body>" + chrome + "<div><article><h1>Big</h1><p>" + words(300) + "</p></article><article><p>" +
            words(20, "small") + "</p></article></div>" + side + foot + "</body>");
  CHECK(same(r.info.extract, "article") && r.block(0) == "Big" && r.c.blocks.size() == 2);
  // Many articles of a size (a blog's front page): the body, all of them,
  // without its menu, header, aside and footer.
  std::string list = "<body>" + chrome;
  for (int i = 0; i < 4; ++i) list += "<article><h2>Post " + std::to_string(i) + "</h2><p>" + words(60) + "</p></article>";
  r = parse(list + side + foot + "</body>");
  CHECK(same(r.info.extract, "body") && r.c.blocks.size() == 8 && r.block(0) == "Post 0");
  // A <main> with little of the text (a wrapper around the menu): not it.
  r = parse("<body><main><p>tiny</p></main><div><p>" + words(300) + "</p></div></body>");
  CHECK(same(r.info.extract, "body") && r.c.blocks.size() == 2);
  // Most of the page inside what is dropped (a page in a <form>, a list of
  // links in a <nav>): the whole page again, only controls dropped.
  r = parse("<body><form action=/post><h1>Inside a form</h1><p>" + words(200) + "</p><button>Go</button></form></body>");
  CHECK(same(r.info.extract, "all") && r.block(0) == "Inside a form" && r.c.blocks.size() == 2);
  std::string navList = "<body><nav><ul>";
  for (int i = 0; i < 40; ++i) navList += "<li><a href=\"/p" + std::to_string(i) + "\">Page number " + std::to_string(i) + "</a>";
  r = parse(navList + "</ul></nav><p>Short.</p></body>");
  CHECK(same(r.info.extract, "all") && r.links.size() == 40 && r.c.blocks.size() == 41);
  // A small page loses its header and footer, and is kept so.
  r = parse("<body><header>Header</header><p>Body</p><footer>Footer</footer></body>");
  CHECK(same(r.info.extract, "body") && r.c.blocks.size() == 1 && r.block(0) == "Body");
}

void test_link_list_page() {
  // An aggregator's front page: its entries as a list, each with its two
  // links; its menu, footer and search form gone.
  Read r = parse(std::string(web_pages::kLinks, web_pages::kLinksBytes), "https://pages.example.test/links");
  CHECK(r.info.title == "Placeholder News \xE2\x80\x93 newest first");
  CHECK(same(r.info.extract, "body"));
  CHECK(r.c.blocks.size() == 11);
  CHECK(r.block(0) == "• top 10");  // in-page links: text, not links
  CHECK(r.block(3) == "• 12 48 Reading tide tables by hand (blog.example.test)");
  CHECK(r.block(10) == "• 2 11 Why radio beacons went quiet (radio.example.test)");
  CHECK(r.links.size() == 16);
  CHECK(r.linkText(0) == "12 48" && r.link(0) == "https://pages.example.test/item?id=101");
  CHECK(r.linkText(1) == "Reading tide tables by hand (blog.example.test)" &&
        r.link(1) == "https://blog.example.test/2026/tide-tables");
  CHECK(r.link(5) == "https://pages.example.test/item?id=103");
  CHECK(r.link(7) == "https://press.example.test/fog-signals?ref=front&page=1");
  CHECK(r.link(11) == "https://cdn.example.test/charts/1890.html");
  CHECK(r.info.linksDropped == 3);
  CHECK(r.all().find("not text") == std::string::npos && r.all().find("Search") == std::string::npos &&
        r.all().find("About") == std::string::npos);
}

void test_article_page() {
  Read r = parse(std::string(web_pages::kLamps, web_pages::kLampsBytes), "https://pages.example.test/lamps");
  CHECK(r.info.title == "A short history of lighthouse lamps | Placeholder Notes");
  CHECK(same(r.info.extract, "main") && r.info.charset == "utf-8");
  CHECK(r.block(0) == "A short history of lighthouse lamps" && r.c.blocks[0].kind == book::BlockKind::Heading);
  CHECK(r.block(1) == "By A. Keeper \xC2\xB7 3\xC2\xA0min read");
  CHECK(r.block(5) == "\xE2\x80\x9COne lamp, well lensed, does the work of eighty.\xE2\x80\x9D" && r.c.blocks[5].quote == 1);
  CHECK(r.block(7) == "• First order, for the coast: the tallest, nearly four metres.");
  CHECK(r.block(10) == "A third-order lens, \xCE\xBB for its focal length.");
  CHECK(r.links.size() == 3);
  CHECK(r.linkText(0) == "the fires" && r.link(0) == "https://pages.example.test/notes/fires.html");
  CHECK(r.linkText(1) == "Argand lamp" && r.link(1) == "https://wiki.example.test/wiki/Argand_lamp");
  CHECK(r.linkText(2) == "brighter" && r.link(2) == "https://pages.example.test/notes/bulbs");
  CHECK(r.info.linksDropped == 2);  // #top and mailto:
  CHECK(r.all().find("Related") == std::string::npos && r.all().find("Archive") == std::string::npos);
  // The title alone, as a fetch keeps it.
  CHECK(web::pageTitle(std::string(web_pages::kLamps, web_pages::kLampsBytes), "text/html") ==
        "A short history of lighthouse lamps | Placeholder Notes");
  // A page with no <title>: its first heading.
  r = parse("<p>intro</p><h2>The  heading</h2><p>more</p>");
  CHECK(r.info.title == "The heading");
}

void test_big_pages() {
  // The most a fetch keeps (2 MiB) parses whole, in time; text past the
  // cap is cut with a line saying so.
  std::string big;
  const std::string para = "<p>" + words(12, "lantern") + " <a href=\"/n\">next</a> <a href=\"/m\">more</a></p>\n";
  while (big.size() + para.size() <= web::kMaxPageBytes) big += para;
  const auto t0 = std::chrono::steady_clock::now();
  Read r = parse(big);
  const long ms = static_cast<long>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
  std::printf("2 MiB page: %zu bytes of text, %zu blocks, %zu links, %ld ms (host, sanitizers on)\n", r.c.text.size(),
              r.c.blocks.size(), r.links.size(), ms);
  CHECK(!r.info.cut && r.c.blocks.size() == big.size() / para.size());
  CHECK(r.links.size() == web::kMaxPageLinks && r.info.linksDropped == 2 * r.c.blocks.size() - web::kMaxPageLinks);
  // Text past kMaxPageText: one <pre> of it, so nothing collapses.
  std::string huge = "<pre>";
  huge.append(web::kMaxPageText + 1000, 'x');
  r = parse(huge);
  CHECK(r.info.cut && r.c.text.size() < web::kMaxPageText + 200);
  CHECK(r.block(r.c.blocks.size() - 1).find("not shown") != std::string::npos);
}

void test_meta() {
  web::PageMeta m;
  m.url = "https://pages.example.test/moved";
  m.finalUrl = "https://pages.example.test/article?from=moved";
  m.contentType = "text/html; charset=utf-8";
  m.title = "Two\nlines";
  m.bytes = 3241;
  const std::string text = web::metaText(m);
  CHECK(text ==
        "pxos-web-page 1\nurl: https://pages.example.test/moved\nfinal-url: https://pages.example.test/article?from=moved\n"
        "content-type: text/html; charset=utf-8\ntitle: Two lines\nbytes: 3241\n");
  web::PageMeta back;
  CHECK(web::parseMeta(text, back) && back.url == m.url && back.finalUrl == m.finalUrl &&
        back.contentType == m.contentType && back.title == "Two lines" && back.bytes == 3241);
  // A key it does not know is passed over; another first line is not one.
  CHECK(web::parseMeta("pxos-web-page 1\r\nlater: x\r\ntitle: T\r\n", back) && back.title == "T" && back.url.empty());
  CHECK(!web::parseMeta("something else\ntitle: T\n", back));
  CHECK(web::isPageName("pages.example.test-article.html"));
  CHECK(!web::isPageName("pages.example.test-article.html.meta") && !web::isPageName("x.html.tmp") &&
        !web::isPageName(".hidden") && !web::isPageName("../books/x.epub") && !web::isPageName(""));
}

void test_card_pages() {
  fake_card::FakeCard card;
  storage::Card c{card, nullptr};
  c.check();
  std::mutex lock;
  bool ready = true;
  web::CardPages pages(card, lock, [&] { return ready; });
  std::vector<web::PageFile> list;
  // No folder yet: no pages.
  CHECK(pages.list(list) && list.empty());
  card.folders.insert("/pxos");
  card.folders.insert("/pxos/web");
  const std::string links(web_pages::kLinks, web_pages::kLinksBytes);
  card.files["/pxos/web/pages.example.test-links.html"] = std::vector<uint8_t>(links.begin(), links.end());
  const std::string meta = web::metaText({"https://pages.example.test/links", "https://pages.example.test/links",
                                          "text/html", "Placeholder News", links.size()});
  card.files["/pxos/web/pages.example.test-links.html.meta"] = std::vector<uint8_t>(meta.begin(), meta.end());
  card.files["/pxos/web/half.html.tmp"] = {1, 2, 3};
  card.files["/pxos/web/a-page.html"] = std::vector<uint8_t>(5, 'x');
  CHECK(pages.list(list) && list.size() == 2 && list[0].name == "a-page.html" && list[0].size == 5 &&
        list[1].name == "pages.example.test-links.html" && list[1].size == links.size());
  store::Text text;
  CHECK(same(pages.read("pages.example.test-links.html", text, web::kMaxPageBytes), "none") &&
        std::string(text.data(), text.size()) == links);
  web::PageMeta m;
  CHECK(pages.readMeta("pages.example.test-links.html", m) && m.title == "Placeholder News");
  CHECK(!pages.readMeta("a-page.html", m));
  CHECK(same(pages.read("missing.html", text, web::kMaxPageBytes), "missing") && text.size() == 0);
  CHECK(same(pages.read("pages.example.test-links.html", text, 100), "too_large"));
  CHECK(same(pages.read("../books/x.epub", text, web::kMaxPageBytes), "missing"));
  // Larger than one piece read at a time.
  std::string big(100 * 1024 + 7, 'b');
  big[70000] = 'm';
  card.files["/pxos/web/big.html"] = std::vector<uint8_t>(big.begin(), big.end());
  CHECK(same(pages.read("big.html", text, web::kMaxPageBytes), "none") && std::string(text.data(), text.size()) == big);
  ready = false;
  CHECK(!pages.list(list) && same(pages.read("big.html", text, web::kMaxPageBytes), "no_card"));
}

// The Browser's lists (web_lists.h): their text, read back; the newest
// first, once each, the oldest past the cap dropped; labels.
void test_lists() {
  std::vector<web::ListEntry> l;
  web::ListEntry a{"pages.example.test-links.html", 120, "https://pages.example.test/links", "Placeholder\tNews"};
  web::ListEntry b{"pages.example.test-lamps.html", 0, "https://pages.example.test/lamps", ""};
  web::putFirst(l, a, 3);
  web::putFirst(l, b, 3);
  CHECK(l.size() == 2 && l[0].name == b.name && l[1].name == a.name);
  const std::string text = web::listText(l);
  CHECK(text ==
        "pxos-web-list 1\n"
        "pages.example.test-lamps.html\t0\thttps://pages.example.test/lamps\t\n"
        "pages.example.test-links.html\t120\thttps://pages.example.test/links\tPlaceholder News\n");
  std::vector<web::ListEntry> back;
  CHECK(web::parseList(text, back) && back.size() == 2 && back[1].place == 120 && back[1].title == "Placeholder News");
  // Line ends of either kind; a line that is not an entry is passed by;
  // not a list at all is refused.
  CHECK(web::parseList("pxos-web-list 1\r\nx.html\t5\thttps://a.example.test/\tA\r\nnonsense\n\t0\t\t\n", back) &&
        back.size() == 1 && back[0].place == 5 && back[0].title == "A");
  CHECK(!web::parseList("pxos-web-page 1\n", back) && back.empty());
  CHECK(!web::parseList("", back));
  CHECK(web::parseList("pxos-web-list 1", back) && back.empty());
  // Opened again: to the front, once.
  web::putFirst(l, a, 3);
  CHECK(l.size() == 2 && l[0].name == a.name);
  // Past the cap: the oldest out, told.
  std::vector<web::ListEntry> dropped;
  web::putFirst(l, {"c.html", 0, "https://c.example.test/", ""}, 3, &dropped);
  web::putFirst(l, {"d.html", 0, "https://d.example.test/", ""}, 3, &dropped);
  CHECK(l.size() == 3 && l[0].name == "d.html" && dropped.size() == 1 && dropped[0].name == b.name);
  CHECK(web::findPage(l, "c.html") == 1 && web::findPage(l, "nope.html") == -1);
  CHECK(web::findUrl(l, "https://pages.example.test/links") == 2);
  // Bookmarks have no file: the same address is the same bookmark.
  std::vector<web::ListEntry> marks;
  web::putFirst(marks, {"", 0, "https://pages.example.test/", "One"}, 10);
  web::putFirst(marks, {"", 0, "https://blog.example.test/", ""}, 10);
  web::putFirst(marks, {"", 0, "https://pages.example.test/", "One again"}, 10);
  CHECK(marks.size() == 2 && marks[0].title == "One again");
  // Labels: the title, else the address without its scheme, else the file.
  CHECK(web::entryLabel(marks[0]) == "One again" && web::entryLabel(marks[1]) == "blog.example.test");
  CHECK(web::entryLabel({"only.html", 0, "", ""}) == "only.html");
  // A list file is not a page.
  CHECK(!web::isPageName("recent.list") && !web::isPageName("recent.list.tmp"));
}

// CardPages' lists and removal: written whole through a temporary file,
// read back, a page and its sidecar removed together.
void test_card_lists() {
  fake_card::FakeCard card;
  storage::Card c{card, nullptr};
  c.check();
  std::mutex lock;
  bool ready = true;
  web::CardPages pages(card, lock, [&] { return ready; });
  std::string text;
  bool there = true;
  card.folders.insert("/pxos");
  CHECK(pages.readList(web::kRecentList, text, there) && !there && text.empty());
  CHECK(pages.writeList(web::kRecentList, "pxos-web-list 1\na.html\t0\thttps://a.example.test/\t\n"));
  CHECK(card.folders.count("/pxos/web") == 1 && card.files.count("/pxos/web/recent.list.tmp") == 0);
  CHECK(pages.readList(web::kRecentList, text, there) && there &&
        text == "pxos-web-list 1\na.html\t0\thttps://a.example.test/\t\n");
  // Replaced whole.
  CHECK(pages.writeList(web::kRecentList, "pxos-web-list 1\n"));
  CHECK(pages.readList(web::kRecentList, text, there) && there && text == "pxos-web-list 1\n");
  // Only list files: not a page, not a path.
  CHECK(!pages.writeList("x.html", "nope") && !pages.writeList("../x.list", "nope"));
  CHECK(!pages.readList("../books/x.list", text, there));
  // Removed: the page and its sidecar.
  card.files["/pxos/web/a.html"] = {1};
  card.files["/pxos/web/a.html.meta"] = {2};
  CHECK(pages.remove("a.html") && card.files.count("/pxos/web/a.html") == 0 &&
        card.files.count("/pxos/web/a.html.meta") == 0);
  CHECK(!pages.remove("recent.list") && card.files.count("/pxos/web/recent.list") == 1);
  ready = false;
  CHECK(!pages.readList(web::kRecentList, text, there) && !pages.writeList(web::kRecentList, "x"));
}

}  // namespace

int main() {
  test_tag_soup();
  test_entities();
  test_characters();
  test_charsets();
  test_links();
  test_extraction();
  test_link_list_page();
  test_article_page();
  test_big_pages();
  test_meta();
  test_card_pages();
  test_lists();
  test_card_lists();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
