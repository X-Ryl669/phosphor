// Builds the assistant page mockups: png/ (every theme x state x visual at 640x172 and 2x) and the self-contained,
// animated mockups.html. Reuses the theme kit of design/themes/src. Run: node design/assistant/build.mjs
import fs from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';

const DIR = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(DIR, '../..');
const KIT = ['fonts.js', 'engine.js'].map((f) => fs.readFileSync(path.join(ROOT, 'design/themes/src', f), 'utf8'));
const OWN = fs.readFileSync(path.join(DIR, 'src/assistant.js'), 'utf8');

const vfdH = fs.readFileSync(path.join(ROOT, 'firmware/src/boards/touch349/gadget/VfdFont.h'), 'utf8');
const VFD_GLYPHS = {};
for (const m of vfdH.matchAll(/\{\s*0x([0-9A-Fa-f]+),\s*\{([^}]*)\}\s*\}/g)) VFD_GLYPHS[parseInt(m[1], 16)] = m[2].split(',').map((v) => parseInt(v, 16));

const ctx = { VFD_GLYPHS, console };
ctx.globalThis = ctx;
vm.createContext(ctx);
for (const s of [...KIT, OWN]) vm.runInContext(s, ctx);
const { PH, PHA } = ctx;

const CRC = new Uint32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
const crc32 = (buf) => { let c = 0xffffffff; for (const b of buf) c = CRC[(c ^ b) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; };
function png(w, h, rgba) {
  const raw = Buffer.alloc((w * 3 + 1) * h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const i = (y * w + x) * 4, o = y * (w * 3 + 1) + 1 + x * 3;
    raw[o] = rgba[i]; raw[o + 1] = rgba[i + 1]; raw[o + 2] = rgba[i + 2];
  }
  const chunk = (type, data) => {
    const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
    const td = Buffer.concat([Buffer.from(type), data]);
    const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(td));
    return Buffer.concat([len, td, crc]);
  };
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(w); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 2;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}
const scale2 = (rgba, w, h) => {
  const out = new Uint8Array(w * h * 16);
  for (let y = 0; y < h * 2; y++) for (let x = 0; x < w * 2; x++) { const s = ((y >> 1) * w + (x >> 1)) * 4, d = (y * w * 2 + x) * 4; out.set(rgba.subarray(s, s + 4), d); }
  return out;
};

const PNG_DIR = path.join(DIR, 'png');
fs.rmSync(PNG_DIR, { recursive: true, force: true });
fs.mkdirSync(path.join(PNG_DIR, '2x'), { recursive: true });
let n = 0;
for (const th of Object.keys(PHA.THEMES)) for (const [st] of PHA.STATES) for (const [vis] of PHA.VISUALS) {
  const fb = new PH.Fb();
  PHA.render(fb, th, st, vis, PHA.still(st));
  const rgba = fb.rgba(new Uint8Array(640 * 172 * 4)), name = `${th}-${st}${vis === 'bot' ? '-bot' : ''}`;
  fs.writeFileSync(path.join(PNG_DIR, name + '.png'), png(640, 172, rgba));
  fs.writeFileSync(path.join(PNG_DIR, '2x', name + '.png'), png(1280, 344, scale2(rgba, 640, 172)));
  n++;
}

const page = fs.readFileSync(path.join(DIR, 'src/page.html'), 'utf8')
  .replace('/*KIT*/', () => `const VFD_GLYPHS = ${JSON.stringify(VFD_GLYPHS)};\nwindow.VFD_GLYPHS = VFD_GLYPHS;\n${KIT.join('\n')}\n${OWN}`);
fs.writeFileSync(path.join(DIR, 'mockups.html'), page);
console.log(`${n} png, mockups.html ${(page.length / 1024).toFixed(0)} KB`);
