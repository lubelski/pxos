# Books

Books is a barebones EPUB reader, the launcher's books app. Its code, its
files and its log lines keep the name it had until 2026-12-26, Reader
(`app_reader.cpp`, `ReaderData`, `as-reader`, `ui: reader ...`), so what a
device holds carries over. The owner asked for it on 2026-12-04:
"what if we build a barebones epub reader? I don't need font support or
anyting, we just need to lay out the fonts we have. we use bold for
headings. voila. you can read. later we can build a fancy reader that does
the real typogrpahy stuff". So it sets a book's text in the organizer's own
pixel fonts, Bold for headings, and nothing more. Reading the book and
laying out its pages are kept apart (`src/book/` and
`src/ui/reader_layout.cpp`), so a later reader can keep the first and
replace the second.

There was no design round. The screens follow the conventions the other
apps use, and the renders in its pull request are the review.

The screens are written by the host tests as `ui-mono-reader-*.png`,
`ui-mono-turned-...` and their Gray4 versions (`./scripts/host_test.sh
dist/screens`), and by the simulator's `ui-reader`, `ui-reader-restart`
and `ui-reader-covers` cases.

## Where the code is

| Piece | Where | What it is |
|---|---|---|
| Inflate | `src/book/inflate.cpp` | RFC 1951: stored, fixed and dynamic blocks, into a buffer of the size the ZIP directory gives. |
| ZIP | `src/book/zip.cpp` | The central directory, and one entry at a time, checked against its CRC-32. |
| XML | `src/book/xml.cpp`, `xml_text.h` | A forgiving reader of XML and XHTML, and the text decoding (entities, UTF-8, Latin-1). |
| The book | `src/book/epub.cpp` | The container, the package (title, author, spine), the table of contents, and a chapter as blocks. |
| The card | `src/book/card_books.cpp` | The `.epub` files in `/pxos/books/`, read a piece at a time (`CardDriver::readAt`) under the card's lock. |
| The pages | `src/ui/reader_layout.cpp` | A chapter's blocks set into pages for the area and the font. |
| How long it is | `src/ui/reader_map.h` | The book by its chapters' sizes: how far into it a place is, and how long each entry of Contents is. |
| The library | `src/ui/app_reader_library.cpp` | The covers, and their order. |
| The covers' pictures | `src/ui/reader_covers.cpp`, `cover_worker.h` (`cover_worker_esp32.cpp`, `sim/cover_worker.cpp`) | Each book's cover made from its picture, off the UI's loop, and kept in the card's cache. |
| Pictures in the text | `src/ui/reader_pictures.cpp`, `src/ui/app_reader_pictures.cpp` | A chapter's pictures made at their boxes' sizes on the covers' worker and kept in the card's cache, and a picture's view on the whole screen. |
| Pictures | `src/picture/` | A JPEG, PNG or GIF made into a small dithered picture for a box, its size read from its first bytes, its BMP form, and drawing it. GIF's decoder (`codec_gif.cpp`) is written here. Shared with WxOS. |
| The decoders | `third_party/jpegdec/`, `third_party/pngdec/` | JPEGDEC and PNGdec, vendored (each folder's `VENDORED.md`), behind `src/picture/codecs.h`. |
| Beside and over the page | `src/ui/app_reader_bars.cpp` | The side keys, and the strip with the book's line. |
| What it keeps | `src/ui/reader_files.h` | Every book's place and title, in internal flash. |
| The app | `src/ui/app_reader.cpp`, `reader.h` | What is listed, the page, Contents, the taps, and where each book was left (`kReaderState`). |
| Its icon | `src/ui/icons.cpp` | An open book from above, two lines of text on each page, in the icons' 4 px strokes. |
| A sample book | `tools/books/make_sample_epub.py` | A three-chapter book written for this project, for the simulator's card or a device's; with `--pictures`, pictures in its text. |
| Tests | `test/host/test_book.cpp`, `test_picture.cpp`, `test_reader_layout.cpp`, `test_ui_reader.h`, `test_ui_reader_pictures.h`, `test_ui_reader_book.h` and `test_ui_reader_text_pictures.h` (parts of `test_ui.cpp`), `epub_builder.h`, `picture_builder.h`; `sim/scenarios/ui-reader.txt`, `ui-reader-restart.txt`, `ui-reader-covers.txt`, `ui-reader-pictures.txt` | |

All of it is original code for this project but two of the picture
decoders: inflate, ZIP, XML and GIF's LZW are written here, not taken from
miniz, uzlib, expat or AnimatedGIF. JPEG and PNG are decoded by Larry
Bank's JPEGDEC and PNGdec (Apache-2.0;
PNGdec carries zlib's inflate, under the zlib license), as the CrossPoint
Reader firmware does, with two of CrossPoint's patches to JPEGDEC (MIT).
[THIRD_PARTY.md](../THIRD_PARTY.md) lists them.

## Putting books on the card

Copy `.epub` files into the folder `pxos/books` on the microSD card, the
project's own folder ([sd-card.md](sd-card.md)). Books never writes
there, nor makes the folder: when it is not there, the library says where
books go. The one place on the card it writes is its cache, `pxos/cache/`
([Covers](#covers)). A file whose name starts with a dot (a Mac's `._`
copies) is not listed. The library lists at most 200 books. A name may be
as long as the card allows, 255 characters (before 2026-12-05 a name of
more than 81 was silently left out).

To try it with no book of your own:

```
python3 tools/books/make_sample_epub.py the-keepers-year.epub
```

`--cover` gives it a cover picture, and `--pictures` pictures in its text
([Pictures in the text](#pictures-in-the-text)).

## What it reads

- **The book:** `META-INF/container.xml`, the package document it names,
  its `dc:title` and first `dc:creator`, the manifest and the spine (the
  reading order). A spine item that is not HTML (a picture) is passed
  over. Where its cover picture is ([Covers](#covers)).
- **Contents:** EPUB 3's navigation document (`nav epub:type="toc"`), else
  EPUB 2's NCX. An entry that points into the middle of a chapter opens
  that chapter at its start. A book with neither lists its spine items as
  Section 1, Section 2, and so on.
- **A chapter,** one at a time, into blocks: headings (`h1` to `h6`),
  paragraphs, and list items (a bullet, or the number for an `ol`, with
  its `start`). Line breaks (`br`) are kept. A block inside a
  `blockquote` keeps its kind and counts how many quotes it is in. Every
  other element's text flows into the block it is in: `div`, `section`
  and the like end a block; `em`, `b`, `span`, `a` and the like are plain text; a
  table's cells are set side by side, a space apart, a row a block; `pre`
  keeps its spaces and line ends.
- **Pictures:** each `img`, and an `svg`'s first `image` (as a cover page
  or a plate wraps one), is a block of its own, with its alt text
  ([Pictures in the text](#pictures-in-the-text)).
- **Skipped:** CSS, scripts, the rest of `svg`, `math`, `noscript`, and the
  `head`. A chapter with no text and no picture shows "(This part of the
  book has no text.)".
- **Text:** UTF-8, with XML's and HTML 4's named entities (`&eacute;`,
  `&mdash;`, ...) and numeric ones. A byte that is not UTF-8 is read as
  Latin-1, and the C1 range as Windows-1252, which is what a book that is
  not UTF-8 nearly always is. Soft hyphens, zero-width spaces and joiners
  are dropped.
- **Characters the fonts lack** draw as the empty box, the fonts'
  missing-character glyph ([fonts.md](fonts.md)), as everywhere else on
  the device, and take its width in the layout. Characters past U+FFFF
  (most emoji) are among them.

Not read: ZIP64 archives, encrypted entries, compression other than
stored and deflate, and books protected by DRM (a chapter listed in
`META-INF/encryption.xml`; fonts listed there alone, as font obfuscation
does, are fine). Each fails with a sentence on screen.

## Limits and memory

A huge or broken file fails with a sentence, never a crash:

- A ZIP's central directory: at most 8,192 entries and 1 MB. Its end
  record is found with a 1 KB read, or 64 KB when the archive has a
  comment.
- The package, the navigation document and the NCX: at most 512 KB each.
- A chapter: at most 1 MB of XHTML. A larger one shows "This chapter is
  too large to open: N KB, and the most is 1024 KB." on its page, and the
  next page turn goes on to the chapter after it.
- At most 1,000 spine items and 2,000 contents entries.
- A cover picture: at most 2 MB, and 8,192 px a side; a PNG at most 4,096
  px wide (3,072 with transparency), and not interlaced or 16 bits a
  sample. One past these is drawn as a book with no picture.
- A picture in the text: the same, and at most 400 a chapter have their
  sizes read; one past these shows its alt text. Its view on the whole
  screen holds it twice more, 48 KB in 1 bit and 96 KB in 2, while open.
  A book's pictures take at most 16 MB of the card.

One chapter is held at a time: while it is read, its compressed bytes,
its XHTML and its text; after, its text, its blocks (12 bytes each) and
its lines (12 bytes each). All of it is in bulk memory, PSRAM on the device
(`store/memory.h`). A chapter at the 1 MB limit peaks at about 2.5 MB
while it is read (an estimate, not measured on the device); a typical
chapter of 20 to 60 KB of XHTML at well under 200 KB. Leaving Books
lets the chapter and its pages go.

**The stack.** A chapter is read on the UI's task (Arduino's loop task),
which has 16 KB of stack on the device (8 KB until 2026-12-06, when this
was written), often from deep inside a draw: the
first draw of a page loads its chapter. So nothing in the book code keeps
much on the stack. Inflate's tables for a dynamic Huffman block, about 5
KB, were on it at first, and on the device a book's first page took the
task past the end of its stack, from 8,320 bytes deep (the frames, from
the firmware's disassembly: `loop()` 1,104, the draw 704, the Reader's
reading 400, inflate 416, its dynamic block 5,280, building a code 96).
That is past the end of the stack, by a little: whether the stack's
guard caught it at once or memory below the stack was overwritten, to fail
later, depended on what each block wrote. The tables are now taken from
bulk memory, once per entry inflated, and the same chain is about 3 KB
deep.

`scripts/package.sh`, which every build runs, checks this in the built
image: no function of the book code (`book::`), the layout, the Reader's
part of the App, the covers' and pictures' code, or the decoders' main
steps may take more than 1 KB of stack, and the covers' worker
(`coverWorkerTask`, 16 KB) the same 12 KB chain as the UI's task
(`scripts/stack_frames.py`, which reads each function's `entry`
instruction from the ELF's bytes). A function of those whose frame it
cannot read fails the check, as does a pattern that matches no function.
The host tests cannot: their stacks are megabytes.

On the device Books logs its memory and the UI task's stack when it
opens a book, reads a chapter, goes back to its library, and is left:
`ui: heap when=reader_chapter free=... min_free=... largest=...
psram_free=... stack_min_free=... task=loopTask`. `stack_min_free` is the
least of the 16 KB the task has had free since it started, so a value that
falls toward 0 is the warning; `free` and `largest` are internal RAM,
`psram_free` where the chapters go.

## The library

The books are a grid of covers: three by three upright at Compact's line,
two by two at Classic's, and four or three across when turned. A cover is
130 x 194 px at Compact's line and grows with it (195 x 291 at Classic's).
A tap opens its book where it was left, or at its start. One that does not
open says why in an alert ("This file is not an EPUB book.", "This book is
protected (DRM) and can't be read here.", ...). The library lists books
only: a web page opens in the Browser, which draws it with the same page
code ([browser.md](browser.md)).

The books are listed when the library shows, and not when Books comes
back to the book it was left in. The list is kept, and only put in order
again, for as long as the card is the same one as far as the firmware knows:
it is made again after the card is checked (a wake, Use card, Test card, a
read or write that failed), ejected or powered off for sleep, and after a
tapped book was not there. A card swapped without any of those is not
noticed: the slot cannot tell.

A cover has a line of 1 px round it and 3 px at its left, as a spine, and a
shadow of 4 px on its right and under it: every other pixel black, or soft
in Gray4 as a popup's is. On it are the title in Bold (the file's name when
a book has none), a short rule, the author (the package's first
`dc:creator`) above its foot, and, for a book that has been begun, how far
into it the reader is: a line near the foot, thick for that much of it. It
is thin all along when that is not known, which is so of a book begun
before its progress was kept. A title longer than the room above the author
is cut with an ellipsis, and an author of more than two lines. No part
moves when a book is begun.

The tab says "Books", and opens Options. With more than one book, the
order is at the right of the title row, and a tap on it picks another:
**Recent** (the books opened most recently first, then the rest A to Z),
**Title**, or **Author** (by title for one author, and the books with none
last). The choice is kept.

Each book is opened once for its title and author (its directory, container
and package, not a chapter), and the two are kept in flash
([What it keeps in flash](#what-it-keeps-in-flash)), so that after a restart
only books that are new are opened. One that does not open is tried again
after each.

With no books it says "No books", in the middle, and "Put .epub files in the
folder pxos/books on the card."; with no card, or one that cannot be read,
what Files says of it ([files.md](files.md#with-nothing-to-show)). A card that becomes ready while the library shows (just after a
wake, when the card is checked again in the background) is listed then,
and the book last read reopens.

## Covers

A book's cover in the library is its own picture, where it has one that
reads, in the same frame as a drawn cover: the line round it, the spine and
the shadow are the same, and the picture fills what is inside, cut evenly
at its sides or its top and foot to the cover's shape. No title is drawn
over it, since the picture has its own. A book begun has its progress line
on a small white plate over the picture. In dark mode the picture is
itself, not its negative. A book with no picture, or one that cannot be
made into one, is drawn as before, with its title and author.

The picture is found as the CrossPoint Reader finds it, the first of: the
manifest item EPUB 2's `<meta name="cover" content="...">` names, when it is
a picture (`image/...`); the item EPUB 3 marks `properties="cover-image"`;
and the first `img` or SVG `image` in the page the package's `<guide>` calls
the cover (`type="cover"`). JPEG (baseline, and progressive), PNG and GIF
(its first frame) are read, as CrossPoint reads them. A GIF cover marked
bad before GIF was read (2026-12-26) is tried again: its mark says
`unsupported`, and goes when the library next lists the card.

**Made once, kept on the card.** The library is drawn at once with every
cover drawn; then the covers of the page shown that are not made yet are
made from their books, one at a time, off the UI's loop
([Made off the UI's loop](#made-off-the-uis-loop)), and the page is drawn
again once none of its own is left to make, when any of them came as a
picture: one refresh for the page, not one a cover. Until then each is the
drawn cover, in its frame, and the person can turn the page, open a book
or leave meanwhile. Nothing moves: a picture takes the place of the drawn
cover's inside. Each picture is kept in Books'
cache on the card, `pxos/cache/covers/`, as a 1-bit BMP a computer can open,
named by the book's key and its size (`0a1b2c3d-190x287.bmp`). A book with
no picture is marked so (`0a1b2c3d-none`), and one whose picture cannot be
made is too (`0a1b2c3d-bad-gif`), so neither is opened again for nothing.
One that did not open, or ran out of memory, is tried again after a
restart. When the library lists the card, the files of a book no longer on
it are removed (not when the list is cut at 200 books, since the books past
that are still there). A file cut short, by the power going as it was
written, does not read as a picture and is made again.

**At the size it is drawn.** A picture is made at its cover's size in the
font shown, and never scaled again: a dithered picture scaled aliases. So a
font with covers of another size makes its own the first time its library
shows, and the files of each size are kept. The sleep screen's Book cover
is one more size, the whole panel's, `0a1b2c3d-480x800.bmp`, with
`0a1b2c3d-480x800-gray.bmp` beside it in 2 bits (a 4-bit BMP with four
grays), made with the same marks for a book with none or a bad one
([power.md](power.md#the-sleep-screen)).

**How a picture is made** (`src/picture/picture.h`). The file is read whole
from the book into bulk memory, and decoded to gray a row at a time, at the
smallest size still no smaller than the cover: a JPEG at a half, a quarter
or an eighth of its size straight from the decoder, which is how a large
one is cheap. A progressive JPEG is read only from its first scan, at an
eighth, and brought up to the cover's size. Each row goes into a running
average that makes the cover's rows, after the cut to its shape, and each
of those is dithered to black and white (Atkinson's error diffusion, as the
first Macintosh's pictures were) as it comes. Transparent pixels lie on
white. Nothing the size of the whole picture at its own size is held: one
row of sums, three of dither error, and for a JPEG one row of its 8 or 16
px blocks. The decoder's own state is in bulk memory too, about 20 KB for
a JPEG and 70 KB for a PNG, so little of it is on the stack.

The log says what became of each: `ui: reader cover book=0a1b2c3d is=made
source=meta format=jpeg result=ok size=600x900 shrink=2 bytes=123456
box=190x287 ms=640`, `is=` one of `made`, `none`, `bad`, `failed`, or
`not_saved` (made and shown, but the card did not take it), `ms` the
worker's time on it: opening the book, reading its picture, making it and
writing it to the cache.

### Made off the UI's loop

A cover took 0.3 to 1.3 s on the device, and the first page of a library
of nine about 5 s, during which no touch was served
([hardware-journal.md](hardware-journal.md)). So covers are made on a
worker (`CoverWork` in `src/ui/reader_covers.h`), as the web fetch is: the
App, on its tick, hands out one job at a time and takes back what it made;
on the device a FreeRTOS task on core 0, beside the card copy's worker,
runs it (`src/ui/cover_worker_esp32.cpp`, 16 KB of stack), made when a job
waits and ended half a second after the last. Every 100 ms at most, at a
step or between two rows of the decoding, it waits a tick, so that core
0's idle task runs: the task watchdog resets the device when that task has
not run for 60 s ([power.md](power.md#the-watchdog)), and a large picture's decoding has no wait of its own. The simulator runs the job
in its main loop (`sim/cover_worker.cpp`); a host test calls
`CoverWork::work()` itself. The sleep screen's Book cover is made the same
way, after the library's covers of the page shown
([power.md](power.md#the-sleep-screen)), and so are the pictures in a
book's text ([On the covers' worker](#on-the-covers-worker)), one job at a
time between them.

- **When the pictures are drawn.** Once for the page, when none of its
  covers is left to make, since each refresh of the panel takes about half
  a second and flashes. A refresh that happens anyway (a tap, a menu
  closing) draws the pictures that are in by then, and the page is not
  drawn again for them. A page whose covers are all made already, or
  have none, is not drawn again at all.
- **The card.** The worker reads the book and writes the cache through
  `book::Books`, each call under the card's lock, as the UI's reads are:
  the two take turns a read at a time, and a cache file is written whole
  in one call. Sleep, Restart, Eject and Drive power the card down under
  the same lock, so they wait at most for the write in hand, never for
  the decoding, and never cut a file short.
- **Memory.** The book's picture (up to 2 MB), the decoder's state and the
  cover are bulk memory, as before; the worker's stack holds the parse of
  the book's package and the decoder's frames. Inflate's fixed code and
  the zip's CRC table, which were built the first time they were used,
  are built before `main()` (the CRC table by the compiler), so two tasks
  reading books at once never meet them half built.
- **Stopping.** The job in hand stops when the library no longer wants it:
  the page turned (`why=page`), a book opened (`open`), Books left
  (`left`), the font's size changed (`size`), the card listed again or not
  ready (`card`), a sleep (`sleep`) and Drive starting (`drive`). It stops
  at its next step: before the book is opened, before its picture is
  read, or at the decoding's next row (`picture::render()`'s `keepGoing`), and
  writes nothing after. One that had already finished says what it made,
  and its file stays in the cache. A card pulled out makes its reads fail:
  the cover is `failed`, drawn, and tried again when the card is listed
  again.

The log: `ui: reader cover_job queued book=0a1b2c3d kind=library` (or
`kind=sleep`) when a job is handed out; the `ui: reader cover` line above
when it comes back; `ui: reader cover_job cancelled book=... kind=...
why=page` when it is told to stop and `ui: reader cover_job stopped
book=... kind=... ms=...` when it comes back stopped; and `ui: reader
covers drawn page=1 pictures=8 waited_ms=5210` when the page is drawn with
its pictures, `waited_ms` from the first job handed out. On the device the
task logs `ui: cover worker start core=0 stack=16384` and `ui: cover
worker end jobs=9 stack_bytes=16384 stack_min_free=...`.

## Pictures in the text

A picture in a book's text is drawn in its place on the page, 1 bit,
dithered as a cover is. A tap on it shows it on the whole screen in 4-level
gray; any tap or key goes back to the page.

**Placed as CrossPoint places it** (`reader_layout.h`). Each `img`, and an
`svg`'s first `image`, is a block of its own: the text before it ends its
block, and the text after it starts one. The picture keeps its own size in
pixels, made smaller (never larger) to fit the column's width and the
page's height, keeping its shape; it is centered, with half a line above
and below, and goes to the next page (or column) when what is left of this
one is too short for it, as CrossPoint's does. Inside a quote it is set in
as the quote's lines are. A part of the book that is one picture and
nothing else (a cover page, a plate) has it as large as the page holds,
centered both ways. Turned in two columns, each picture fits its column.
Where it differs from CrossPoint: CSS sizes are not read (CrossPoint honors
`width` and `height` from the CSS), and a heading just before a picture is
not carried to the next page with it.

**Laid out before it is made.** Its size comes from its file's first
bytes, read from the book as the chapter opens (8 KB, then 128 KB for a
JPEG with a large camera thumbnail first): a JPEG's frame header, a PNG's
header, a GIF's screen. So the pages are the same before and after the
picture is made, and a place kept as a byte offset opens on the same page:
a picture's block has its alt text as its text, so a page can start at it.
The page is drawn at once with the picture's box as a frame a pixel wide;
the tick then hands the pictures of the page shown, one at a time, to the
covers' worker, off the UI's loop
([On the covers' worker](#on-the-covers-worker)), and the page is drawn
again, once, when none of its own is left to make; or, while some are still
being made, once 1.5 s have passed since the first was handed out and any
are in. Nothing else on the page moves: a picture takes its frame's place.
With none wanted, the next page's are made ahead (in the same chapter), one
at a time, into the card's cache only, so a page turned to is drawn whole
at once: its pictures are read from the card as it is drawn (a 1-bit BMP of
some 10 to 40 KB), with no second step. The page's own pictures are held
while it shows, and let go when it turns.

**What is read.** JPEG (baseline and progressive), PNG and GIF, the first
frame of an animated one, as CrossPoint reads them; GIF's decoder is this
project's own, from the GIF89a specification. A picture that cannot be
shown because of its file (an SVG, a WebP, a missing file, one over 2 MB or
8,192 px a side) is its alt text, centered as a line of the text, or
nothing when it has none; the pages are laid out so. One whose size reads
but that cannot be made (damaged, an interlaced PNG) keeps its frame, with
its alt text in it, and is marked so it is not tried again.

**Kept on the card, per book.** Each picture is kept in
`pxos/cache/pictures/` as a 1-bit BMP at its box's size, named by the
book's key, its path in the book hashed, and its size
(`0a1b2c3d-4e5f6a7b-440x220.bmp`); one that cannot be made is marked
`0a1b2c3d-4e5f6a7b-bad`. They are made only as their pages are shown (and
the page after), never the whole book at once. A font, a margin or a turn
that gives the box another size makes its own, as a cover's does. A book's
files take at most 16 MB of the card; past that its pictures are made each
time they are shown, and not kept. When the library lists the card, the
files of a book no longer on it are removed, with its covers'.

What that costs, as estimates, not measured on the device: a picture as
wide as the text (440 px upright) and half as tall is 12 KB on the card,
and a page-tall one about 40 KB; a book of 50 pictures, all shown, some
1 MB. Making one reads its file from the book (a JPEG of 200 KB to 2 MB)
and decodes it at a half, a quarter or an eighth of its size: the covers'
cost, a few hundred milliseconds to a second or two for a large JPEG on the
device. Reading one back from the card is a 10 to 40 KB read. Opening a
chapter reads 8 KB of each of its pictures for their sizes.

### On the covers' worker

A picture was made on the App's tick, up to 1.5 s of them a pass, and a
large JPEG takes a second or two on the device: the page turn after it, and
every touch, waited. So each is made on the covers' worker (`CoverWork` in
`src/ui/reader_covers.h`, [Made off the UI's loop](#made-off-the-uis-loop)),
as a job of its own kind (`CoverJob::Kind::Text`), with the library's covers
and the sleep screen's: one worker, so one picture is decoded at a time,
and its memory (the picture's file, up to 2 MB, and the decoder's state,
both bulk memory) is held once.

- **What the worker reads.** The App finds the picture's entry in the
  ZIP directory of the book it has open (`book::Book::fileEntry()`) and
  hands that out with the book's file name; the worker opens the book's
  file again, a `book::Source` of its own, and reads that one entry
  (`book::extractEntry()`), so it never touches the App's `Book`, and the
  book's directory and package are not read again. It decodes the picture
  at its box's size and writes it to the cache (`makeBookPicture()` in
  `src/ui/reader_pictures.h`), or its `bad` mark, through `book::Books`
  under the card's lock as the covers do; whether the book's 16 MB has
  room for it was decided when it was handed out. The App takes it back on
  its tick (`ReaderPictures::took()`).
- **Stopping.** The job in hand stops when the page no longer wants it:
  the page turned, or the font, margins or turn giving its box another
  size (`why=page`); the library or the contents shown (`view`); the
  Reader left, or the book closed (`left`); another book open (`book`);
  the card not ready, or listed again (`card`); a sleep (`sleep`); and Drive
  starting (`drive`). It stops at its next step, before the book is opened,
  before the picture is decoded, or at the decoding's next row, and writes
  nothing after. A job that ends while the picture's view is open is
  taken in, and drawn when the view closes. One made for a book or a
  listing the App has forgotten since is not taken in; its file, if it
  wrote one, is found when that book's pictures are listed again.
- **The view** is made on the UI's loop still, when it is tapped, as
  before: the person asked for it, and nothing else is on screen.

**The view.** A tap on a picture (with full screen's bars shown, a tap
first hides them, as anywhere on the page) makes it at the whole screen's
size, as large as the screen holds in its own shape, in 1 bit and in 2,
and shows it over everything, the screen round it white, or black in Dark.
On the device the 1-bit picture is shown with a full refresh, then the
2-bit one in one gray waveform over it, the same pass as the sleep screen's
Book cover ([power.md](power.md#the-gray-pass)); where the panel offers no
gray, memory runs out, or the driver refuses, the 1-bit picture stays. The
tick draws nothing over it while it is open, since a fast refresh would
leave the gray in traces. Any tap or key closes it, and the page is drawn
again with a full refresh, which clears the gray; the driver was given the
1-bit frame back after the gray pass, so that refresh starts clean. Asleep,
it closes, and the wake is back on its page. A tap on a whole-page picture
opens it too: with the side keys off, the page turns by the buttons there.

**Dark.** A picture is itself in the dark, not its negative: on a dark page
it is drawn as it is, and with the system's Dark it is drawn turned, so the
screen's turn puts it back.

The log: `ui: reader picture_job queued book=0a1b2c3d spine=1 n=0
page=shown box=440x220` when a picture is handed to the worker (`page=next`
for one made ahead); then what became of it: `ui: reader picture spine=1
n=0 page=shown is=made format=jpeg result=ok size=1200x600 shrink=2
bytes=123456 box=440x220 ms=640 read_ms=40 decode_ms=580 queued_ms=700
stack_min_free=7200`, `is=` one of `made`, `not_saved`, `bad` or `failed`
(no memory, or the book did not read: tried again when the book is opened
again). `ms` is the worker's time on it, of which `read_ms` opening the
book's file again and reading the picture's, `decode_ms` its decoding, and
the rest the cache's write; `queued_ms` runs from its handing out to the
tick that took it back; `stack_min_free` is the least of the worker's 16 KB
stack ever free, in bytes, when the job ended (0 in the simulator and the
host tests, which have no task). A job told to stop logs `ui: reader
picture_job cancelled book=... spine=1 n=0 why=page`, and `ui: reader
picture_job stopped book=... spine=1 n=0 ms=... queued_ms=...` when it
comes back; and the page drawn with its pictures `ui: reader pictures
drawn page=3 pictures=2 left=0 waited_ms=1240`, `left=1` when it was drawn
at 1.5 s with some still being made, `waited_ms` from the first handed out.
No line names a book or a file. The view: `ui:
reader picture_view n=0 open format=jpeg size=1200x600 box=480x240
gray=made bytes=123456 why=tap ms=900`, then `gray=shown` (or the reason
the pass did not run: `panel`, `memory`, `refused`) and `close why=tap`.
The glue's own line is `ui: picture_gray mode=absolute base=combined
planes_ms=... gray_ms=... cleanup_ms=...`.

## A page

A book's page is full screen by default (see [Full screen](#full-screen)).
When the title row shows, its tab shows the book's title, cut with an
ellipsis to fit, and its right side the page's number in its chapter,
"3 of 12", where another app's picker sits (owner's direction, 2026-12-05:
"I say we move N of M to the top right"). The page has no scroll bar.

The layout (`src/ui/reader_layout.h`):

- Books' Font (below), its Standard for text and its Bold for
  headings. Every heading is the same Bold, whatever its level, but a
  chapter's first (below).
- Lines are the font's line apart (`LineLayout::line`, 33 px at Classic,
  22 at Compact), which already holds the font's leading; a quarter more
  with Line spacing Open ([Preferences](#menus-and-preferences)).
- Words wrap at spaces; a word wider than the line breaks where it stops
  fitting.
- Paragraphs and list items are half a line apart, with no first-line
  indent, or with Paragraphs Indented the other way round.
- A heading has a whole line above it and half a line below, and goes to
  the next page rather than end one.
- A block quote is set in by a line's pitch from each side, and a quote
  inside it by two, which is as far as quotes go in. It has half a line
  above and below it with either Paragraphs choice, and neither its first
  paragraph nor the one after it is indented. This is how KOReader sets
  one, by the owner's side-by-side look at the same page (2026-12-14).
- **A chapter's start.** A chapter whose first block is a heading opens
  like one: three lines down (one, on a page turned sideways, and never
  more than a quarter of the page), in Bold at twice its pixels, centered;
  a heading right after it centered in Standard; a 60 x 2 px rule; two
  lines; then the text. A heading of more than two lines at that size, or
  with a word wider than the line, is drawn at its own. The chapter's other headings are as above, and a
  chapter that starts with anything else is as it was.
- The text is 20 px from the screen's left and right edges, or 36 with
  Margins Wide. That holds turned too, where the text takes the screen's
  whole width ([A page turned](#a-page-turned)). Full screen it is 16 px from the top and the foot, inside
  the black border; with Full screen Off, 12 px (at Classic's line) under
  the title row and above the area's foot.
- **No black border at the left and right**, as the device is held,
  whatever Preferences > Screen says (`App::border()`): the page, and what
  shows over it, goes to the screen's edges there. The top's and the foot's
  stay. The library and Contents keep all four.

**The place** is kept as the chapter (its spine item) and a byte offset in
that chapter's text, never a page number. The same chapter, area and font
always give the same pages, so the same place opens on the same page. After
a change of Font, a turn of the device or, with Full screen Off, the
keyboard opening, it opens on the page that holds that offset.

**Turning pages:**

- The side buttons when they are set to Page up and Page down (the
  default), and the floating bar's Page up and Page down when a slot has
  them. (Up and Down on the device bar did too, until it went on
  2026-12-25.)
- The side keys (below).
- With them Off, a tap on the page: its left third goes back a page, the
  rest goes on. The split favours going on, the common case, and leaves a
  clear target for going back. Full screen, the thirds are of the whole
  screen, and the bands near the top and bottom are not page turns (below).
- On past a chapter's last page is the next chapter's first; back from a
  chapter's first is the last page of the one before. At the book's first
  and last page a turn does nothing.

### A page turned

Turned, the text spans the page's whole width, less the same side margins
as upright. Full screen that is 760 px of 800, or 728 with Margins Wide.
Preferences… > **Turned** sets it in one column or two:

- **2 columns** (the default). Two columns side by side, like a book's
  facing pages, with a gutter as wide as both side margins between them,
  40 px (72 with Margins Wide). So each column keeps the page's margin on
  both of its sides. Full screen each column is 360 px wide, 328 with
  Margins Wide. The text runs down the left column, then the right, and a
  page turn moves on by both. Each column is set exactly as a page of its
  width would be: a chapter's opening sits in the left column, centered
  in it, a block quote is set in within its column, and a heading that
  would end a column goes to the top of the next one.
- **1 column**. One column across the whole width, 760 px full screen.

Two columns is the default because a 760 px line is long to read: about
55 characters at Classic and 85 at Compact, where a 360 px column holds
about 27 and 40, near the upright page's 32 and 50 (counted from the
renders, in the tests' prose). The owner asked for
both on 2026-12-14. Before that a turned page held its lines to the
upright page's 440 px and centered them, which left most of the screen
empty.

Two columns need room: they are used only where the text is wider than
the upright page's line, so with Full screen Off and the keyboard's strip
open beside a turned page it is one column. Upright, Turned changes nothing.

The layout is `layoutChapter()`'s `columns` and `gutter`
(`reader_layout.h`), and `App::readerColumns()` and `readerGutter()`.
Each line keeps its column, and the page draws it at that column's left.

### The side keys

One at each side of the page, as the screen is held: the left goes back, the
right goes on. A touch is on one from the screen's edge to 60 px in, from the
top of the page to its foot; while the bars show, the title row and the
strip take theirs first. **A tap anywhere else on the page shows
the bars or hides them** ([Full screen](#full-screen)), and turns nothing.

Nothing is drawn for them. The owner, after reading with them drawn
(2026-12-12): "the thumb can reach both sides on the X4 so the alternate
direction is just confusing. and given that we don't need the indicator
visible we can go back to the earlier margins on the left and right".

Preferences… > Side keys is **On** (the default) or **Off**, with the taps
that were before them. Contents and the library have none
(`app_reader_bars.cpp`). The preferences' record is version 2 for it: in
version 1 Side keys was Edge, Outline or Off, how they were drawn, and
`readerPrefsUpgrade()` loads Edge and Outline as On. Show keys, when they
were drawn, keeps its place in the record, retired (`AppPref::retired`); a
settings.txt that says Edge or Outline loads as On.

## Full screen

The owner, after reading on the device (2026-12-05): "this feels like the
first app that should be able to do a 'fullscreen mode' when reading. this
would mean we don't show a menubar or the device bar. a tap right is
forward, a tap left goes back. a tap near the top or bottom brings the
device bar and a top bar back overlaying (not shifting down) the text."

- **The page is the whole screen** inside the black border at its top and
  foot: no title row, no strip. Upright that is 480 x 800 (the text
  440 x 768 at no border), turned 800 x 480, where the text is 760 x 448
  in one column or two ([A page turned](#a-page-turned)). Until
  2026-12-14 the turned lines were held to the upright page's 440 px and
  centered. The thirds that turn pages are still
  the whole screen's. The library and Contents keep their title row.
- **A tap shows both bars** over the text, anywhere but on a side key. With
  the side keys Off, a tap near the top or the bottom does:
  near the top is the title row's height (56 px at Classic's line, 48 at
  Compact's), near the bottom 80 px (`kReaderFootReach`, the device bar's
  thickness when it was there), as the screen is held.
  Elsewhere the left third goes back and the rest on.
- **The bars are drawn where they always are**, over the text, which does
  not move or lay out again (design axiom 3): the title row on a white band
  of its own height, with the book's title and "3 of 12", and the strip at
  the foot. Both work as always: the title row opens Book and Options.
- **They hide** on a tap on the text (which turns nothing), or on a page
  turned by a key or a side key. At the book's first or last
  page, where a turn does nothing, it still hides them. There is no
  timeout. A Menu control (a side button set to Menu) shows them with its
  menu. A dialog opened from them (Preferences…, About) leaves them shown,
  and so does a drop on the book's line ([The strip](#the-strip)).
  Opening the book, Contents' Done or a row, and Books opened again
  start with them hidden.
- **The keyboard** opened from the floating bar's Keyboard is drawn over
  the page's foot (turned, over one end), with the title row over its top.
  The text does not move for them, and what they cover is back when the
  keyboard closes. Until 2026-12-25 the page was laid out again between the
  two, which moved the text down.
- **Sleep, the turned screen and the black border** work as on any page:
  the border is drawn over the page's top and foot, the page laid out
  inside it; a wake opens the page full screen with the bars hidden.
- **Preferences…** has **Full screen:** On (the default) or Off. Off, the
  page has its title row as before, the page's number in the
  title row. Its line in a snapshot's settings.txt is
  `reader-full-screen: On`. It is Books' app preferences' second
  value, added at the end, so a record saved before it loads with it On.
- **Refresh:** showing or hiding the bars is one fast refresh, as a page
  turn is: about 0.6 s on the device, no flash. The panel's fast waveform
  drives only the pixels that change, so in effect it repaints the two
  bars' places. It is not counted as a close, so it does not bring the
  every-fifth full refresh nearer. Whether the black bar leaves a ghost
  over the text after it hides is to be seen on the device; the Full
  refresh action clears it.
- **Logs:** `ui: reader bars=shown why=tap` (or `why=menu`),
  `ui: reader bars=hidden why=tap` (or `why=key` with a page turn), and
  the description `ui: shown screen=reader:page page=3/12 overlay=none
  bars=hidden`.

The App's side is small and general: `App::fullScreen()` (Books'
page while reading), `fullScreenRect()` (the
whole screen inside the border, `chrome::borderedScreenRect()`, in the
area's coordinates), and `fullScreenBars_`. `drawScreen()` clips the screen
to that rect and skips the title row and the bar while they are hidden;
`tapAny()` passes the bar's slots by and `tapScreen()` gives the whole
screen to Books.

## The strip

At the foot of the screen (above the device bar until it went), the bars
have a strip with **Library**, **Contents**
and the book's line: out of a book is a tap on the page, and Library. With
Full screen Off the title row is always there, and the
tap shows or hides the strip alone (but with the side keys Off it turns a
page, and there is no strip). In a font whose buttons would leave the line
too short, they are as narrow as their names.

**The book's line** is the whole book: a tick where each chapter starts (a
top-level entry of Contents; one within 4 px of the last is left out),
thick as far as the reader is, and a handle there. How far is by the
chapters' sizes, as in [Contents](#contents).

- **Dragging the handle,** or anywhere on the line, goes by the rules of the
  wide scroll bar ([scrolling.md](scrolling.md)): 12 px of movement or 250 ms
  make it a drag, a step is drawn when the panel is free and the finger is
  not just passing, and 44 px up off the strip it goes back to where reading
  is. Nothing of the page changes until it lifts, and then the page is drawn
  once, with the bars still up. A step draws only the strip and the right of
  the title row, which names the chapter under the handle in place of
  "3 of 12".
- **Within 4 px of a tick,** or of the line's ends, it goes to that: a
  chapter's start. Elsewhere it goes to the page that holds that part of the
  chapter.
- **A ring** stays on the line where reading was when the drag began, until
  the bars hide, however often the handle is moved. Dropped on it, the
  handle goes back to exactly there.
- **A tap** on the line goes there too, but within 10 px of the handle it is
  nothing: it is more likely a drag that was not one.

The title row gives at least 35% of itself to what is at its right, so that
there is room for a chapter's name; a longer title is cut sooner than it was.

Logs: `ui: scroll start`, `step` and `end` as any drag's, with `pages` the
line's width and a page a pixel of it, then `ui: reader goto spine=3/14
place=1076 why=line`. The code is `src/ui/app_reader_bars.cpp`, over
`ScrollDrag::downOnLine()`.

## A dark page

Preferences… > **Page:** Light (the default) or Dark. Dark, Books
fills the page's area black and draws the book's text, the chapter's title
and its rule in white (`App::readerDarkPage()`). Nothing is inverted after
drawing: the strip, the title row, the floating bar, menus and dialogs draw
over the page as they do on a light one, shadows and fills included. On a
black page a menu's Mono shadow, which is black, cannot be seen, so the menu
shows as a white box with its border. Contents and the library stay light.
With the system's Appearance Dark (Preferences > Screen,
[display.md](display.md#appearance)) every page is dark, as this one,
whatever Page says, and the bars, menus and dialogs over it are dark too.
Page chooses only with Light. Books draws the page light then, and
the system turns the screen over once, so a Dark page is never turned
over twice.

## Contents

Book > Contents lists the table of contents, indented by level (three
levels at most), the entry for where the reader is in Bold, on the page
that holds it. A tap opens that chapter at its start; Done goes back to the
page as it was. Up and Down page through a long list. The book's title is
at the right of the title row.

Each entry has a line at the right, as long as its part of the book: the
longest is 160 px, and a name that would run into its line is cut 16 px
before it. A ball on the current entry's line is where reading is.

How long a part is comes from the ZIP's directory, the size of each
chapter's XHTML (`src/ui/reader_map.h`): how many pages the book has is not
known without setting all of it. An entry runs from its chapter (its spine
item) to the next one that has an entry. Of several entries in one chapter
only the first has a line, and is the one in Bold: how far into the chapter
the others point is not read.

## Menus and Preferences

- In a book: **Book** (Library, Contents) and **Options** (Font…,
  Preferences…, About).
- In the library: Options only.
- **Font…** is the font the library, the page and Contents all draw in:
  System (the default), which is the default font (Preferences > Text), or
  any font of the collection. Its dialog has a box for each, System's with
  its name and the others with "Abc" in themselves.
- **Preferences…** is the rest:

  | Preference | Choices |
  |---|---|
  | Line spacing | Normal, or Open: a quarter more between lines |
  | Margins | Normal, 20 px at each side, or Wide, 36 |
  | Paragraphs | Spaced, or Indented: no gap between them, and each one's first line in by a line's height, but for the first in a chapter or after a heading |
  | Side keys | On or Off ([The side keys](#the-side-keys)) |
  | Full screen | On, or Off ([Full screen](#full-screen)) |
  | Page | Light, or Dark ([A dark page](#a-dark-page)) |
  | Turned | 2 columns (the default), or 1 column: a page turned sideways ([A page turned](#a-page-turned)) |
  | Titles | Doubled, or Smoothed: a chapter's title scaled with EPX (Scale2x), which fills the inner corner of each diagonal step and cuts the outer one, so curves step by 1 px, not 2. A trial (2026-12-14): if it reads well it may become the system's way to double any font |

Both dialogs are laid out as Palm's at the foot were, rows close together
(`AppPrefsSpec::atFoot`; Books' and the Browser's, so far), and stand where
every dialog does ([layout.md](layout.md#dialogs)): until 2026-12-27 they
were as wide as the area, at its foot. Their lines in a
snapshot's settings.txt are `reader-font:`, `reader-full-screen:`,
`reader-line-spacing:`, `reader-margins:`, `reader-page:`,
`reader-paragraphs:`, `reader-side-keys:`, `reader-titles:` and
`reader-turned:`. The
record keeps them in the order they were added, so one saved before any of
them loads with it at its default; the dialog has an order of its own
(`AppPrefsSpec::rows`).

## Where it is left (as-reader)

Books keeps an `Unsaved` record, `as-reader`, 74 bytes
([launcher.md](launcher.md#where-each-app-was-left)): the view (the
library, a page, or Contents), **seven books**, the most recently opened
first, each its key and its place, and the library's order. A book's key is a hash of its
file's name and size, so a book renamed or replaced starts again from its
beginning. A place is one number: the spine item in its top 10 bits, the
offset in the low 22. An eighth book pushes the oldest out of it, but its
place is still in the file below.

It is written when Books is left (Home, the launcher's Options >
Preferences from it, sleep, Restart), and when the library is opened from a
book, never on a page turn. Reopening Books opens the book it was left
in, at its place, after a restart or a deep sleep too (the sleep record
names Books' screen, 13). The record holds 16 numbers, so it
raised the most values a spec may have (`kMaxAppPrefs`) from 8 to 16;
the stored format already allowed it.

Logs: `ui: app state load app=reader view=page book=1e75ef4a place=2:0
why=launcher`, `ui: reader open
book=1e75ef4a spine=3/3 place=0 why=reopen` (the book by its key, made from
its file's name and size: its title is not logged),
`ui: reader chapter spine=3/3 bytes=2602 blocks=10 result=ok`, `ui: reader
layout spine=3 pages=6 lines=87 w=440 h=603 line=33` (turned in two
columns it ends `columns=2 column=360 gutter=40`), `ui: reader page
to=2/6 spine=3/3 from=key` (or `from=tap`), and `ui: app state save
app=reader ... why=home`.

## What it keeps in flash

Two files in the store's folder ([storage.md](storage.md)), each with a
CRC-32 (`src/ui/reader_files.h`):

| File | What | Written |
|---|---|---|
| `/store/reader-places.bin` | Every book's place, the one opened last first, and how far into the book that is. At most 500 books, 10 bytes each. | With `as-reader`, when a book's place is not what it was |
| `/store/reader-titles.bin` | Every book's title, author and file's name, by its key: what the library lists, and how the book left open is found again. At most 400 books, and 250 bytes of each. | When a book was read that was not in it |

The seven books of `as-reader` lead the places: a version from before the
file carries them over, and they are what is left if the file is lost. A
file that is missing or damaged is as if it were empty: the titles are read
again, and the older books start at their beginnings. Neither is a person's
record, so no snapshot has them, nor does sync, and nothing is written to
the card.

Logs: `ui: reader files places=12 result=loaded titles=67 result=loaded`
(`none`, or `damaged`), `ui: reader list books=67 read=0 ms=140` (or `ui:
reader list books=67 kept=1`), and `ui:
reader file=reader-places.bin count=12 bytes=131 ok=1`. A new order is
`ui: reader order=title`.

## Refresh

A page turn is one fast refresh, as any change on screen is, and so is
showing or hiding full screen's bars; leaving the
Books is a full one, and every fifth menu or dialog closed is full, as
everywhere ([launcher.md](launcher.md)). There is no full refresh after a
number of page turns: the Full refresh action (Preferences > Keyboard and Buttons > Side Buttons) clears
ghosts by hand. Whether reading wants one every so many turns is to be
judged on the device.

## The card

Books, and the covers' files, are read on the main loop, a piece at a
time, under the card's lock:
the card copy's worker holds it for one file at a time, so a read waits at
most for the file the worker has in hand. The covers' worker reads books
under the same lock, a read at a time ([Made off the UI's
loop](#made-off-the-uis-loop)). Books are read while the card is
mounted and not ejected; another device's card is fine to read books from.
On the device the reads go through FatFs (`f_lseek` and `f_read` through
the driver's DMA buffer). The covers' files are written there too, under
the same lock, each whole in one call (`CardDriver::writeFile`), in
`pxos/cache/` only.

## Checking real books

The host tests build their books from strings. `./scripts/book_check.sh
DIR-OR-FILE...` runs the same book code over EPUB files on a computer,
under the address and undefined-behaviour sanitizers: each book opened,
its contents read, and every chapter read and set into pages at Classic
and Compact, upright. It prints a line a book, `ok`, `refused` (a reason
Books gives, such as `protected` or `chapter_too_large`) or
`failed`, with the chapter count, pages in each font, the largest
chapter's XHTML and text, the text in all, the pictures in the text and
how many of them have sizes that read (the rest show their alt text), the
peak of bulk memory
(everything the book code allocates by the book's size), and the time on
the computer, which says little about the device's. `--chapters` adds a
line a chapter; `--quiet-names` numbers the books instead of naming them.
It writes nothing. Results for books that are not public stay out of the
repository.

## Not checked on the device

Everything above runs in the host tests and the simulator; the firmware
builds. Not yet seen on the device: how long a library of many books takes
to list (each new book's directory, container and package are read), a
chapter's load and layout time, PSRAM use at a large chapter,
ghosting over many fast page turns (on a dark page above all), and books from the wild beyond the
ones built in the tests. Full screen: whether the bands near the top and
bottom are easy to hit and hard to hit by mistake, whether the bezel
hides the text's outer pixels at 16 px from the top and foot without a border, and the
ghost the device bar leaves when it hides. Turned: how two columns of 360
px read against one of 760, and whether the 40 px gutter is enough.
Covers: made off the UI's loop (2026-12-27): whether touches are served
while a page's covers are made, the worker's `stack_min_free`, how long
one takes there beside the UI's own card reads, and the page's
`waited_ms`; the decoders' stack (the static check cannot follow the
calls they make through pointers), how the dither looks on the panel, and
real books' pictures. Pictures in the text: made on the covers' worker
(2026-12-27), whether touches and page turns are served while one is made,
its `read_ms`, `decode_ms` and `queued_ms`, the worker's `stack_min_free`,
and how often a page is drawn twice (`left=1`); how long a
picture takes to read back from the card, a chapter's open
with many pictures (each one's first 8 KB read), the gray pass of the view
on each panel's controller and how it looks, whether the full refresh back
to the page clears its gray, and a tap on a picture against a page turn.
