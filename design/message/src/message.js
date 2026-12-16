// Message page mockups: what POST /text (title, text) shows, one design per theme and two variants each, drawn with
// the theme kit (design/themes/src/engine.js + fonts.js). Samples: a short message with a title, a long one without.
(function (G) {
  const { mix } = G.PH;
  const F = G.FONTS;
  const W = 640, H = 172;
  const rgb = (r, g, b) => (r << 16) | (g << 8) | b;

  const SAMPLES = {
    short: { title: 'Casa', text: 'La cena è pronta!' },
    long: { title: '', text: 'Ricordati di passare in farmacia a ritirare le medicine della nonna prima delle sette.' },
  };
  const TIME = '19:42';

  // ---------------------------------------------------------------- text helpers (as in the assistant mockups)
  const ACC = { 'à': ['a', 'g'], 'è': ['e', 'g'], 'é': ['e', 'a'], 'ì': ['i', 'g'], 'ò': ['o', 'g'], 'ù': ['u', 'g'],
    'À': ['A', 'g'], 'È': ['E', 'g'], 'É': ['E', 'a'], 'Ì': ['I', 'g'], 'Ò': ['O', 'g'], 'Ù': ['U', 'g'] };
  function text8(fb, font, str, x, y, s, c, sh) {
    if (font.upper) {
      str = Array.from(str).map((ch) => (ACC[ch] ? ACC[ch][0].toUpperCase() + "'" : ch)).join('').toUpperCase();
      return fb.text(font, str, x, y, { s, c, sh });
    }
    let cx = x;
    for (const ch of Array.from(str)) {
      const a = ACC[ch], base = a ? a[0] : ch;
      fb.text(font, base, cx, y, { s, c, sh });
      if (a) {
        const r0 = base === base.toUpperCase() ? -3 : 0, c0 = a[1] === 'g' ? 2 : 4;
        if (sh) { fb.rect(cx + c0 * s + sh.dx, y + r0 * s + sh.dy, s, s, sh.c); fb.rect(cx + 3 * s + sh.dx, y + (r0 + 1) * s + sh.dy, s, s, sh.c); }
        fb.rect(cx + c0 * s, y + r0 * s, s, s, c); fb.rect(cx + 3 * s, y + (r0 + 1) * s, s, s, c);
      }
      cx += 8 * s;
    }
    return cx;
  }
  const len8 = (font, str) => (font.upper ? Array.from(str).reduce((n, ch) => n + (ACC[ch] ? 2 : 1), 0) : Array.from(str).length);
  const w8 = (font, str, s) => len8(font, str) * 8 * s - s;
  const VACC = { g: [[-2, 1], [-1, 2]], a: [[-2, 3], [-1, 2]] };
  function text5(fb, str, x, y, p, d, ink) {
    let plain = '';
    const marks = [];
    Array.from(str.toUpperCase()).forEach((ch, i) => { const a = ACC[ch]; if (a) { plain += a[0]; marks.push([i, VACC[a[1]]]); } else plain += ch; });
    const end = fb.vfdText(plain, x, y, p, d, ink);
    for (const [i, pts] of marks) for (const [r, col] of pts) {
      const gx = x + i * 6 * p + col * p, gy = y + r * p;
      if (ink.h != null) fb.rect(gx - 1, gy - 1, d + 2, d + 2, ink.h);
      fb.rect(gx, gy, d, d, ink.c);
    }
    return end;
  }
  const w5 = (str, p) => Array.from(str).length * 6 * p - p;
  // word wrap to n characters a line; null if it needs more than lines
  function wrap(str, n, lines, measure = (s) => Array.from(s).length) {
    const out = [];
    let cur = '';
    for (const word of str.split(/\s+/)) {
      const next = cur ? cur + ' ' + word : word;
      if (measure(next) <= n) cur = next;
      else { if (cur) out.push(cur); cur = word; }
    }
    if (cur) out.push(cur);
    return out.length <= lines ? out : null;
  }
  // the biggest size whose wrap fits: sizes [[scale, charsPerLine, lines], ...]
  function fit(str, sizes, measure) {
    for (const [s, n, l] of sizes) { const w = wrap(str, n, l, measure); if (w) return { s, lines: w }; }
    const [s, n, l] = sizes[sizes.length - 1];
    return { s, lines: (wrap(str, n, 99, measure) || [str]).slice(0, l) };
  }

  // ================================================================ VFD
  const V = { BG: 0x000808, GHOST: 0x082021, HALO: 0x004942, LIT: 0x73F7E6, DIM: 0x42968C, HOT: 0xFF41B5, HOTH: 0x6B1042 };
  // an envelope in VFD dots, 9x7 cells
  const ENV = ['#########', '##.....##', '#.#...#.#', '#..#.#..#', '#...#...#', '#.......#', '#########'];
  function envelope(fb, x, y, p, ink) {
    ENV.forEach((row, j) => Array.from(row).forEach((ch, i) => {
      if (ink.h != null && ch === '#') fb.rect(x + i * p - 1, y + j * p - 1, p, p, ink.h);
      fb.rect(x + i * p, y + j * p, p - 1, p - 1, ch === '#' ? ink.c : ink.g);
    }));
  }
  // A: a departure board. The header holds the envelope, the title in magenta and the time; the message on a grid of
  // ghost cells, as big as it fits.
  function vfdA(fb, m, t) {
    fb.clear(V.BG);
    const blink = Math.floor(t / 600) % 2 === 0;
    envelope(fb, 10, 8, 3, blink ? { c: V.HOT, h: V.HOTH, g: V.GHOST } : { c: V.DIM, g: V.GHOST });
    text5(fb, m.title || 'Messaggio', 46, 8, 3, 2, m.title ? { c: V.HOT, h: V.HOTH } : { c: V.DIM });
    text5(fb, TIME, W - 10 - w5(TIME, 3), 8, 3, 2, { c: V.LIT, h: V.HALO });
    fb.rect(10, 34, W - 20, 1, V.HALO);
    const f = fit(m.text, [[4, 25, 2], [3, 34, 3], [2, 51, 5]]);
    const p = f.s, lh = 7 * p + (p > 2 ? 9 : 6), cols = Math.floor((W - 20 + p) / (6 * p));
    const rows = Math.floor((H - 46) / lh), y0 = 44 + Math.floor((H - 44 - rows * lh) / 2);
    for (let r = 0; r < rows; r++) fb.vfdText(' '.repeat(cols), 10, y0 + r * lh, p, p - 1, { c: V.GHOST, g: V.GHOST });
    const top = Math.floor((rows - f.lines.length) / 2);
    f.lines.forEach((l, i) => text5(fb, l, 10, y0 + (top + i) * lh, p, p - 1, { c: V.LIT, h: V.HALO, g: V.GHOST }));
  }
  // B: a ticker. The title stands in a magenta box on the left; the message runs through big letters from the right.
  function vfdB(fb, m, t) {
    fb.clear(V.BG);
    const p = 5, y = 52, line = m.text + '   *   ';
    const lw = Array.from(line).length * 6 * p, off = Math.floor(t / 14) % lw;
    const boxW = m.title ? Math.max(120, w5(m.title, 3) + 28) : 0;
    fb.clip(boxW + 14, 0, W, H);
    fb.vfdText(' '.repeat(40), boxW + 14 - ((off % (6 * p))), y, p, p - 1, { c: V.GHOST, g: V.GHOST });
    for (let x = W - off; x < W + 6 * p; x += lw) text5(fb, line, x, y, p, p - 1, { c: V.LIT, h: V.HALO });
    for (let x = W - off - lw; x > -lw; x -= lw) text5(fb, line, x, y, p, p - 1, { c: V.LIT, h: V.HALO });
    fb.noClip();
    if (m.title) {
      fb.frame(10, 40, boxW - 6, 60, V.HOT, 2); fb.frame(9, 39, boxW - 4, 62, V.HOTH, 1);
      text5(fb, m.title, 10 + Math.floor((boxW - 6 - w5(m.title, 3)) / 2), 60, 3, 2, { c: V.HOT, h: V.HOTH });
    }
    text5(fb, TIME, 10, 150, 2, 2, { c: V.DIM });
    text5(fb, 'tocca per chiudere', W - 10 - w5('tocca per chiudere', 2), 150, 2, 2, { c: V.DIM });
  }

  // ================================================================ C64-style
  const C = { BLACK: 0x000000, WHITE: 0xFFFFFF, RED: 0x88392F, CYAN: 0x70A4B2, PURPLE: 0x6F3D86, GREEN: 0x588D43,
    BLUE: 0x352879, YELLOW: 0xB8C76F, ORANGE: 0x6F4F25, BROWN: 0x433900, LRED: 0x9A6759, DGREY: 0x444444,
    GREY: 0x6C6C6C, LGREEN: 0x9AD284, LBLUE: 0x6C5EB5, LGREY: 0x959595 };
  // A: the BASIC screen. The title as the boot banner, the message printed in white, READY. and the cursor.
  function c64A(fb, m, t) {
    fb.clear(C.LBLUE);
    fb.rect(6, 6, W - 12, H - 12, C.BLUE);
    const f = F.c64, X = 20;
    const banner = '**** ' + (m.title || 'Messaggio') + ' ****';
    text8(fb, f, banner, Math.floor((W - w8(f, banner, 2)) / 2), 14, 2, C.LBLUE);
    const fl = fit(m.text, [[2, 36, 5]], (s) => len8(f, s));
    let row = 2;
    fl.lines.forEach((l) => text8(fb, f, l, X, 14 + (row++) * 18, 2, C.WHITE));
    row = Math.max(row + 1, 7);
    if (row <= 7) {
      text8(fb, f, 'READY.', X, 14 + row * 18, 2, C.LBLUE);
      if (Math.floor(t / 400) % 2 === 0) fb.rect(X + w8(f, 'READY.', 2) + 6, 14 + row * 18, 16, 16, C.LBLUE);
    }
  }
  // B: loading. The border flashes in raster bars, as a tape loaded; the message on the blue screen.
  function c64B(fb, m, t) {
    const BARS = [C.RED, C.CYAN, C.PURPLE, C.GREEN, C.BLUE, C.YELLOW, C.ORANGE, C.LGREEN, C.LBLUE, C.LRED];
    const seed = Math.floor(t / 60);
    for (let y = 0, k = 0; y < H; k++) { const h = 3 + ((seed * 7 + k * 13) % 9); fb.rect(0, y, W, h, BARS[(seed + k * 3) % BARS.length]); y += h; }
    fb.rect(24, 16, W - 48, H - 32, C.BLUE);
    const f = F.c64, X = 40;
    let row = 0;
    if (m.title) { text8(fb, f, 'FOUND ' + m.title, X, 24, 2, C.LBLUE); row = 2; }
    const fl = fit(m.text, [[2, 34, m.title ? 4 : 6]], (s) => len8(f, s));
    fl.lines.forEach((l) => text8(fb, f, l, X, 24 + (row++) * 18, 2, C.WHITE));
  }

  // ================================================================ Amiga-style
  const A = { BG: 0x0055AA, DEEP: 0x004488, WHITE: 0xFFFFFF, BLACK: 0x000022, OR: 0xFF8800, GREY: 0xAAAAAA };
  function bevel(fb, x, y, w, h, inset) {
    fb.rect(x, y, w, 1, inset ? A.BLACK : A.WHITE); fb.rect(x, y, 1, h, inset ? A.BLACK : A.WHITE);
    fb.rect(x, y + h - 1, w, 1, inset ? A.WHITE : A.BLACK); fb.rect(x + w - 1, y, 1, h, inset ? A.WHITE : A.BLACK);
  }
  // A: a System Request. A requester window over the Workbench: the title in its bar, the message, an OK gadget.
  function amigaA(fb, m, t) {
    fb.clear(A.BG);
    // the screen's title bar behind
    fb.rect(0, 0, W, 12, A.WHITE);
    text8(fb, F.amiga, 'Phosphor', 6, 2, 1, A.BLACK);
    const x = 16, y = 18, w = W - 32, h = H - 26;
    fb.rect(x + 6, y + 6, w, h, A.DEEP);
    fb.rect(x, y, w, h, A.BG); bevel(fb, x, y, w, h, false);
    fb.rect(x + 2, y + 2, w - 4, 20, A.WHITE);
    for (let yy = y + 6; yy < y + 20; yy += 3) fb.rect(x + 30 + w8(F.amiga, m.title || 'Messaggio', 2) + 24, yy, w - 80 - w8(F.amiga, m.title || 'Messaggio', 2), 1, A.BG);
    fb.rect(x + 6, y + 5, 16, 14, A.BG); fb.rect(x + 11, y + 9, 6, 6, A.WHITE);
    text8(fb, F.amiga, m.title || 'Messaggio', x + 30, y + 4, 2, A.BLACK);
    const f = F.amiga, fl = fit(m.text, [[2, 36, 4]], (s) => Array.from(s).length);
    const bodyTop = y + 30, bodyH = h - 30 - 38, lh = 22;
    const ty = bodyTop + Math.floor((bodyH - fl.lines.length * lh) / 2);
    fl.lines.forEach((l, i) => text8(fb, f, l, x + 18, ty + i * lh, 2, A.WHITE, { dx: 2, dy: 2, c: A.BLACK }));
    const bw = 76, bx = x + w - bw - 12, by = y + h - 34, on = t % 4000 > 3700;
    fb.rect(bx, by, bw, 26, on ? A.OR : A.BG); bevel(fb, bx, by, bw, 26, on);
    text8(fb, f, 'OK', bx + Math.floor((bw - w8(f, 'OK', 2)) / 2), by + 5, 2, on ? A.BLACK : A.WHITE);
    text8(fb, f, TIME, x + 18, by + 5, 2, A.BLACK);
  }
  // B: Guru Meditation, for an urgent message (a title starting with "!"): black, a red frame that blinks.
  function amigaB(fb, m, t) {
    fb.clear(0x000000);
    const RED = 0xFF2200, on = t % 1400 < 900;
    if (on) fb.frame(6, 6, W - 12, H - 12, RED, 6);
    const f = F.amiga, title = (m.title || 'Messaggio').replace(/^!/, '');
    const head = 'Guru Meditation #' + title;
    text8(fb, f, head, Math.floor((W - w8(f, head, 2)) / 2), 22, 2, RED);
    const fl = fit(m.text, [[2, 36, 4]], (s) => Array.from(s).length);
    const y0 = 52 + Math.floor((4 - fl.lines.length) * 20 / 2);
    fl.lines.forEach((l, i) => text8(fb, f, l, Math.floor((W - w8(f, l, 2)) / 2), y0 + i * 20, 2, RED));
  }

  // ================================================================ 2600-style
  const T = { BG: 0x000000, PF: 0x181A50, WHITE: 0xECECEC, DIM: 0xA0A0C8, OR: 0xFCBC74, GREEN: 0x5CBA5C };
  const BANDS = [0xFCFC68, 0xFCBC74, 0xFC9C5C, 0xE87C5C, 0xD45C5C, 0xB83C3C];
  // A: the cartridge screen. Playfield stripes, the title big in orange, every line of the message in its own band.
  function atariA(fb, m, t) {
    fb.clear(T.BG);
    const pf = [0xB83C3C, 0xD45C5C, 0xFC9C5C, 0xFCBC74];
    pf.forEach((c, i) => { fb.rect(0, i * 2, W, 2, c); fb.rect(0, H - 2 - i * 2, W, 2, c); });
    let y = 18;
    if (m.title) { text5(fb, m.title, 16, y, 4, 4, { c: T.OR }); text5(fb, TIME, W - 16 - w5(TIME, 3), y + 4, 3, 3, { c: T.GREEN }); y += 44; }
    const f = fit(m.text, m.title ? [[4, 25, 2], [3, 34, 3]] : [[4, 25, 3], [3, 34, 4]]);
    const lh = 7 * f.s + 8;
    f.lines.forEach((l, i) => text5(fb, l, 16, y + i * lh, f.s, f.s, { c: BANDS[(i * 2) % BANDS.length] }));
  }
  // B: Adventure. The message in a room of chunky walls with an open door; the square player blinks by the text.
  function atariB(fb, m, t) {
    fb.clear(T.BG);
    const WALL = 0xD4A04C, BL = 16;
    fb.rect(0, 0, W, BL, WALL); fb.rect(0, H - BL, W, BL, WALL);
    fb.rect(0, 0, BL * 2, H, WALL); fb.rect(W - BL * 2, 0, BL * 2, H, WALL);
    fb.rect(W / 2 - 48, H - BL, 96, BL, T.BG);  // the door
    const f = fit(m.text, m.title ? [[4, 22, 2], [3, 30, 2], [2, 45, 3]] : [[4, 22, 3], [3, 30, 3], [2, 45, 5]]);
    const lh = 7 * f.s + (f.s > 2 ? 10 : 7), th = m.title ? 34 : 0;
    let y = BL + Math.floor((H - 2 * BL - th - f.lines.length * lh + 8) / 2);
    if (m.title) { text5(fb, m.title, 48, y, 3, 3, { c: T.GREEN }); y += th; }
    f.lines.forEach((l, i) => text5(fb, l, 48, y + i * lh, f.s, f.s, { c: T.WHITE }));
    const last = f.lines[f.lines.length - 1];
    if (t % 600 < 400) fb.rect(48 + w5(last, f.s) + 12, y + (f.lines.length - 1) * lh, 4 * f.s + 4, 7 * f.s, BANDS[Math.floor(t / 600) % BANDS.length]);
  }

  const THEMES = {
    vfd: { name: 'VFD', variants: [['a', 'A · Tabellone', vfdA], ['b', 'B · Scorrevole', vfdB]] },
    c64: { name: 'C64-style', variants: [['a', 'A · READY.', c64A], ['b', 'B · Caricamento da nastro', c64B]] },
    amiga: { name: 'Amiga-style', variants: [['a', 'A · System Request', amigaA], ['b', 'B · Guru Meditation (urgente)', amigaB]] },
    atari: { name: '2600-style', variants: [['a', 'A · Cartuccia', atariA], ['b', 'B · Adventure', atariB]] },
  };
  const render = (fb, theme, variant, sample, t) => THEMES[theme].variants.find((v) => v[0] === variant)[2](fb, SAMPLES[sample], t);
  G.PHM = { THEMES, SAMPLES, render, still: 300 };
})(typeof window !== 'undefined' ? window : globalThis);
