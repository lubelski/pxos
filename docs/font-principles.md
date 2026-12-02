# Font principles

What the second round of PxOS's pixel fonts aims for, written before any of
it is drawn. There are four families: Classic, Thin, Mini and Nouveau. The
first part holds for all of them. The second gives each family its
character. [fonts.md](fonts.md) describes the fonts as they are today.

Round 2 goes in three steps:

1. These principles.
2. Lowercase, uppercase and common symbols in each family's default
   weight, drawn in Figma and talked through.
3. The full fonts: every glyph, every style.

Each line says whose it is. "Owner" means the owner decided it, with the
date. "Proposed" means it's the session's reading and still open.

## Shared principles

1. **Drawn for this panel.** Every glyph is placed pixel by pixel for a
   1-bit panel of about 219 pixels to the inch, with no gray and no
   smoothing. A drawing is finished when it looks right on the device. An
   enlarged view in Figma only helps find the problem. (Owner, when the
   pixel fonts replaced Inter; see fonts.md.)
2. **Our own drawing.** A family can take its feel and proportions from
   Palm OS, the Sony Clié, San Francisco or Helvetica. It never takes their
   outlines or bitmaps: nothing is traced, and no other font's files are
   opened. (Owner: "these do not use the original files but are instead a
   fresh derivation", quoted in fonts.md.)
3. **Even steps.** A straight diagonal stroke moves 1 px across every *n*
   rows, with the same *n* along its whole length, and every row is the
   stem's width. Two things looked janky in round 1: steps of 3 and 4 rows
   mixed in one stroke, and the two edges of a stroke stepping on different
   rows. A family may also add one row 1 px wider at every step, as long as
   it does so at every step. (Proposed, from the round 1 audit. The owner
   agreed `/` looked janky, 2026-12-01.)
4. **Shape the small things.** At three pixels to one of Palm's, a dot, a
   corner or the end of a stroke has room to be shaped. A corner can lose a
   pixel so it reads as a curve, and a dot can lose its corners so it reads
   round. The weight stays that of the stem. (Proposed. The owner asked
   whether a dot could be a plus in its 3 × 3 square, 2026-12-01.)
5. **Optical, not literal.** Strokes should look equal, not measure equal.
   A 45° stroke gets one more pixel than a vertical, because it otherwise
   looks thinner. Round letters can reach a pixel past the baseline and the
   x-height so they look as tall as flat ones. (Proposed.)
6. **Judge words, not letters.** Spacing and shape are checked in words and
   sentences at real size. A letter that looks right alone but breaks the
   rhythm of a word is redrawn. (Proposed.)
7. **One rule, many glyphs.** A fix found on one glyph becomes a rule for
   its family, applied to every glyph it touches, rather than a patch on
   one letter. (Proposed for the diagonals, and the owner agreed,
   2026-12-01.)

## The families

| Family | After | Stems | Line, capitals, x-height |
|---|---|---|---|
| Classic | Palm OS 5, PalmOne | 3 px | 33, 21, 15 (Palm × 3) |
| Thin | The Sony Clié's thin font | 2 px | Classic's |
| Mini | Classic, smaller | 2 px | 22, 14, 10 (Palm × 2), proposed |
| Nouveau | San Francisco, Helvetica | up to 3 px | its own |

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

### Mini

Small and chunky, like Classic. Where Classic is "3 px wide, full height",
Mini is "2 px wide, about 2/3 the scale of Classic". It's not a literal
scale-down: it refines its own shapes where it needs to. (Owner,
2026-12-01.)

- Two-thirds of Classic's Palm × 3 is Palm × 2, the density Palm OS 5 drew
  at: a 22 px line, capitals 14, x-height 10. Round 1's Mini is 30, 16 and
  12, so v2 would be noticeably smaller. (Proposed.)
- Round 1's Mini is drawn on 2 × 2 blocks. Its diagonals are blocks
  touching only at their corners, so they pinch at every joint. A hybrid
  keeps the blocks where strokes are straight and steps 1 px through
  diagonals and curves. (Proposed, with candidates in Figma.)

### Nouveau

A refined font built on 3 px, after San Francisco or Helvetica: the
nicest reading this panel can give. (Owner, 2026-12-01.)

- It sets its own metrics as it needs to, so layout may shift when it is
  chosen. (Owner, 2026-12-01.)
- It kerns: pairs like `To`, `AV` and `ry` get their own spacing. This
  needs a change in how text is drawn, and it stays unless it costs speed.
  (Owner, 2026-12-01: "yes it should (unless we get perf problems".)
- Stems may vary within the 3 px, for example 3 px verticals with lighter
  joins, where that reads better. (Proposed.)

## Still open

- How each family applies principle 3: no wider rows, or one at every
  step.
- Whether Mini keeps its 2 × 2 blocks, moves to single pixels, or takes the
  hybrid.
- Nouveau's metrics, and how kerning is stored and drawn.
- What Bold, Large and Large Bold become in each family. That comes after
  the default weights.
