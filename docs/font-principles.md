# Font principles

What the second round of PxOS's pixel fonts aims for. There are five
families: Classic, Thin, Compact, Block and Nouveau. The first part holds for
all of them, and for Glance, a small font beside them for text to glance
at. The second gives each family, and Glance, its character.
[fonts.md](fonts.md) describes the fonts as they are today.

Round 2 goes in three steps:

1. These principles.
2. Lowercase, uppercase and common symbols in each family's default
   weight, drawn in Figma and talked through. The drafts go on the device
   to be judged there.
3. The full fonts: every glyph, every style.

Each line says whose it is. "Owner" means the owner decided it, with the
date. "Proposed" means it's still open. "From the drafts" means it came
from drawing the round 2 basics and studying them, and the owner asked for
it to be written in (2026-12-01).

## What native means here

A bitmap face feels native when nothing in it is a reduced copy of
something finer. Every mark is one the grid can make outright. At about
219 pixels to the inch, one pixel is 0.116 mm, near the limit of what the
eye resolves when reading. So a one-pixel feature is seen, but not as a
shape. It reads as a nick.

The first Nouveau draft showed it. Its weight worked, but its 1 px notches
where bowls meet stems, borrowed from how outline fonts thin a join, read
as "trying to be cute". The owner's verdict: "we have helvetica at home".
His question for every family since: with this device's particulars, 1 bit
but 3×, "what is going to feel native and elegant-for-what-it-is?" (Owner,
2026-12-01.)

## Shared principles

1. **Drawn for this panel.** Every glyph is placed pixel by pixel for a
   1-bit panel, with no gray and no smoothing. A drawing is finished when
   it looks right on the device. An enlarged view in Figma only helps find
   the problem. (Owner, when the pixel fonts replaced Inter; see fonts.md.)
2. **Our own drawing.** A family can take its feel and proportions from
   Palm OS, the Sony Clié, the HandEra 330, San Francisco or Helvetica. It
   never takes their outlines or bitmaps: nothing is traced, and no other
   font's files are opened. (Owner: "these do not use the original files
   but are instead a fresh derivation", quoted in fonts.md.)
3. **Native, not reduced.** A family may follow another pixel font at a
   whole multiple of its size. From an outline font it takes only purpose
   and proportions, never a detail of its contour, such as a thinned join, an
   ink trap or a tapered stroke. The test: is there a finer version of this
   glyph somewhere that this one is trying to be? (From the drafts.)
4. **Even steps.** A straight diagonal stroke moves 1 px across every *n*
   rows, with the same *n* along its whole length, and every row is the
   stem's width. A family may instead add one row 1 px wider at every
   step, as long as it does so at every step. Round 1 mixed steps of 3 and
   4 rows in one stroke, and that is what looked janky. (Owner agreed `/`
   looked janky, 2026-12-01. The rule came from the round 1 audit.)
5. **A single pixel moves an edge, never more.** At three pixels to one of
   Palm's, a corner or a dot has room to be shaped: a corner can lose a
   pixel so it reads as a curve, and a dot can lose its corners so it reads
   round, at the weight of the stem. But one pixel is never a stroke, a gap
   or a notch on its own. The exception is the tip of a wedge between two
   strokes. (From the drafts. The owner asked whether a dot could be a plus
   in its 3 × 3 square, 2026-12-01.)
6. **A correction is worth a pixel only if it fixes half a pixel.**
   Strokes should look equal, not measure equal, but here the smallest
   correction is a third of a stem. A 45° stroke gets one more pixel than a
   vertical, because without it the stroke looks a pixel thinner. Round
   letters don't reach past the baseline or the x-height: at this size that
   correction is less than half a pixel, and a whole pixel reads as a bump.
   (From the drafts. The four first drafts all left overshoot out, each
   on its own.)
7. **Strokes meet over at least two rows.** Where strokes join or cross,
   the join is solid and at least two rows deep. Where a glyph can't keep
   its stems and 2 px openings at once, change how it is built, or draw it
   with a lighter pen. Don't squeeze it. (From the drafts. Every drafter
   listed `&` among the glyphs they were least sure of. It packs two loops
   and a crossing into one cap height, and it is the glyph this rule is for.)
8. **A kit of parts.** Each family states its kit in a few lines: its pens,
   its corner, its slopes, its dot and its join. A glyph that needs a part
   outside the kit is redrawn. It doesn't get a part of its own. A fix found
   on one glyph becomes a change to the kit, applied to every glyph it
   touches. (Owner agreed for the diagonals, 2026-12-01. Strengthened from
   the drafts.)
9. **Judge words, not letters.** Spacing and shape are checked in words and
   sentences at real size. A letter that looks right alone but breaks the
   rhythm of a word is redrawn. (Proposed.)

## The families

The width in the second column is the owner's shorthand for a family's
stroke and colour.

| Family | Width | After | Line, capitals, x-height |
|---|---|---|---|
| Classic | 3 | Palm OS 5, PalmOne | 33, 21, 15 (Palm × 3) |
| Thin | 2 | The Sony Clié's thin font | Classic's |
| Compact | 2, at 2/3 scale | Classic, smaller | 22, 14, 10 (Palm × 2) |
| Block | 3 | What the HandEra 330's bold captured | 33, 21, 16 |
| Nouveau | about 2.5 | No other font: this panel's own | 33, 21, 16 |
| Glance | 1 | Compact, smaller still; not a family of the collection | 16, 10, 7 (Palm × 1.5) |

### Classic

Palm OS 5 as PalmOne shipped it: solid and sturdy, without being too
chunky in the regular weight, so Bold still has somewhere to go. (Owner,
2026-12-01.)

- Stems are 3 px both ways. Letters are 1 px wider inside than in round 1,
  so the counters are more open and the type lightens without thinner
  strokes. The owner chose this over thinner horizontals, which made it
  crisper but not Classic. (Owner, 2026-12-01, from three versions of
  `o n e` in Figma.)
- Metrics stay Palm's tripled, so screens laid out for Classic don't move.

### Thin

The Clié's thin font, refined with the fidelity this panel has and the
Clié's didn't. (Owner, 2026-12-01.)

- Stems are 2 px, on Classic's metrics, so switching between Classic and
  Thin moves nothing on screen. (Fonts.md, from round 1.)
- Its counters are already as open as Classic's new ones, so the two
  differ only in stem weight. (From the drafts.)

### Compact

Small and chunky, like Classic. Where Classic is "3 px wide, full height",
Compact is "2 px wide, about 2/3 the scale of Classic". It's not a literal
scale-down: it refines its own shapes where it needs to. (Owner,
2026-12-01.)

- Two-thirds of Classic's Palm × 3 is Palm × 2, the density Palm OS 5 drew
  at: a 22 px line, capitals 14, x-height 10. (From the drafts.)
- Straight strokes are 2 × 2 blocks, and curves and diagonals step 1 px at
  a time, so nothing pinches where two blocks meet only at a corner. (From
  the drafts.)

### Block

The owner asked for a "mostly 3-width" family carrying what the HandEra
330's bold system font captured, in whatever is native to this screen.
Named Block for its vibe. (Owner, 2026-12-01.)

- A built font, not a written one: one 3 px pen both ways, one small round
  on the outside of each turn, square insides and square ends, solid
  joins. Diagonals appear only where a letter is one, so `m` and `w` are
  stems on a bar. (From the drafts.)
- It is sturdy without being dark, because its letters are wide and
  loosely spaced. It sets about 4% wider than Classic. (From the drafts.)
- Its `a` is two-storey, with the roof 2 px shorter than the bowl's width.
  (Owner, 2026-12-01, after trying a foot, a box, a shorter roof and a
  curl.)

### Nouveau

First drafted after San Francisco and Helvetica, Nouveau found its way
back to this panel: the face the device would have shipped with if it had
a type designer on staff. The owner enjoys it, but finds it has "a kind of
'museum' quality", and keeps it for "when that's the right vibe". (Owner,
2026-12-01.)

- 3 px verticals, 2 px horizontals, solid joins. (From the drafts. The
  owner liked this weight in the first draft.)
- It sets its own metrics as it needs to, so layout may shift when it is
  chosen. (Owner, 2026-12-01.)
- It kerns: pairs like `To`, `AV` and `Ty` get their own spacing. This
  needs a change in how text is drawn, and it stays unless it costs speed.
  (Owner, 2026-12-01: "yes it should (unless we get perf problems".)

### Glance

Text that is "not supposed to be read outright, but is supposed to invite
you to tap, or to remind you what you already read" (owner, 2026-12-11),
first the titles in Datebook's week bars. "Let's try a limited char set
in figma at 1.5x" (owner, 2026-12-11).

- Palm's metrics at 1.5 times: a 16 px line, capitals 10, x-height 7, a
  3 px descender. At this panel's density a Palm pixel is 1.5 of these,
  so 1 px here is the finest stroke Palm's own screen could have hinted
  at. (From the drafts.)
- A 1 px pen. A 2 px weight was drawn beside it, and the owner chose the
  1 px (2026-12-12). With a 1 px pen a round corner losing its pixel, and
  a diagonal stepping in 1 px rows, touch only at a corner; that is the
  pen, not a pinch, and principle 6's extra pixel on a 45° stroke made it
  darker than the stems here, so Glance's diagonals stay 1 px. (Owner's
  comments on the rounds: "de-thicken the angled line", "de-blob them a
  little bit".)
- A limited set, a to z, A to Z, figures and a little punctuation, sized
  to what it shows. (Owner, 2026-12-11.)

## Still open

- What the device shows. The drafts and a test card go on the device next:
  notched, solid and cut joins, 1 px against 2 px lines, three dots,
  ascenders 0 to 2 px over the capitals, and an `o` with and without
  overshoot.
- Each family's `&`, under principle 7.
- How each family applies principle 4: no wider rows, or one at every
  step.
- What Bold becomes in each family. That comes after the default
  weights. (Large and Large Bold were dropped on 2026-12-03: every place
  that used them was "reformulated to use standard fonts", the owner's
  words.)
