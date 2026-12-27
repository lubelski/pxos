// Placeholder answers from Instapaper's API v2 (docs/instapaper.md), in the
// shapes its reference gives, for the host tests (test_instapaper.cpp,
// test_ui_instapaper.h) and the simulator's model of www.instapaper.com
// (sim/web_model.cpp). Every title, name and address is made up; the
// addresses are the model site's, pages.example.test.
#pragma once

#include <cstdint>
#include <string>

namespace instapaper_answers {

// GET /api/2/bookmarks: three unread bookmarks, not in the order they were
// saved (the list shows them newest first: 1001, 1002, 1003), with fields
// the reader does not use.
inline const char kBookmarks[] =
    "{\"bookmarks\": ["
    "{\"id\": 1003, \"url\": \"https://pages.example.test/article\", "
    "\"title\": \"Notes on \\\"tides\\\" \\u2014 a placeholder\", "
    "\"progress\": {\"percentage\": 0.0, \"timestamp\": 0}, \"liked\": false, \"archived\": false, "
    "\"time\": 1755000100, \"tags\": [], \"category\": 0},"
    "{\"id\": 1001, \"url\": \"https://pages.example.test/lamps\", \"title\": \"The lamp keeper's year\", "
    "\"progress\": {\"percentage\": 0.25, \"timestamp\": 1755000400}, \"liked\": true, \"archived\": false, "
    "\"time\": 1755000300, \"tags\": [{\"id\": 1, \"name\": \"placeholder\"}], \"category\": 0, "
    "\"description\": \"a field added later\"},"
    "{\"id\": 1002, \"url\": \"https://pages.example.test/item?id=101\", \"title\": \"A page with no text\", "
    "\"progress\": {\"percentage\": 0.0, \"timestamp\": 0}, \"liked\": false, \"archived\": false, "
    "\"time\": 1755000200, \"tags\": [], \"category\": 0}"
    "], \"total\": 3}";

// The same list later: 1001 archived elsewhere (gone), 1004 saved since.
inline const char kBookmarksLater[] =
    "{\"bookmarks\": ["
    "{\"id\": 1004, \"url\": \"https://pages.example.test/story\", \"title\": \"Saved since\", "
    "\"time\": 1755000500},"
    "{\"id\": 1002, \"url\": \"https://pages.example.test/item?id=101\", \"title\": \"A page with no text\", "
    "\"time\": 1755000200},"
    "{\"id\": 1003, \"url\": \"https://pages.example.test/article\", "
    "\"title\": \"Notes on \\\"tides\\\" \\u2014 a placeholder\", \"time\": 1755000100}"
    "], \"total\": 3}";

// GET /api/2/bookmarks/1001/parse: the article, its HTML escaped as JSON
// sends it (\" \/ \n \u2019), with a link relative to its own address.
inline const char kParse1001[] =
    "{\"metadata\": {\"title\": \"The lamp keeper's year\", "
    "\"author\": {\"name\": \"A. Placeholder\", \"url\": \"https://pages.example.test/\"}, "
    "\"site\": \"pages.example.test\", \"published\": null}, "
    "\"content\": {\"body\": \""
    "<p>The keeper\\u2019s year began in March, when the lamp was cleaned and the ledger opened.<\\/p>\\n"
    "<p>Each morning he wrote the wind, the sea and the sky, in three short lines.<\\/p>\\n"
    "<p>In summer the visitors came, and asked about the light, and he showed them <a href=\\\"\\/links\\\">the list"
    " of every lamp<\\/a> he had kept.<\\/p>\\n"
    "<p>In winter the storms came from the west, and he wrote more than three lines.<\\/p>\\n"
    "<p>By March again the ledger was full, and he began another.<\\/p>"
    "\", \"images\": [{\"src\": \"https://pages.example.test/lamp.png\"}], \"words\": 84, "
    "\"paywalled\": false, \"direction\": \"ltr\"}}";

// GET /api/2/bookmarks/1003/parse: a short one.
inline const char kParse1003[] =
    "{\"metadata\": {\"title\": \"Notes on \\\"tides\\\" \\u2014 a placeholder\"}, "
    "\"content\": {\"body\": \"<p>Two tides a day, give or take.<\\/p>\", \"words\": 6}}";

// 400 for a bookmark Instapaper has no text for (1002), and 401.
inline const char kUnavailable[] = "{\"error\": {\"code\": 400, \"message\": \"Parsed content unavailable\"}}";
inline const char kDenied[] = "{\"error\": {\"code\": 401, \"message\": \"Authentication failed\"}}";

}  // namespace instapaper_answers
