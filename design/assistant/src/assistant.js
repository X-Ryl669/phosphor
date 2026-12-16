// Assistant page mockups: one 640x172 frame per theme, state, visual and time t (ms), drawn with the theme kit
// (design/themes/src/engine.js + fonts.js). States: idle, listen, think, speak, activate. Visuals: 'kitt' (the
// three-column voice box with a scanner while thinking, in the car's reds on every theme) or 'bot' (a face drawn the
// machine's way).
(function (G) {
  const { mix } = G.PH;
  const F = G.FONTS;
  const W = 640, H = 172;
  const rgb = (r, g, b) => (r << 16) | (g << 8) | b;

  // ---------------------------------------------------------------- strings
  const S = {
    idle: { label: 'Pronto', l1: 'Tieni premuto', l2: 'e parla.', foot: 'xiaozhi.me - connesso' },
    listen: { label: 'Ti ascolto', l1: 'Parla pure...', l2: 'Stacca per inviare.', foot: '16 kHz - opus' },
    think: { label: 'Penso', l1: '"Che tempo fa', l2: 'domani a Napoli?"', foot: 'xiaozhi.me' },
    speak: { label: 'Rispondo', l1: 'Domani sole e 16°,', l2: "un po' più fresco.", foot: 'tocca per interrompere' },
    activate: { label: 'Attivazione', l1: 'Vai su xiaozhi.me', l2: 'e inserisci:', code: '482913', foot: 'aspetto il collegamento...' },
  };
  const TIME = '21:47';
  // idle hint, one every 4 s; the guide: five pages, tap the sides to turn them
  const TIPS = ['Metti radio jazz', 'Timer di 5 minuti', 'Volume al 30', 'Passa al tema Amiga', 'Svegliami alle 7'];
  const tip = (t) => TIPS[Math.floor(t / 4000) % TIPS.length];
  const GUIDE = [
    { k: 'Radio', l: ['Metti la radio', 'Metti radio jazz', 'Spegni la radio'] },
    { k: 'Volume', l: ['Volume al 30', "Alza un po' il volume", 'A che volume sei?'] },
    { k: 'Sveglia', l: ['Svegliami alle 7:30', 'Spegni la sveglia', 'Timer di 5 minuti'] },
    { k: 'Aspetto', l: ['Passa al tema Amiga', 'Fammi vedere il meteo', "Metti l'acquario"] },
    { k: 'Domande', l: ['Che tempo fa domani?', 'Raccontami una barzelletta', 'Quanto fa 12 per 7?'] },
  ];
  const gpage = (t) => Math.floor(t / 3000) % GUIDE.length;

  // ---------------------------------------------------------------- voice signals
  // speech-like envelope 0..1: syllables at ~5 Hz, words with short gaps
  function speech(t, seed) {
    const syl = Math.pow(Math.max(0, Math.sin(t / 62 + seed)), 0.7);
    const word = Math.sin(t / 380 + seed * 2.3) > -0.55 ? 1 : 0.08;
    const phrase = 0.62 + 0.38 * Math.sin(t / 1300 + seed);
    return Math.min(1, syl * word * phrase * (0.85 + 0.15 * Math.sin(t / 23)));
  }
  function level(state, t) {
    if (state === 'listen') return speech(t, 1.1) * 0.95;
    if (state === 'speak') return speech(t * 0.92, 4.2);
    return 0;
  }
  // KITT scanner position 0..1, there and back
  const scanPos = (t, period = 1500) => { const p = (t % period) / period; return p < 0.5 ? p * 2 : 2 - p * 2; };
  // brightness 0..1 of lamp i of n, with the comet tail behind the head
  function scanLamp(i, n, t) {
    let b = 0;
    for (let k = 0; k < 6; k++) {
      const pos = Math.round(scanPos(t - k * 55) * (n - 1));
      if (pos === i) b = Math.max(b, 1 - k * 0.2);
    }
    return b;
  }

  // ---------------------------------------------------------------- text helpers
  const ACC = { 'à': ['a', 'g'], 'è': ['e', 'g'], 'é': ['e', 'a'], 'ì': ['i', 'g'], 'ò': ['o', 'g'], 'ù': ['u', 'g'],
    'À': ['A', 'g'], 'È': ['E', 'g'], 'É': ['E', 'a'], 'Ì': ['I', 'g'], 'Ò': ['O', 'g'], 'Ù': ['U', 'g'] };
  // 8x8 fonts (C64, Amiga). Upper-case-only fonts write accents as an apostrophe, the way all-caps Italian did on
  // those machines; mixed-case fonts get two pixels above the vowel.
  function text8(fb, font, str, x, y, s, c, sh) {
    if (font.upper) {
      str = Array.from(str).map((ch) => (ACC[ch] ? ACC[ch][0].toUpperCase() + "'" : ch)).join('').toUpperCase();
      return fb.text(font, str, x, y, { s, c, sh });
    }
    let cx = x;
    for (const ch of Array.from(str)) {
      const a = ACC[ch];
      const base = a ? a[0] : ch;
      fb.text(font, base, cx, y, { s, c, sh });
      if (a) {
        const up = base === base.toUpperCase();
        const r0 = up ? -3 : 0, c0 = a[1] === 'g' ? 2 : 4, c1 = a[1] === 'g' ? 3 : 3;
        if (sh) { fb.rect(cx + c0 * s + sh.dx, y + r0 * s + sh.dy, s, s, sh.c); fb.rect(cx + c1 * s + sh.dx, y + (r0 + 1) * s + sh.dy, s, s, sh.c); }
        fb.rect(cx + c0 * s, y + r0 * s, s, s, c);
        fb.rect(cx + c1 * s, y + (r0 + 1) * s, s, s, c);
      }
      cx += 8 * s;
    }
    return cx;
  }
  const w8 = (str, s) => Array.from(str).length * 8 * s - s;

  // 5x7 dot-matrix (VFD and 2600). Accents become dots above the capital.
  const VACC = { g: [[-2, 1], [-1, 2]], a: [[-2, 3], [-1, 2]] };
  function text5(fb, str, x, y, p, d, ink) {
    const up = str.toUpperCase();
    let plain = '';
    const marks = [];
    Array.from(up).forEach((ch, i) => {
      const a = ACC[ch];
      if (a) { plain += a[0]; marks.push([i, VACC[a[1]]]); } else plain += ch === '°' && !G.VFD_GLYPHS[0xB0] ? 'o' : ch;
    });
    const end = fb.vfdText(plain, x, y, p, d, ink);
    for (const [i, pts] of marks) for (const [r, col] of pts) {
      const gx = x + i * 6 * p + col * p, gy = y + r * p;
      if (ink.h != null) fb.rect(gx - 1, gy - 1, d + 2, d + 2, ink.h);
      fb.rect(gx, gy, d, d, ink.c);
    }
    return end;
  }
  const w5 = (str, p) => Array.from(str).length * 6 * p - p;

  // ---------------------------------------------------------------- the KITT voice box
  // Three columns of 11 segments, lit from the middle row outwards; the side columns reach less far.
  function voiceBox(fb, va, lvl, t, seg) {
    const rows = 11, half = 5, cols = 3;
    const colGap = Math.round(va.w * 0.07), cw = Math.min(54, Math.floor((va.w - 2 * colGap) / cols));
    const gap = 3, sh = Math.floor((va.h - (rows - 1) * gap) / rows);
    const x0 = va.x + Math.floor((va.w - (cols * cw + 2 * colGap)) / 2);
    const y0 = va.y + Math.floor((va.h - (rows * sh + (rows - 1) * gap)) / 2);
    for (let c = 0; c < cols; c++) {
      const side = c !== 1;
      const jit = side ? 0.62 + 0.12 * Math.sin(t / 47 + c * 2) : 1;
      const reach = lvl <= 0.02 ? -1 : Math.round(lvl * jit * (half + 0.4));
      for (let r = 0; r < rows; r++) {
        const k = Math.abs(r - half);
        seg(fb, x0 + c * (cw + colGap), y0 + r * (sh + gap), cw, sh, k <= reach ? 1 : 0, k, half);
      }
    }
    return { x0, y0, cw, sh, gap, colGap };
  }
  // The front scanner: lamps across the visual area at mid height
  function scanner(fb, va, t, lamp) {
    const n = 8, gap = 4, lw = Math.floor((va.w - (n - 1) * gap) / n), lh = 40;
    const x0 = va.x + Math.floor((va.w - (n * lw + (n - 1) * gap)) / 2), y0 = va.y + Math.floor((va.h - lh) / 2);
    for (let i = 0; i < n; i++) lamp(fb, x0 + i * (lw + gap), y0, lw, lh, scanLamp(i, n, t));
  }
  // idle: the middle row breathes
  const breath = (t) => 0.5 + 0.5 * Math.sin(t / 900);

  // ---------------------------------------------------------------- KITT, the same reds on every theme
  // The car's lamps: a hot core, then ever darker reds down the comet tail; unlit lamps are a deep maroon.
  const KR = { CORE: 0xFF3A1E, HI: 0xF01808, MID: 0xB80800, LOW: 0x780000, DARK: 0x400000, OFF: 0x260404, GLOW: 0x5A0800 };
  // look: glow (VFD halo), snap (pixel width: 2 on the C64, 4 on the 2600), scan (2600 scanlines), bevel (Amiga)
  function kittSeg(look) {
    return (fb, x, y, w, h, on, k) => {
      if (look.snap) { x -= x % look.snap; w -= w % look.snap; }
      const c = !on ? KR.OFF : k <= 1 ? KR.CORE : k <= 3 ? KR.HI : KR.MID;
      if (on && look.glow) fb.rect(x - 1, y - 1, w + 2, h + 2, KR.GLOW);
      fb.rect(x, y, w, h, c);
      if (on && look.scan) for (let j = 1; j < h; j += 2) fb.rect(x, y + j, w, 1, mix(c, 0, 0.3));
      if (on && look.bevel) { fb.rect(x, y, w, 1, 0xFF9A80); fb.rect(x, y + h - 1, w, 1, KR.LOW); }
    };
  }
  function kittLamp(look) {
    return (fb, x, y, w, h, b) => {
      if (look.snap) { x -= x % look.snap; w -= w % look.snap; }
      const c = b > 0.9 ? KR.CORE : b > 0.7 ? KR.HI : b > 0.5 ? KR.MID : b > 0.3 ? KR.LOW : b > 0 ? KR.DARK : KR.OFF;
      if (look.glow && b > 0.5) fb.rect(x - 2, y - 2, w + 4, h + 4, mix(KR.DARK, KR.GLOW, b));
      fb.rect(x, y, w, h, c);
      if (look.scan && b > 0) for (let j = 1; j < h; j += 2) fb.rect(x, y + j, w, 1, mix(c, 0, 0.3));
      if (look.bevel && b > 0.7) fb.rect(x, y, w, 2, 0xFF9A80);
    };
  }
  function kitt(fb, va, state, t, look) {
    if (state === 'think') { scanner(fb, va, t, kittLamp(look)); return; }
    const seg = kittSeg(look);
    const g = voiceBox(fb, va, level(state, t), t, seg);
    if (state === 'idle' || state === 'activate') {
      // the middle lamp breathes
      const b = breath(t), x = g.x0 + g.cw + g.colGap, y = g.y0 + 5 * (g.sh + g.gap);
      kittLamp(look)(fb, x, y, g.cw, g.sh, 0.25 + 0.75 * b);
    }
  }

  // ---------------------------------------------------------------- the bot: one face, drawn the machine's way
  // Face 24 x 23 units (antenna on row -1). Eyes look side to side while thinking (the scanner), blink when idle;
  // the mouth opens with the voice, smiles when idle; a red dot near the ear means the mic is on.
  // st: uw, uh (unit size), paint(fb, x, y, w, h, c, role, i, j) and colors frame, fill, eye, pupil, mouth[], ant, rec, off
  function bot(fb, va, state, t, st) {
    const { uw, uh } = st, fw = 24 * uw, fh = 24 * uh;
    const ox = va.x + Math.floor((va.w - fw) / 2), oy = va.y + uh + Math.floor((va.h - fh) / 2);
    const blk = (i, j, w, h, c, role) => { if (c != null) st.paint(fb, ox + i * uw, oy + j * uh, w * uw, h * uh, c, role, i, j); };
    if (st.under) st.under(fb, va, ox, oy);
    blk(1, 1, 22, 21, st.fill, 'fill');
    blk(1, 0, 22, 1, st.frame, 'frame'); blk(1, 22, 22, 1, st.frame, 'frame');
    blk(0, 1, 1, 21, st.frame, 'frame'); blk(23, 1, 1, 21, st.frame, 'frame');
    blk(11, -1, 2, 1, st.ant, 'ant');
    let look = 0, blink = false;
    if (state === 'think') look = Math.round((scanPos(t, 1800) - 0.5) * 4);
    if (state === 'idle' || state === 'activate') blink = t % 3200 < 160;
    const eye = (cx) => {
      if (blink) { blk(cx, 7, 6, 1, st.eye, 'eye'); return; }
      blk(cx, 4, 6, 6, st.eye, 'eye');
      blk(cx + 2 + look, 6, 2, 2, st.pupil, 'pupil');
    };
    eye(4); eye(14);
    if (state === 'speak' || state === 'listen') {
      const mh = state === 'speak' ? 1 + Math.round(level(state, t) * 5) : 1;
      for (let j = 0; j < mh; j++) blk(6, 18 - Math.floor(mh / 2) + j, 12, 1, st.mouth[Math.min(st.mouth.length - 1, j)], 'mouth');
    } else if (state === 'think') {
      blk(8, 18, 8, 1, st.mouth[st.mouth.length - 1], 'mouth');
    } else {
      blk(6, 18, 12, 1, st.mouth[0], 'mouth'); blk(5, 17, 1, 1, st.mouth[0], 'mouth'); blk(18, 17, 1, 1, st.mouth[0], 'mouth');
    }
    if (state === 'listen') blk(20, 2, 2, 2, t % 800 < 400 ? st.rec : st.off, 'rec');
  }


  // ================================================================ VFD
  const V = { BG: 0x000808, GHOST: 0x082021, FAINT: 0x001010, HALO: 0x004942, LIT: 0x73F7E6, DIM: 0x42968C,
    HOT: 0xFF41B5, HOTH: 0x6B1042 };
  function vfdI(fb, on) {  // the "i" key, bottom right
    const x = 598, y = 140, c = on ? KR.HI : V.LIT;
    fb.rect(x - 1, y - 1, 34, 28, on ? KR.GLOW : V.HALO); fb.rect(x, y, 32, 26, V.BG);
    fb.rect(x, y, 32, 2, c); fb.rect(x, y + 24, 32, 2, c); fb.rect(x, y, 2, 26, c); fb.rect(x + 30, y, 2, 26, c);
    fb.rect(x + 14, y + 6, 4, 3, c); fb.rect(x + 14, y + 11, 4, 9, c);  // a lower-case i: the 5x7 font only has capitals
  }
  function vfdGuide(fb, t) {
    fb.clear(V.BG);
    const g = gpage(t);
    let x = 10;
    GUIDE.forEach((e, i) => {
      const on = i === g;
      text5(fb, e.k, x, 10, 2, 2, on ? { c: KR.HI, h: KR.GLOW } : { c: V.DIM });
      if (on) fb.rect(x, 28, w5(e.k, 2), 2, KR.HI);
      x += w5(e.k, 2) + 22;
    });
    GUIDE[g].l.forEach((l, i) => {
      text5(fb, '>', 14, 44 + i * 32, 3, 2, { c: KR.HI, h: KR.GLOW });
      text5(fb, '"' + l + '"', 40, 44 + i * 32, 3, 2, { c: V.LIT, h: V.HALO, g: V.GHOST });
    });
    text5(fb, '< tocca i lati per sfogliare >', 10, 152, 2, 2, { c: V.DIM });
    vfdI(fb, true);
  }
  function vfd(fb, state, vis, t) {
    if (state === 'guide') return vfdGuide(fb, t);
    fb.clear(V.BG);
    const va = { x: 10, y: 8, w: 206, h: 156 };
    if (vis === 'kitt') kitt(fb, va, state, t, { glow: true });
    else {
      // dot matrix: every unit is a VFD dot, the unlit ones show as ghosts
      const p = 6;
      for (let y = va.y; y < va.y + va.h - 4; y += p) for (let x = va.x + 1; x < va.x + va.w - 4; x += p) fb.rect(x, y, 4, 4, V.GHOST);
      bot(fb, va, state, t, { uw: p, uh: p, frame: V.LIT, fill: null, eye: V.LIT, pupil: V.BG, mouth: [KR.HI, KR.HI, V.LIT, V.LIT, V.LIT, V.LIT],
        ant: KR.HI, rec: KR.HI, off: V.GHOST, under: () => {},
        paint: (fb, x, y, w, h, c) => {
          const halo = c === KR.HI ? KR.GLOW : c === V.BG ? null : V.HALO;
          for (let j = 0; j < h; j += p) for (let i = 0; i < w; i += p) {
            const gx = x + i, gy = y + j;
            if (halo != null) fb.rect(gx - 1, gy - 1, 6, 6, halo);
            fb.rect(gx, gy, 4, 4, c === V.BG ? V.GHOST : c);
          }
        } });
    }
    // right panel
    const s = S[state], X = 236;
    text5(fb, 'Assistente', X, 10, 2, 2, { c: V.DIM });
    text5(fb, s.label, X + w5('Assistente ', 2) + 6, 10, 2, 2, { c: KR.HI, h: KR.GLOW });
    text5(fb, TIME, W - 10 - w5(TIME, 2), 10, 2, 2, { c: V.LIT, h: V.HALO });
    if (state === 'activate') {
      text5(fb, s.l1, X, 36, 2, 2, { c: V.LIT, h: V.HALO });
      text5(fb, s.l2, X, 58, 2, 2, { c: V.DIM });
      fb.seg(s.code, X, 80, 38, 56, 7, 10, { c: KR.HI, h: KR.GLOW, g: V.GHOST });
    } else {
      const ink = { c: V.LIT, h: V.HALO, g: V.GHOST };
      const blank = ' '.repeat(22);
      fb.vfdText(blank, X, 44, 3, 2, { c: V.GHOST, g: V.GHOST });
      fb.vfdText(blank, X, 80, 3, 2, { c: V.GHOST, g: V.GHOST });
      text5(fb, s.l1, X, 44, 3, 2, ink);
      text5(fb, s.l2, X, 80, 3, 2, ink);
      if (state === 'listen' && Math.floor(t / 500) % 2) fb.rect(X + w5(s.l1, 3) + 8, 44, 12, 21, KR.HI);
    }
    if (state === 'idle') {
      text5(fb, 'Prova:', X, 152, 2, 2, { c: V.DIM });
      text5(fb, '"' + tip(t) + '"', X + w5('Prova: ', 2), 152, 2, 2, { c: V.LIT, h: V.HALO });
      vfdI(fb, false);
    } else text5(fb, s.foot, X, 152, 2, 2, { c: V.DIM });
  }

  // ================================================================ C64-style
  const C = { BLACK: 0x000000, WHITE: 0xFFFFFF, RED: 0x88392F, CYAN: 0x70A4B2, PURPLE: 0x6F3D86, GREEN: 0x588D43,
    BLUE: 0x352879, YELLOW: 0xB8C76F, ORANGE: 0x6F4F25, BROWN: 0x433900, LRED: 0x9A6759, DGREY: 0x444444,
    GREY: 0x6C6C6C, LGREEN: 0x9AD284, LBLUE: 0x6C5EB5, LGREY: 0x959595 };
  function c64I(fb) {  // a reversed "i" key, as the C64 showed keys
    fb.rect(592, 134, 32, 24, C.LBLUE);
    text8(fb, F.c64, 'i', 600, 138, 2, C.BLUE);
  }
  function c64Guide(fb, t) {
    fb.clear(C.LBLUE);
    fb.rect(6, 6, W - 12, H - 12, C.BLUE);
    const g = gpage(t), f = F.c64, X = 20;
    const line = (str, row, c) => text8(fb, f, str, X, 14 + row * 18, 2, c);
    line('COSA PUOI DIRMI', 0, C.LBLUE);
    const pg = GUIDE[g].k + ' ' + (g + 1) + '/' + GUIDE.length;
    text8(fb, f, pg, W - 22 - w8(pg.toUpperCase(), 2), 14, 2, C.YELLOW);
    line('LIST', 1, C.LBLUE);
    GUIDE[g].l.forEach((l, i) => line((i + 1) * 10 + ' "' + l + '"', 2 + i, C.WHITE));
    line('READY.', 6, C.LBLUE);
    line('< > SFOGLIA', 7, C.LBLUE);
    if (Math.floor(t / 400) % 2 === 0) fb.rect(X + w8('< > SFOGLIA', 2) + 4, 14 + 7 * 18, 16, 16, C.LBLUE);
    c64I(fb);
  }
  function c64(fb, state, vis, t) {
    if (state === 'guide') return c64Guide(fb, t);
    fb.clear(C.LBLUE);
    fb.rect(6, 6, W - 12, H - 12, C.BLUE);
    const va = { x: 16, y: 14, w: 186, h: 144 };
    if (vis === 'kitt') kitt(fb, va, state, t, { snap: 2 });
    else bot(fb, va, state, t, { uw: 8, uh: 6, frame: C.LGREY, fill: C.GREY, eye: C.CYAN, pupil: C.BLACK,
      mouth: [0xB86962, C.RED, C.LRED, C.RED, C.LRED, C.RED], ant: C.YELLOW, rec: 0xB86962, off: C.GREY,
      // PETSCII-ish: a dark outline one pixel pair wide around the head
      under: (fb, va, ox, oy) => fb.rect(ox - 2, oy - 2, 24 * 8 + 4, 23 * 6 + 4, C.BLACK),
      paint: (fb, x, y, w, h, c) => fb.rect(x & ~1, y, w & ~1, h, c) });
    const s = S[state], X = 218, f = F.c64;
    const line = (str, row, c) => text8(fb, f, str, X, 14 + row * 18, 2, c);
    line('**** ASSISTENTE ****', 0, C.LBLUE);
    const cur = Math.floor(t / 400) % 2 === 0;
    const cursorAt = (str, row) => { if (cur) fb.rect(X + w8(str.toUpperCase(), 2) + 4, 14 + row * 18, 16, 16, C.LBLUE); };
    if (state === 'idle') {
      line('READY.', 2, C.LBLUE); line(s.l1, 3, C.WHITE); line(s.l2, 4, C.WHITE); cursorAt(s.l2, 4);
      line('PROVA:', 6, C.LBLUE); line('"' + tip(t) + '"', 7, C.YELLOW); c64I(fb);
    }
    if (state === 'listen') { line('LISTEN "MIC",1', 2, C.LBLUE); line(s.l1, 3, C.WHITE); cursorAt(s.l1, 3); line(s.l2, 5, C.LGREY); }
    if (state === 'think') { line(s.l1, 2, C.WHITE); line(s.l2, 3, C.WHITE); line('SEARCHING FOR', 5, C.LBLUE); line('LA RISPOSTA', 6, C.LBLUE); cursorAt('LA RISPOSTA', 6); }
    if (state === 'speak') { line('RUN', 2, C.LBLUE); line(s.l1, 3, C.WHITE); line(s.l2, 4, C.WHITE); line('READY.', 6, C.LBLUE); }
    if (state === 'activate') {
      line(s.l1, 2, C.WHITE); line(s.l2, 3, C.LBLUE);
      text8(fb, f, s.code.slice(0, 3) + ' ' + s.code.slice(3), X, 92, 4, C.YELLOW);
      cursorAt('', 7);
    }
    const tw = w8(TIME, 2);
    text8(fb, f, TIME, W - 16 - tw, 14, 2, C.LBLUE);
  }

  // ================================================================ Amiga-style (Workbench window, 12-bit colors)
  const A = { BG: 0x0055AA, DEEP: 0x004488, WHITE: 0xFFFFFF, BLACK: 0x000022, OR: 0xFF8800 };
  const a12 = (r, g, b) => rgb(r * 17, g * 17, b * 17);
  const ORANGES = [a12(15, 15, 6), a12(15, 13, 3), a12(15, 11, 1), a12(15, 9, 0), a12(15, 7, 0), a12(13, 5, 0)];
  function bevel(fb, x, y, w, h, inset) {
    fb.rect(x, y, w, 1, inset ? A.BLACK : A.WHITE); fb.rect(x, y, 1, h, inset ? A.BLACK : A.WHITE);
    fb.rect(x, y + h - 1, w, 1, inset ? A.WHITE : A.BLACK); fb.rect(x + w - 1, y, 1, h, inset ? A.WHITE : A.BLACK);
  }
  function amigaBtn(fb, x, y, w, h, label, on) {  // a Workbench gadget; pressed = inset and orange
    fb.rect(x, y, w, h, on ? A.OR : A.BG); bevel(fb, x, y, w, h, on);
    text8(fb, F.amiga, label, x + ((w - w8(label, 2)) >> 1), y + ((h - 16) >> 1), 2, on ? A.BLACK : A.WHITE);
  }
  function amigaGuide(fb, t) {
    fb.clear(A.BG);
    fb.rect(0, 0, W, 22, A.WHITE);
    for (let y = 4; y < 19; y += 3) fb.rect(280, y, 350, 1, A.BG);
    fb.rect(4, 3, 18, 16, A.BG); fb.rect(9, 8, 8, 6, A.WHITE);
    text8(fb, F.amiga, 'Cosa puoi dirmi', 30, 3, 2, A.BLACK);
    const g = gpage(t);
    let x = 8;
    GUIDE.forEach((e, i) => { const w = w8(e.k, 2) + 12; amigaBtn(fb, x, 30, w, 26, e.k, i === g); x += w + 4; });
    GUIDE[g].l.forEach((l, i) => {
      fb.rect(16, 74 + i * 26, 8, 8, A.OR); bevel(fb, 16, 74 + i * 26, 8, 8, false);
      text8(fb, F.amiga, '"' + l + '"', 34, 68 + i * 26, 2, A.WHITE, { dx: 2, dy: 2, c: A.BLACK });
    });
    amigaBtn(fb, 556, 140, 76, 26, 'Esci', false);
    text8(fb, F.amiga, 'Tocca i lati per sfogliare', 16, 150, 2, A.BLACK);
  }
  function amiga(fb, state, vis, t) {
    if (state === 'guide') return amigaGuide(fb, t);
    fb.clear(A.BG);
    // window title bar: close gadget, title, drag stripes, depth gadgets
    fb.rect(0, 0, W, 22, A.WHITE);
    for (let y = 4; y < 19; y += 3) fb.rect(200, y, 360, 1, A.BG);
    fb.rect(4, 3, 18, 16, A.BG); fb.rect(9, 8, 8, 6, A.WHITE);
    text8(fb, F.amiga, 'Assistente', 30, 3, 2, A.BLACK);
    fb.rect(566, 3, 30, 16, A.BG); fb.rect(572, 6, 12, 8, A.WHITE);
    fb.rect(602, 3, 34, 16, A.BG); fb.rect(608, 6, 12, 8, A.BLACK); fb.rect(614, 9, 14, 8, A.WHITE);
    const va = { x: 12, y: 32, w: 196, h: 130 };
    bevel(fb, va.x - 4, va.y - 4, va.w + 8, va.h + 8, true);
    if (vis === 'kitt') kitt(fb, va, state, t, { bevel: true });
    else {
      // a beveled metal head: 12-bit greys shaded top to bottom, lit from the top left, a drop shadow behind
      const grey = (j) => { const v = Math.max(5, Math.min(12, 12 - Math.floor((j + 1) / 3))); return a12(v, v, v + 1); };
      bot(fb, va, state, t, { uw: 8, uh: 5, frame: A.BLACK, fill: 0, eye: A.OR, pupil: A.BLACK,
        mouth: [ORANGES[1], ORANGES[0], ORANGES[1], ORANGES[2], ORANGES[3], ORANGES[4]], ant: A.OR, rec: a12(15, 2, 0), off: a12(6, 6, 7),
        under: (fb, va, ox, oy) => fb.rect(ox + 6, oy + 6, 24 * 8, 23 * 5, A.DEEP),
        paint: (fb, x, y, w, h, c, role, i, j) => {
          if (role === 'fill') {
            for (let r = 0; r < h; r++) fb.rect(x, y + r, w, 1, grey(Math.floor((r + 5) / 5)));
            fb.rect(x, y, w, 2, A.WHITE); fb.rect(x, y, 2, h, A.WHITE);
            return;
          }
          fb.rect(x, y, w, h, c);
          if (role === 'eye' && h > 5) { fb.rect(x, y, w, 2, ORANGES[0]); fb.rect(x + 2, y + 2, 4, 4, A.WHITE); fb.rect(x, y + h - 2, w, 2, ORANGES[5]); }
          if (role === 'mouth') fb.rect(x, y, w, 1, mix(c, 0xFFFFFF, 0.4));
        } });
    }
    const s = S[state], X = 226, f = F.amiga;
    text8(fb, f, s.label, X, 34, 2, A.OR, { dx: 2, dy: 2, c: A.BLACK });
    text8(fb, f, TIME, W - 12 - w8(TIME, 2), 34, 2, A.WHITE);
    if (state === 'activate') {
      text8(fb, f, s.l1, X, 62, 2, A.WHITE);
      text8(fb, f, s.l2, X, 84, 2, A.WHITE);
      fb.rect(X - 2, 108, 8 * 4 * 7 + 8, 40, A.DEEP); bevel(fb, X - 2, 108, 8 * 4 * 7 + 8, 40, true);
      text8(fb, f, s.code.slice(0, 3) + ' ' + s.code.slice(3), X + 4, 113, 4, A.WHITE, { dx: 3, dy: 3, c: A.BLACK });
    } else {
      text8(fb, f, s.l1, X, 70, 2, A.WHITE);
      text8(fb, f, s.l2, X, 94, 2, A.WHITE);
      if (state === 'idle') {
        text8(fb, f, 'Prova: "' + tip(t) + '"', X, 124, 2, A.BLACK);
        amigaBtn(fb, 596, 140, 36, 26, 'i', false);
      } else text8(fb, f, s.foot, X, 144, 2, A.BLACK);
    }
  }

  // ================================================================ 2600-style (chunky playfield, color per scanline)
  const T = { BG: 0x000000, PF: 0x181A50, WHITE: 0xECECEC, DIM: 0xA0A0C8, OR: 0xFCBC74, GREEN: 0x5CBA5C };
  // NTSC-ish hue bands, one per segment row distance from the middle
  const BANDS = [0xFCFC68, 0xFCBC74, 0xFC9C5C, 0xE87C5C, 0xD45C5C, 0xB83C3C];
  function atariI(fb, on) {  // a chunky "i" block
    fb.rect(596, 138, 32, 24, on ? T.OR : T.PF);
    const c = on ? T.BG : T.WHITE;
    fb.rect(608, 142, 8, 4, c); fb.rect(608, 148, 8, 10, c);
  }
  function atariGuide(fb, t) {
    fb.clear(T.BG);
    const pf = [0xB83C3C, 0xD45C5C, 0xFC9C5C, 0xFCBC74];
    pf.forEach((c, i) => { fb.rect(0, i * 2, W, 2, c); fb.rect(0, H - 2 - i * 2, W, 2, c); });
    const g = gpage(t);
    text5(fb, GUIDE[g].k, 16, 16, 3, 3, { c: T.OR });
    // the page as 2600 score blocks
    GUIDE.forEach((_, i) => fb.rect(W - 30 - (GUIDE.length - i) * 22, 20, 16, 14, i === g ? T.GREEN : T.PF));
    GUIDE[g].l.forEach((l, i) => text5(fb, '"' + l + '"', 16, 52 + i * 28, 3, 3, { c: BANDS[i * 2] }));
    text5(fb, '< tocca i lati >', 16, 144, 2, 2, { c: T.DIM });
    atariI(fb, true);
  }
  function atari(fb, state, vis, t) {
    if (state === 'guide') return atariGuide(fb, t);
    fb.clear(T.BG);
    // playfield top and bottom: color changes per line, as the 2600 did
    const pf = [0xB83C3C, 0xD45C5C, 0xFC9C5C, 0xFCBC74];
    pf.forEach((c, i) => { fb.rect(0, i * 2, W, 2, c); fb.rect(0, H - 2 - i * 2, W, 2, c); });
    const va = { x: 12, y: 14, w: 200, h: 144 };
    if (vis === 'kitt') kitt(fb, va, state, t, { snap: 4, scan: true });
    else bot(fb, va, state, t, { uw: 8, uh: 6, frame: T.OR, fill: null, eye: T.WHITE, pupil: T.PF, mouth: BANDS, ant: T.GREEN,
      rec: 0xD45C5C, off: T.PF, paint: (fb, x, y, w, h, c) => fb.rect(x, y, w, h, c) });
    const s = S[state], X = 236;
    text5(fb, s.label, X, 16, 3, 3, { c: T.OR });
    text5(fb, TIME, W - 14 - w5(TIME, 3), 16, 3, 3, { c: T.GREEN });
    if (state === 'activate') {
      text5(fb, s.l1, X, 50, 2, 2, { c: T.WHITE });
      text5(fb, s.l2, X, 70, 2, 2, { c: T.DIM });
      // big score-style digits, each dot a 4x4 block
      text5(fb, s.code.slice(0, 3) + ' ' + s.code.slice(3), X, 96, 8, 7, { c: T.OR });
    } else {
      text5(fb, s.l1, X, 62, 3, 3, { c: T.WHITE });
      text5(fb, s.l2, X, 92, 3, 3, { c: T.WHITE });
      if (state === 'idle') {
        text5(fb, '"' + tip(t) + '"', X, 144, 2, 2, { c: T.GREEN });
        atariI(fb, false);
      } else text5(fb, s.foot, X, 144, 2, 2, { c: T.DIM });
    }
  }

  const THEMES = { vfd: { name: 'VFD', draw: vfd }, c64: { name: 'C64-style', draw: c64 },
    amiga: { name: 'Amiga-style', draw: amiga }, atari: { name: '2600-style', draw: atari } };
  const STATES = [['idle', 'Pronto'], ['listen', 'Ascolto (dito premuto)'], ['think', 'Penso'], ['speak', 'Rispondo'], ['activate', 'Primo avvio: codice'], ['guide', 'Guida (tasto i)']];
  const VISUALS = [['kitt', 'KITT'], ['bot', 'Bot']];
  function still(state) {
    let best = 0, bt = 1240;
    for (let t = 0; t < 9000; t += 5) {
      const l = level(state, t), p = (t % 1500) / 1500;
      if (state === 'think' ? Math.abs(p - 0.3) < 0.01 : l > best && l < 0.92) { best = l; bt = t; if (state === 'think') break; }
    }
    return state === 'listen' || state === 'speak' || state === 'think' ? bt : 1240;
  }
  G.PHA = { still, THEMES, STATES, VISUALS, render: (fb, theme, state, vis, t) => THEMES[theme].draw(fb, state, vis, t) };
})(typeof window !== 'undefined' ? window : globalThis);
