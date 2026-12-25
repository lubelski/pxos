// The font workbench's page: draws text in the pixel fonts as the firmware
// does (src/ui/gfx.cpp's Surface::text, src/ui/text.cpp's wrapText), and
// edits kerning pairs and glyphs in memory until Save writes them through
// the local server (server.py). Plain JS, no libraries.
"use strict";

const $ = (id) => document.getElementById(id);

// ---- Fonts ---------------------------------------------------------------

// fonts[path]: {path, line, ascent, caps, xheight, descent, spacingBoth,
// fallback, hash, saved: {glyphs, kerns}, cur: {glyphs, kerns}}. glyphs:
// Map codepoint -> rows ('#' ink); kerns: Map key -> px, key = l*65536+r.
const fonts = {};
let fontNames = [];
let samples = [];

const kkey = (l, r) => l * 65536 + r;
const kl = (k) => Math.floor(k / 65536);
const kr = (k) => k % 65536;
const hex = (cp) => "U+" + cp.toString(16).toUpperCase().padStart(4, "0");
const chr = (cp) => (cp === 0x20 ? "␠" : String.fromCodePoint(cp));

function fromJson(j) {
  const glyphs = new Map(Object.entries(j.glyphs).map(([cp, rows]) => [Number(cp), rows]));
  const kerns = new Map(j.kerns.map(([l, r, px]) => [kkey(l, r), px]));
  return {
    path: j.path, line: j.line, ascent: j.ascent, caps: j.caps, xheight: j.xheight, descent: j.descent,
    spacingBoth: j.spacingBoth, fallback: j.fallback, hash: j.hash, name: j.meta.font,
    saved: { glyphs, kerns },
    cur: { glyphs: new Map(glyphs), kerns: new Map(kerns) },
  };
}

async function api(path, body) {
  const r = await fetch(path, body === undefined ? {} : {
    method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body),
  });
  const j = await r.json();
  if (!r.ok) {
    const e = new Error(j.error || (j.files || []).flatMap((f) => f.errors || []).join("\n") || r.statusText);
    e.body = j;
    throw e;
  }
  return j;
}

async function loadFont(path) {
  if (!fonts[path]) {
    fonts[path] = fromJson(await api("/api/font?path=" + encodeURIComponent(path)));
    restoreEdits(fonts[path]);
  }
  return fonts[path];
}

// The other style of a family: standard <-> bold in the same folder.
function siblingPath(path) {
  const m = path.match(/^(.*\/)(standard|bold)$/);
  if (!m) return null;
  const other = m[1] + (m[2] === "standard" ? "bold" : "standard");
  return fontNames.includes(other) ? other : null;
}

// ---- Drawing, as the firmware draws ---------------------------------------

function glyphOf(f, cp, which) {
  const g = f[which].glyphs.get(cp);
  return g || f[which].glyphs.get(f.fallback) || [];
}
function kernOf(f, l, r, which) {
  return f[which].kerns.get(kkey(l, r)) || 0;
}
const width = (rows) => (rows.length ? rows[0].length : 0);

// One line's glyphs and where each sits, in px from the line's left: the
// pen moves by each advance, plus the pair's kerning before every character
// but the first (Surface::draw). Characters the font lacks draw its
// fallback box. (The firmware draws a letter built on one the font has,
// such as an accented one, as that letter with a mark under it; the fonts
// in fonts/ have their accented letters, so the page draws the box.)
function setLine(f, cps, opt) {
  const items = [];
  let pen = 0;
  for (let i = 0; i < cps.length; i++) {
    const cp = cps[i];
    const rows = glyphOf(f, cp, opt.which);
    let k = 0;
    if (i > 0 && opt.kerning) k = kernOf(f, cps[i - 1], cp, opt.which);
    pen += k;
    items.push({ cp, x: pen, rows, adv: width(rows), kern: k, i: (opt.offset || 0) + i });
    pen += width(rows);
  }
  return { items, width: pen };
}

// text.cpp's wrapText over code points: at each newline, else after the
// last space that lets the line fit (a space may hang past the edge); a
// word wider than the line breaks where it stops fitting.
function wrap(f, cps, limit, opt) {
  const out = [];
  const n = cps.length;
  const adv = (i, start) => {
    let a = width(glyphOf(f, cps[i], opt.which));
    if (opt.kerning && i > start) a += kernOf(f, cps[i - 1], cps[i], opt.which);
    return a;
  };
  let start = 0;
  for (;;) {
    let pen = 0, lastSpace = -1, i = start, wrapped = false;
    for (; i < n && cps[i] !== 10; i++) {
      if (cps[i] === 32) {
        lastSpace = i;
        pen += adv(i, start);
        continue;
      }
      const a = adv(i, start);
      if (limit > 0 && pen + a > limit && i > start) {
        wrapped = true;
        break;
      }
      pen += a;
    }
    if (!wrapped) {
      out.push([start, i]);
      if (i >= n) return out;
      start = i + 1;
      continue;
    }
    const end = lastSpace >= start ? lastSpace + 1 : i;
    out.push([start, end]);
    start = end;
  }
}

// The Memo view's geometry at a font's line (src/ui/line_layout.h and
// App::drawMemoView): text 16 px from the left in a 436 px column, lines
// px(52) apart, each on a dotted rule px(38) below its top.
function memoGeometry(f) {
  const px = (c) => Math.floor((c * f.line + 16) / 33);
  const tapH = (c) => Math.max(px(c), 44);
  const titleH = tapH(52) + 4;
  return { left: 16, width: 436, pitch: px(52), ruleBelow: px(38), lineTop: titleH + px(80 - 56), titleBand: tapH(52) };
}

// A scene: what to draw, in device px. blocks: [{font, label, lines: [{y,
// x, items, h}]}], rules: [[x, y, w, h]], plus its size.
function buildScene(text, mode, opt) {
  const cps = Array.from(text).map((c) => c.codePointAt(0));
  const shown = [state.font];
  if (state.showSibling && siblingPath(state.font)) shown.push(siblingPath(state.font));
  const scene = { blocks: [], rules: [], w: 0, h: 0, page: mode === "page" };
  let y = 0;
  for (const path of shown) {
    const f = fonts[path];
    if (!f) continue;
    const block = { font: path, lines: [], y0: y };
    if (mode === "page") {
      const g = memoGeometry(f);
      const top = y;
      scene.rules.push([0, top + g.titleBand, 480, 3]);
      const lines = (opt.breaks && opt.breaks[path]) || wrap(f, cps, g.width, opt);
      block.wrapped = lines;
      lines.forEach(([s, e], r) => {
        const ly = top + g.lineTop + r * g.pitch;
        block.lines.push({ y: ly, x: g.left, h: f.line, ...setLine(f, cps.slice(s, e), { ...opt, offset: s }) });
        for (let dx = 0; dx + 2 <= g.width; dx += 6) scene.rules.push([g.left + dx, ly + g.ruleBelow, 2, 1]);
      });
      y = top + Math.max(800, g.lineTop + lines.length * g.pitch + 20);
      scene.w = 480;
    } else {
      const limit = mode === "column" ? 436 : 0;
      const lines = (opt.breaks && opt.breaks[path]) || wrap(f, cps, limit, opt);
      block.wrapped = lines;
      for (const [s, e] of lines) {
        const set = setLine(f, cps.slice(s, e), { ...opt, offset: s });
        block.lines.push({ y, x: 4, h: f.line, ...set });
        scene.w = Math.max(scene.w, set.width + 8);
        y += f.line;
      }
      if (mode === "column") scene.w = Math.max(scene.w, 444);
      y += 6;
    }
    block.y1 = y;
    scene.blocks.push(block);
  }
  scene.h = Math.max(y, 1);
  scene.w = Math.max(scene.w, 1);
  return scene;
}

// The scene as 1-bit pixels.
function rasterize(scene) {
  const { w, h } = scene;
  const px = new Uint8Array(w * h);
  for (const [x, y, rw, rh] of scene.rules)
    for (let yy = y; yy < y + rh; yy++)
      for (let xx = x; xx < x + rw; xx++) if (xx >= 0 && yy >= 0 && xx < w && yy < h) px[yy * w + xx] = 1;
  for (const b of scene.blocks)
    for (const ln of b.lines)
      for (const it of ln.items) {
        const gx = ln.x + it.x;
        it.rows.forEach((row, ry) => {
          const yy = ln.y + ry;
          if (yy < 0 || yy >= h) return;
          for (let rx = 0; rx < row.length; rx++) {
            const xx = gx + rx;
            if (row[rx] === "#" && xx >= 0 && xx < w) px[yy * w + xx] = 1;
          }
        });
      }
  return px;
}

function bitmapCanvas(px, w, h) {
  const c = document.createElement("canvas");
  c.width = w;
  c.height = h;
  const ctx = c.getContext("2d");
  const img = ctx.createImageData(w, h);
  for (let i = 0; i < w * h; i++) {
    const v = px[i] ? 0 : 255;
    img.data[i * 4] = img.data[i * 4 + 1] = img.data[i * 4 + 2] = v;
    img.data[i * 4 + 3] = 255;
  }
  ctx.putImageData(img, 0, 0);
  return c;
}

// Paints 1-bit pixels into `canvas` at `scale` device px to a CSS px; a
// whole scale draws hard pixels, Actual size smooths them as the eye would.
function paint(canvas, px, w, h, scale) {
  const dpr = window.devicePixelRatio || 1;
  const whole = Number.isInteger(scale);
  const back = whole ? scale * Math.max(1, Math.round(dpr)) : scale * dpr;
  canvas.width = Math.max(1, Math.round(w * back));
  canvas.height = Math.max(1, Math.round(h * back));
  canvas.style.width = (w * scale) + "px";
  canvas.style.height = (h * scale) + "px";
  canvas.style.imageRendering = whole ? "pixelated" : "auto";
  const ctx = canvas.getContext("2d");
  ctx.imageSmoothingEnabled = !whole;
  ctx.imageSmoothingQuality = "high";
  ctx.drawImage(bitmapCanvas(px, w, h), 0, 0, canvas.width, canvas.height);
  ctx.setTransform(back, 0, 0, back, 0, 0);
  return ctx;
}

// ---- State -----------------------------------------------------------------

const state = {
  font: null,
  showSibling: false,
  kerning: true,
  layout: "column",
  zoom: "2",
  pair: null,      // [l, r]
  glyph: null,     // codepoint
  scene: null,
  scale: 3,
};
const undoStack = [];
const redoStack = [];

function scaleOf() {
  if (state.zoom === "actual") return Number($("ppi").value || 127) / 220;
  return Number(state.zoom);
}

// An edit: [{path, kind: "kern"|"glyph", key, before, after}], undone as one.
function commit(ops) {
  ops = ops.filter((o) => JSON.stringify(o.before) !== JSON.stringify(o.after));
  if (!ops.length) return;
  for (const o of ops) setValue(o.path, o.kind, o.key, o.after);
  undoStack.push(ops);
  redoStack.length = 0;
  changed();
}
function setValue(path, kind, key, v) {
  const m = kind === "kern" ? fonts[path].cur.kerns : fonts[path].cur.glyphs;
  if (v === null || v === undefined || v === 0) m.delete(key);
  else m.set(key, v);
}
function undo() {
  const ops = undoStack.pop();
  if (!ops) return;
  for (const o of ops.slice().reverse()) setValue(o.path, o.kind, o.key, o.before);
  redoStack.push(ops);
  changed();
}
function redo() {
  const ops = redoStack.pop();
  if (!ops) return;
  for (const o of ops) setValue(o.path, o.kind, o.key, o.after);
  undoStack.push(ops);
  changed();
}

// What differs from the file, for one font.
function unsavedOf(f) {
  const glyphs = [];
  for (const [cp, rows] of f.cur.glyphs) {
    const s = f.saved.glyphs.get(cp);
    if (!s || s.join("\n") !== rows.join("\n")) glyphs.push(cp);
  }
  const kerns = [];
  const keys = new Set([...f.saved.kerns.keys(), ...f.cur.kerns.keys()]);
  for (const k of keys) if ((f.saved.kerns.get(k) || 0) !== (f.cur.kerns.get(k) || 0)) kerns.push(k);
  kerns.sort((a, b) => a - b);
  glyphs.sort((a, b) => a - b);
  return { glyphs, kerns, count: glyphs.length + kerns.length };
}
function editsPayload(f) {
  const u = unsavedOf(f);
  const glyphs = {};
  for (const cp of u.glyphs) glyphs[cp] = f.cur.glyphs.get(cp);
  return {
    path: f.path, hash: f.hash, glyphs,
    kerns: u.kerns.map((k) => [kl(k), kr(k), f.cur.kerns.get(k) || null]),
  };
}
function dirtyFonts() {
  return Object.values(fonts).filter((f) => unsavedOf(f).count);
}

// Unsaved edits survive a reload of the page, kept against the file they
// were made on.
function storeEdits() {
  const all = {};
  for (const f of Object.values(fonts)) if (unsavedOf(f).count) all[f.path] = editsPayload(f);
  try { localStorage.setItem("font-workbench-edits", JSON.stringify(all)); } catch (e) { /* private mode */ }
}
function restoreEdits(f) {
  let all = {};
  try { all = JSON.parse(localStorage.getItem("font-workbench-edits") || "{}"); } catch (e) { return; }
  const e = all[f.path];
  if (!e) return;
  if (e.hash !== f.hash) {
    note("Unsaved edits to " + f.path + " were made on an older copy of the file and were set aside.");
    return;
  }
  for (const [cp, rows] of Object.entries(e.glyphs)) if (f.cur.glyphs.has(Number(cp))) f.cur.glyphs.set(Number(cp), rows);
  for (const [l, r, px] of e.kerns) setValue(f.path, "kern", kkey(l, r), px);
}

// ---- Rendering the page ---------------------------------------------------

const opt = (which) => ({ kerning: state.kerning, which });

function render() {
  const text = $("text").value;
  const scale = scaleOf();
  state.scale = scale;
  const scene = buildScene(text, state.layout, opt("cur"));
  state.scene = scene;
  const px = rasterize(scene);
  paint($("actual1"), px, scene.w, scene.h, 1);
  const ctx = paint($("preview"), px, scene.w, scene.h, scale);
  drawMarks(ctx, scene, scale);
  $("previewLabel").textContent = state.zoom === "actual"
    ? "Actual size (220 px to the inch at " + $("ppi").value + " screen px/in)"
    : "Preview, " + state.zoom + "x" + (state.kerning ? "" : ", kerning off");
  if ($("compare").checked) renderCompare(text, scale);
  renderPair();
  renderGlyph();
  renderPairs();
  renderUnsaved();
}

// Marks over the preview: the pair picked wherever it occurs, and the glyph.
function drawMarks(ctx, scene, scale) {
  const lw = 1 / scale;
  for (const b of scene.blocks) {
    for (const ln of b.lines) {
      ln.items.forEach((it, j) => {
        if (state.glyph !== null && it.cp === state.glyph && b.font === state.font) {
          ctx.fillStyle = "rgba(10,100,216,0.12)";
          ctx.fillRect(ln.x + it.x, ln.y, it.adv, ln.h);
        }
        if (state.pair && j > 0 && ln.items[j - 1].cp === state.pair[0] && it.cp === state.pair[1]) {
          ctx.fillStyle = "rgba(230,120,0,0.85)";
          ctx.fillRect(ln.x + it.x - lw, ln.y + ln.h - 2, 2 * lw, 2);
          ctx.fillRect(ln.x + it.x - lw, ln.y, 2 * lw, 2);
          ctx.fillStyle = "rgba(230,120,0,0.10)";
          const p = ln.items[j - 1];
          ctx.fillRect(ln.x + p.x, ln.y, p.adv + it.adv + it.kern, ln.h);
        }
      });
    }
  }
}

// Saved and edited, each line holding the same characters (the edited
// wrap's), so a change shows where it is and does not reflow the rest.
function renderCompare(text, scale) {
  const b = buildScene(text, state.layout, opt("cur"));
  const breaks = {};
  for (const blk of b.blocks) breaks[blk.font] = blk.wrapped;
  const a = buildScene(text, state.layout, { ...opt("saved"), breaks });
  const pa = rasterize(a), pb = rasterize(b);
  paint($("cmpSaved"), pa, a.w, a.h, scale);
  paint($("cmpEdited"), pb, b.w, b.h, scale);
  const w = Math.max(a.w, b.w), h = Math.max(a.h, b.h);
  const c = $("cmpDiff");
  const ctx = paint(c, new Uint8Array(w * h), w, h, scale);
  let n = 0;
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      const va = x < a.w && y < a.h ? pa[y * a.w + x] : 0;
      const vb = x < b.w && y < b.h ? pb[y * b.w + x] : 0;
      if (!va && !vb) continue;
      ctx.fillStyle = va && vb ? "#bbb" : va ? "#d22" : "#14f";
      if (va !== vb) n++;
      ctx.fillRect(x, y, 1, 1);
    }
  c.title = n + " pixels differ";
}

function pairText(l, r) {
  return chr(l) + chr(r);
}

function renderPair() {
  const f = fonts[state.font];
  const has = !!(state.pair && f);
  $("pairNone").hidden = has;
  $("pairBox").hidden = !has;
  if (!has) return;
  const [l, r] = state.pair;
  const k = kkey(l, r);
  const cur = f.cur.kerns.get(k) || 0, saved = f.saved.kerns.get(k);
  $("pairName").textContent = pairText(l, r);
  $("pairCodes").textContent = hex(l) + " " + hex(r);
  $("pairValue").textContent = (cur > 0 ? "+" : "") + cur;
  const st = $("pairState");
  if (saved === undefined && !cur) st.innerHTML = '<span class="tag">not in the file</span>';
  else if (saved === undefined) st.innerHTML = '<span class="tag new">new, unsaved</span>';
  else if (!cur) st.innerHTML = '<span class="tag dropped">removed, unsaved (file: ' + saved + ")</span>";
  else if (cur !== saved) st.innerHTML = '<span class="tag unsaved">unsaved (file: ' + saved + ")</span>";
  else st.innerHTML = '<span class="tag">in the file</span>';
  const sib = siblingPath(state.font);
  const sf = sib && fonts[sib];
  $("pairSibling").textContent = sf
    ? sf.name + ": " + (sf.cur.kerns.get(k) || 0) + (sf.cur.kerns.get(k) === cur || (!sf.cur.kerns.get(k) && !cur) ? " (in step)" : " (differs)")
    : "";
  // The pair in short context at 6x, with each character's advance.
  const words = [[l, r], [0x48, l, r, 0x48], [0x6E, l, r, 0x6F]];
  const lines = words.map((cps) => setLine(f, cps, { kerning: true, which: "cur" }));
  const w = Math.max(...lines.map((s) => s.width)) + 4, h = lines.length * (f.line + 2);
  const scene = { w, h, rules: [], blocks: [{ lines: lines.map((s, i) => ({ x: 2, y: i * (f.line + 2), h: f.line, ...s })) }] };
  const s = Math.max(2, Math.min(4, Math.floor(400 / w)));
  const ctx = paint($("pairCanvas"), rasterize(scene), w, h, s);
  ctx.fillStyle = "rgba(230,120,0,0.9)";
  scene.blocks[0].lines.forEach((ln) => {
    ln.items.forEach((it, j) => {
      if (j > 0 && ln.items[j - 1].cp === l && it.cp === r) ctx.fillRect(ln.x + it.x - 0.5 / s, ln.y, 1 / s, ln.h);
    });
  });
}

function nudge(d) {
  if (!state.pair) return;
  const [l, r] = state.pair;
  const k = kkey(l, r);
  const f = fonts[state.font];
  const cur = f.cur.kerns.get(k) || 0;
  setPair(Math.max(-127, Math.min(127, cur + d)));
}
function setPair(v) {
  const [l, r] = state.pair;
  const k = kkey(l, r);
  const targets = [state.font];
  const sib = siblingPath(state.font);
  if ($("applyBoth").checked && sib && fonts[sib]) targets.push(sib);
  const ops = [];
  for (const p of targets) {
    const f = fonts[p];
    if (!f.cur.glyphs.has(l) || !f.cur.glyphs.has(r)) continue;  // fontc: both characters in the font
    ops.push({ path: p, kind: "kern", key: k, before: f.cur.kerns.get(k) || 0, after: v });
  }
  commit(ops);
}

function renderPairs() {
  const f = fonts[state.font];
  if (!f) return;
  $("pairsFont").textContent = f.path;
  const keys = [...new Set([...f.saved.kerns.keys(), ...f.cur.kerns.keys()])].sort((a, b) => a - b);
  const q = $("pairFilter").value.trim();
  const match = (k) => {
    if (!q) return true;
    const l = kl(k), r = kr(k), v = String(f.cur.kerns.get(k) || 0);
    if (/^-?\d+$/.test(q)) return v === q;
    if (/^U\+/i.test(q)) return q.toUpperCase().split(/\s+/).every((u) => hex(l) === u || hex(r) === u);
    const cps = Array.from(q).map((c) => c.codePointAt(0));
    if (cps.length === 1) return l === cps[0] || r === cps[0];
    return l === cps[0] && r === cps[1];
  };
  const shown = keys.filter(match);
  $("pairsCount").textContent = "(" + f.cur.kerns.size + " pairs" + (q ? ", " + shown.length + " shown" : "") + ")";
  const rows = shown.map((k) => {
    const cur = f.cur.kerns.get(k) || 0, saved = f.saved.kerns.get(k);
    const cls = [];
    if (state.pair && kkey(state.pair[0], state.pair[1]) === k) cls.push("sel");
    if (!cur) cls.push("dropped");
    let tag = "";
    if (saved === undefined) tag = '<span class="tag new">new</span>';
    else if (!cur) tag = '<span class="tag dropped">removed</span>';
    else if (cur !== saved) tag = '<span class="tag unsaved">was ' + saved + "</span>";
    return '<tr class="' + cls.join(" ") + '" data-k="' + k + '"><td class="pair">' + escapeHtml(pairText(kl(k), kr(k))) +
      '</td><td class="muted">' + hex(kl(k)) + " " + hex(kr(k)) + '</td><td><input type="number" min="-127" max="127" value="' + cur +
      '"></td><td>' + tag + '</td><td><button data-act="' + (cur ? "drop" : "restore") + '">' + (cur ? "×" : "↺") + "</button></td></tr>";
  });
  $("pairs").innerHTML = "<table><tr><th>Pair</th><th>Codes</th><th>px</th><th></th><th></th></tr>" + rows.join("") + "</table>";
}

function escapeHtml(s) {
  return s.replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));
}

// ---- The glyph editor -------------------------------------------------------

const grid = { cell: 16, painting: null, before: null };

function renderGlyph() {
  const f = fonts[state.font];
  const has = state.glyph !== null && f && f.cur.glyphs.has(state.glyph);
  $("glyphNone").hidden = has;
  $("glyphBox").hidden = !has;
  if (!has) {
    $("glyphName").textContent = "";
    $("glyphState").innerHTML = "";
    return;
  }
  const cp = state.glyph;
  const rows = f.cur.glyphs.get(cp), saved = f.saved.glyphs.get(cp);
  const dirty = rows.join("\n") !== saved.join("\n");
  $("glyphName").textContent = chr(cp) + " " + hex(cp);
  $("glyphState").innerHTML = dirty ? '<span class="tag unsaved">unsaved (file: ' + width(saved) + " px)</span>" : '<span class="tag">as in the file</span>';
  $("glyphAdvance").textContent = width(rows);
  const warn = !f.spacingBoth && rows.some((r) => r.endsWith("#"));
  $("glyphWarn").textContent = warn ? "Ink in the last column: fontc wants it blank (the glyph's spacing). Add a column on the right." : "";
  grid.cell = Math.max(8, Math.min(20, Math.floor(250 / Math.max(width(rows), 8)), Math.floor(440 / f.line)));
  drawGrid($("glyphGrid"), f, rows, grid.cell, true);
  drawGrid($("glyphOrig"), f, saved, Math.max(5, Math.floor(grid.cell / 2)), false);
  // Context words, edited and as saved, at 1:1 and 3x.
  const ctxText = $("context").value || defaultContext(cp);
  for (const [id, which] of [["ctxEdited", "cur"], ["ctxSaved", "saved"]]) {
    const cps = Array.from(ctxText).map((c) => c.codePointAt(0));
    const set = setLine(f, cps, { kerning: state.kerning, which });
    const w1 = set.width + 4, h1 = f.line;
    const w = w1 * 3, h = h1 + 4 + h1 * 3;
    const scene = { w, h, rules: [], blocks: [{ lines: [{ x: 2, y: 0, h: f.line, ...set }] }] };
    const one = rasterize({ ...scene, w: w1, h: h1 });
    const px = new Uint8Array(w * h);
    for (let y = 0; y < h1; y++) for (let x = 0; x < w1; x++) {
      const v = one[y * w1 + x];
      px[y * w + x] = v;
      for (let dy = 0; dy < 3; dy++) for (let dx = 0; dx < 3; dx++) px[(h1 + 4 + y * 3 + dy) * w + x * 3 + dx] = v;
    }
    paint($(id), px, w, h, 1);
  }
}

function defaultContext(cp) {
  const c = String.fromCodePoint(cp);
  if (cp === 0x57) return "WAVE Wow wild NoW AWAY";
  if (/[A-Z]/.test(c)) return "H" + c + "H O" + c + "O " + c + "ave " + c + "o" + c + " " + c.toLowerCase() + c;
  if (/[a-z]/.test(c)) return "n" + c + "n o" + c + "o H" + c + "H " + c + c + " " + c.toUpperCase() + c + "e";
  if (/[0-9]/.test(c)) return "0" + c + "1 " + c + c + c + " 1" + c + "9";
  return "H" + c + "H n" + c + "n o" + c + "o";
}

function drawGrid(canvas, f, rows, cell, editable) {
  const w = width(rows), h = f.line;
  const pad = editable ? 30 : 4;
  canvas.width = (w * cell + pad + 2) * (window.devicePixelRatio || 1);
  canvas.height = (h * cell + 2) * (window.devicePixelRatio || 1);
  canvas.style.width = (w * cell + pad + 2) + "px";
  canvas.style.height = (h * cell + 2) + "px";
  canvas.style.imageRendering = "auto";
  const ctx = canvas.getContext("2d");
  const d = window.devicePixelRatio || 1;
  ctx.setTransform(d, 0, 0, d, 0, 0);
  ctx.fillStyle = "#fff";
  ctx.fillRect(0, 0, canvas.width, canvas.height);
  const ox = pad, oy = 1;
  rows.forEach((row, y) => {
    for (let x = 0; x < row.length; x++) {
      ctx.fillStyle = row[x] === "#" ? "#111" : (x === row.length - 1 && !f.spacingBoth ? "#f4f4f4" : "#fff");
      ctx.fillRect(ox + x * cell, oy + y * cell, cell, cell);
    }
  });
  ctx.strokeStyle = "#ddd";
  ctx.lineWidth = 1;
  ctx.beginPath();
  for (let x = 0; x <= w; x++) { ctx.moveTo(ox + x * cell + 0.5, oy); ctx.lineTo(ox + x * cell + 0.5, oy + h * cell); }
  for (let y = 0; y <= h; y++) { ctx.moveTo(ox, oy + y * cell + 0.5); ctx.lineTo(ox + w * cell, oy + y * cell + 0.5); }
  ctx.stroke();
  // The font's lines: caps, x-height, baseline (under row `ascent`), descent.
  const lines = [["caps", f.ascent - f.caps, "#c2410c"], ["x", f.ascent - f.xheight, "#15803d"],
    ["base", f.ascent, "#0a64d8"], ["desc", f.line, "#888"]];
  if (f.caps < f.ascent) lines.unshift(["asc", 0, "#888"]);
  ctx.font = "9px -apple-system, system-ui, sans-serif";
  for (const [name, row, color] of lines) {
    ctx.strokeStyle = color;
    ctx.lineWidth = editable ? 1.5 : 1;
    ctx.beginPath();
    ctx.moveTo(ox - (editable ? 4 : 0), oy + row * cell);
    ctx.lineTo(ox + w * cell, oy + row * cell);
    ctx.stroke();
    if (editable) { ctx.fillStyle = color; ctx.fillText(name, 1, oy + row * cell + (name === "desc" ? -2 : 9)); }
  }
}

function gridCell(ev) {
  const f = fonts[state.font];
  const rect = $("glyphGrid").getBoundingClientRect();
  const x = Math.floor((ev.clientX - rect.left - 30) / grid.cell);
  const y = Math.floor((ev.clientY - rect.top - 1) / grid.cell);
  const rows = f.cur.glyphs.get(state.glyph);
  if (x < 0 || y < 0 || y >= rows.length || x >= width(rows)) return null;
  return [x, y];
}
function paintCell(x, y, ink) {
  const f = fonts[state.font];
  const rows = f.cur.glyphs.get(state.glyph).slice();
  const row = rows[y];
  const c = ink ? "#" : ".";
  if (row[x] === c) return;
  rows[y] = row.slice(0, x) + c + row.slice(x + 1);
  f.cur.glyphs.set(state.glyph, rows);
  render();
}
function glyphEdit(fn) {
  const f = fonts[state.font];
  const before = f.cur.glyphs.get(state.glyph);
  const after = fn(before);
  if (!after || !width(after)) return;
  commit([{ path: state.font, kind: "glyph", key: state.glyph, before, after }]);
}

function openGlyph(q) {
  q = q.trim();
  let cp = null;
  const m = q.match(/^U\+([0-9a-f]{4,6})$/i);
  if (m) cp = parseInt(m[1], 16);
  else if (q) cp = q.codePointAt(0);
  const f = fonts[state.font];
  if (cp === null) return;
  if (!f.cur.glyphs.has(cp)) {
    note(hex(cp) + " is not in " + f.path + "; the workbench edits glyphs the font has.");
    return;
  }
  state.glyph = cp;
  $("context").value = "";
  $("context").placeholder = defaultContext(cp);
  render();
}

// ---- Unsaved, saving, compiling --------------------------------------------

function renderUnsaved() {
  const parts = [];
  let total = 0;
  for (const f of Object.values(fonts)) {
    const u = unsavedOf(f);
    if (!u.count) continue;
    total += u.count;
    const items = [];
    for (const cp of u.glyphs) items.push('<a href="#" data-glyph="' + cp + '" data-font="' + f.path + '">' + escapeHtml(chr(cp)) + "</a> (" + width(f.saved.glyphs.get(cp)) + "→" + width(f.cur.glyphs.get(cp)) + " px)");
    for (const k of u.kerns) {
      const a = f.saved.kerns.get(k), b = f.cur.kerns.get(k);
      items.push('<a href="#" data-pair="' + k + '" data-font="' + f.path + '">' + escapeHtml(pairText(kl(k), kr(k))) + "</a> " +
        (a === undefined ? "new " + b : !b ? "removed (" + a + ")" : a + "→" + b));
    }
    parts.push("<div><b>" + f.path + "</b>: " + items.join(", ") + "</div>");
  }
  $("unsaved").innerHTML = parts.length ? parts.join("") : "Nothing unsaved.";
  $("unsaved").className = parts.length ? "" : "muted";
  $("status").textContent = total ? total + " unsaved" : "all saved";
  $("save").disabled = !total;
  $("undo").disabled = !undoStack.length;
  $("redo").disabled = !redoStack.length;
}

function out(text, isError) {
  $("output").textContent = text;
  $("output").className = isError ? "warn" : "";
}
function note(text) {
  out(text, false);
}

async function save() {
  const dirty = dirtyFonts();
  if (!dirty.length) return;
  try {
    const res = await api("/api/save", { files: dirty.map(editsPayload) });
    for (const r of res.files) {
      const f = fromJson(r.font);
      fonts[r.path] = f;
    }
    undoStack.length = 0;
    redoStack.length = 0;
    storeEdits();
    out("Saved.\n\n" + res.files.map((r) => r.diff).join("\n"), false);
    render();
  } catch (e) {
    out("Not saved:\n" + e.message, true);
  }
}

async function showDiff() {
  const dirty = dirtyFonts();
  const pre = $("diffOut");
  if (!dirty.length) {
    pre.hidden = true;
    return;
  }
  try {
    const res = await api("/api/diff", { files: dirty.map(editsPayload) });
    pre.textContent = res.files.map((r) => (r.errors.length ? "Would not save: " + r.errors.join("; ") + "\n" : "") + r.diff).join("\n");
    pre.hidden = false;
  } catch (e) {
    pre.textContent = e.message;
    pre.hidden = false;
  }
}

async function compile() {
  if (dirtyFonts().length) note("Compiling the files as saved; the unsaved edits are not in them.");
  $("compile").disabled = true;
  try {
    const res = await api("/api/compile", {});
    out("scripts/generate_fonts.sh: " + (res.code === 0 ? "done" : "failed (exit " + res.code + ")") + "\n" + res.output, res.code !== 0);
  } catch (e) {
    out(e.message, true);
  } finally {
    $("compile").disabled = false;
  }
}

// ---- Events ------------------------------------------------------------------

function changed() {
  storeEdits();
  render();
}

// The preview's place under the pointer, in device px, and what is there.
function hit(ev) {
  const rect = $("preview").getBoundingClientRect();
  const x = (ev.clientX - rect.left) / state.scale, y = (ev.clientY - rect.top) / state.scale;
  for (const b of state.scene.blocks)
    for (const ln of b.lines)
      if (y >= ln.y && y < ln.y + ln.h && ln.items.length) return { b, ln, x: x - ln.x };
  return null;
}

async function pickFont(path) {
  state.font = path;
  await loadFont(path);
  const sib = siblingPath(path);
  if (sib) await loadFont(sib);
  $("both").disabled = !sib;
  $("applyBoth").disabled = !sib;
  $("siblingName").textContent = sib ? fonts[sib].name : "the other style";
  if (state.glyph !== null && !fonts[path].cur.glyphs.has(state.glyph)) state.glyph = null;
  $("font").value = path;
  localStorage.setItem("font-workbench-font", path);
  render();
}

function bind() {
  $("font").onchange = () => pickFont($("font").value);
  $("both").onchange = () => { state.showSibling = $("both").checked; render(); };
  $("kerning").onchange = () => { state.kerning = $("kerning").checked; render(); };
  $("layout").onchange = () => { state.layout = $("layout").value; render(); };
  $("zoom").onchange = () => { state.zoom = $("zoom").value; render(); };
  $("ppi").oninput = () => { if (state.zoom === "actual") render(); };
  $("text").oninput = () => render();
  $("sample").onchange = () => { $("text").value = sampleText($("sample").value); render(); };
  $("compare").onchange = () => { $("compareBox").hidden = !$("compare").checked; render(); };
  $("undo").onclick = undo;
  $("redo").onclick = redo;
  $("save").onclick = save;
  $("compile").onclick = compile;
  $("showDiff").onclick = showDiff;
  $("revertAll").onclick = () => {
    const ops = [];
    for (const f of Object.values(fonts)) {
      const u = unsavedOf(f);
      for (const cp of u.glyphs) ops.push({ path: f.path, kind: "glyph", key: cp, before: f.cur.glyphs.get(cp), after: f.saved.glyphs.get(cp) });
      for (const k of u.kerns) ops.push({ path: f.path, kind: "kern", key: k, before: f.cur.kerns.get(k) || 0, after: f.saved.kerns.get(k) || 0 });
    }
    commit(ops);
  };
  $("kernMinus").onclick = () => nudge(-1);
  $("kernPlus").onclick = () => nudge(1);
  $("kernReset").onclick = () => setPair(fonts[state.font].saved.kerns.get(kkey(...state.pair)) || 0);
  $("kernDrop").onclick = () => setPair(0);
  $("pairFilter").oninput = renderPairs;
  $("pairAdd").onclick = () => {
    const cps = Array.from($("pairFilter").value.trim()).map((c) => c.codePointAt(0));
    const f = fonts[state.font];
    if (cps.length !== 2 || !f.cur.glyphs.has(cps[0]) || !f.cur.glyphs.has(cps[1])) {
      note("Type the pair as two characters the font has, such as Wa, then Add.");
      return;
    }
    state.pair = cps;
    render();
  };
  $("pairs").onclick = (ev) => {
    const tr = ev.target.closest("tr[data-k]");
    if (!tr) return;
    const k = Number(tr.dataset.k);
    state.pair = [kl(k), kr(k)];
    const act = ev.target.dataset && ev.target.dataset.act;
    if (act === "drop") setPair(0);
    else if (act === "restore") setPair(fonts[state.font].saved.kerns.get(k) || -1);
    else if (ev.target.tagName !== "INPUT") render();
  };
  $("pairs").onchange = (ev) => {
    const tr = ev.target.closest("tr[data-k]");
    if (!tr || ev.target.tagName !== "INPUT") return;
    const k = Number(tr.dataset.k);
    state.pair = [kl(k), kr(k)];
    const v = Math.max(-127, Math.min(127, Math.round(Number(ev.target.value) || 0)));
    setPair(v);
  };
  $("glyphGo").onclick = () => openGlyph($("glyphSearch").value);
  $("glyphSearch").onkeydown = (ev) => { if (ev.key === "Enter") openGlyph($("glyphSearch").value); };
  $("context").oninput = renderGlyph;
  $("glyphReset").onclick = () => glyphEdit(() => fonts[state.font].saved.glyphs.get(state.glyph));
  $("colAddR").onclick = () => glyphEdit((rows) => rows.map((r) => r + "."));
  $("colDropR").onclick = () => glyphEdit((rows) => rows.map((r) => r.slice(0, -1)));
  $("colAddL").onclick = () => glyphEdit((rows) => rows.map((r) => "." + r));
  $("colDropL").onclick = () => glyphEdit((rows) => rows.map((r) => r.slice(1)));
  $("unsaved").onclick = async (ev) => {
    const a = ev.target.closest("a");
    if (!a) return;
    ev.preventDefault();
    if (a.dataset.font !== state.font) await pickFont(a.dataset.font);
    if (a.dataset.glyph) state.glyph = Number(a.dataset.glyph);
    if (a.dataset.pair) state.pair = [kl(Number(a.dataset.pair)), kr(Number(a.dataset.pair))];
    render();
  };

  // The preview: a click picks the pair at the nearest boundary between two
  // characters; a double-click opens the glyph under the pointer.
  $("preview").addEventListener("click", async (ev) => {
    const h = hit(ev);
    if (!h) return;
    if (h.b.font !== state.font) await pickFont(h.b.font);
    const items = h.ln.items;
    let best = null;
    for (let j = 1; j < items.length; j++) {
      const d = Math.abs(h.x - items[j].x);
      if (!best || d < best.d) best = { d, j };
    }
    if (best) state.pair = [items[best.j - 1].cp, items[best.j].cp];
    render();
  });
  $("preview").addEventListener("dblclick", (ev) => {
    const h = hit(ev);
    if (!h) return;
    const it = h.ln.items.find((t) => h.x >= t.x && h.x < t.x + t.adv) || null;
    if (it) openGlyph(String.fromCodePoint(it.cp));
  });

  // The grid: press and drag paints the opposite of the first cell's state;
  // the whole stroke undoes as one.
  $("glyphGrid").addEventListener("mousedown", (ev) => {
    const c = gridCell(ev);
    if (!c) return;
    const rows = fonts[state.font].cur.glyphs.get(state.glyph);
    grid.before = rows;
    grid.painting = rows[c[1]][c[0]] !== "#";
    paintCell(c[0], c[1], grid.painting);
    ev.preventDefault();
  });
  $("glyphGrid").addEventListener("mousemove", (ev) => {
    if (grid.painting === null) return;
    const c = gridCell(ev);
    if (c) paintCell(c[0], c[1], grid.painting);
  });
  window.addEventListener("mouseup", () => {
    if (grid.painting === null) return;
    grid.painting = null;
    const f = fonts[state.font];
    const after = f.cur.glyphs.get(state.glyph);
    f.cur.glyphs.set(state.glyph, grid.before);
    commit([{ path: state.font, kind: "glyph", key: state.glyph, before: grid.before, after }]);
  });

  window.addEventListener("keydown", (ev) => {
    const typing = ["INPUT", "TEXTAREA", "SELECT"].includes(document.activeElement.tagName);
    const mod = ev.metaKey || ev.ctrlKey;
    if (mod && ev.key.toLowerCase() === "s") { ev.preventDefault(); save(); return; }
    if (mod && ev.key.toLowerCase() === "z" && !typing) { ev.preventDefault(); ev.shiftKey ? redo() : undo(); return; }
    if (typing || mod) return;
    if (ev.key === "ArrowLeft") { ev.preventDefault(); nudge(-1); }
    if (ev.key === "ArrowRight") { ev.preventDefault(); nudge(1); }
  });
  window.addEventListener("beforeunload", (ev) => {
    if (dirtyFonts().length) { ev.preventDefault(); ev.returnValue = ""; }
  });
}

const PRESETS = {
  samples: () => samples.join("\n"),
  pairs: () => [
    "To Ta Te Ty Tr T. T, Va Ve Vo V. Wa We Wo W. Ya Ye Yo Y. LT LV LY",
    "AVAWAY WAVE Wow NoW wavy F. P. r. f. v. -T- -Y- 1-7 j fj gj Project",
  ].join("\n"),
  prose: () => "When the light came in sideways that afternoon, the old wooden table looked almost new. " +
    "We spent an hour moving boxes, sorting papers and finding things we had forgotten we owned: " +
    "a typewriter, two lamps, a jar of very old buttons. Nobody wanted to stop for lunch.",
  alphabet: () => "ABCDEFGHIJKLMNOPQRSTUVWXYZ\nabcdefghijklmnopqrstuvwxyz\n0123456789 .,:;!?'\"()[]{}-–—/\\@#$%&*+=<>",
};
function sampleText(name) {
  return (PRESETS[name] || PRESETS.samples)();
}

async function main() {
  const j = await api("/api/fonts");
  fontNames = j.fonts;
  samples = j.samples.length ? j.samples : ["The quick brown fox jumps over the lazy dog."];
  $("font").innerHTML = fontNames.map((n) => '<option value="' + n + '">' + n + "</option>").join("");
  $("sample").innerHTML = [["samples", "sample_text.py's lines"], ["pairs", "Kerning pairs"], ["prose", "A paragraph"], ["alphabet", "Alphabet"]]
    .map(([v, t]) => '<option value="' + v + '">' + t + "</option>").join("");
  const params = new URLSearchParams(location.search);
  if (params.get("text")) $("text").value = params.get("text");
  else $("text").value = sampleText("samples");
  for (const [k, id] of [["layout", "layout"], ["zoom", "zoom"]]) if (params.get(k)) { $(id).value = params.get(k); state[k] = params.get(k); }
  if (params.get("kerning") === "0") { $("kerning").checked = false; state.kerning = false; }
  bind();
  const first = params.get("font") || localStorage.getItem("font-workbench-font");
  await pickFont(fontNames.includes(first) ? first : (fontNames.includes("compact/standard") ? "compact/standard" : fontNames[0]));
  if (params.get("pair")) state.pair = Array.from(params.get("pair")).map((c) => c.codePointAt(0)).slice(0, 2);
  if (params.get("glyph")) openGlyph(params.get("glyph"));
  if (params.get("compare") === "1") { $("compare").checked = true; $("compareBox").hidden = false; }
  render();
}

main().catch((e) => out("Could not start: " + e.message, true));

// For checks from a headless browser: the 1:1 pixels of a text as drawn.
window.workbench = {
  pixels(text, path, kerning) {
    const f = fonts[path || state.font];
    const cps = Array.from(text).map((c) => c.codePointAt(0));
    const set = setLine(f, cps, { kerning: kerning !== false, which: "cur" });
    const scene = { w: set.width, h: f.line, rules: [], blocks: [{ lines: [{ x: 0, y: 0, h: f.line, ...set }] }] };
    return { w: scene.w, h: scene.h, bits: Array.from(rasterize(scene)).join("") };
  },
  wrap(text, path, limit) {
    const cps = Array.from(text).map((c) => c.codePointAt(0));
    return wrap(fonts[path || state.font], cps, limit, { kerning: true, which: "cur" });
  },
  state, fonts,
};
