/*
 * NEXORA OS - Phase 8B TypeScript UI Compiler (NXUI2, host build tool only)
 *
 * Validates WCAG 2.2 AA contrast (>= 4.5:1) across Light and Dark semantic
 * token layers (Primitive -> Semantic -> Component) before compiling the
 * deterministic binary payload ready for Ed25519 + BLAKE2b-256 signing.
 */

import { writeFileSync, mkdirSync } from "node:fs";
import { dirname } from "node:path";
import {
  THEME_TOKENS,
  WALLPAPER_TOKENS,
  SEMANTIC_LIGHT,
  SEMANTIC_DARK,
  type SemanticPalette,
} from "./tokens.ts";
import { SETTINGS_CATEGORIES } from "./settings.ts";

function linearize(channel: number): number {
  const c = channel / 255;
  return c <= 0.03928 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
}

function luminance(rgb: number): number {
  const r = linearize((rgb >> 16) & 0xFF);
  const g = linearize((rgb >> 8) & 0xFF);
  const b = linearize(rgb & 0xFF);
  return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

function contrastRatio(fg: number, bg: number): number {
  const l1 = luminance(fg);
  const l2 = luminance(bg);
  return (Math.max(l1, l2) + 0.05) / (Math.min(l1, l2) + 0.05);
}

function verifyWcagAA(label: string, pal: SemanticPalette): void {
  const primaryRatio = contrastRatio(pal.inkPrimary, pal.surfaceGlass);
  const secondaryRatio = contrastRatio(pal.inkSecondary, pal.surfaceGlass);
  if (primaryRatio < 4.5 || secondaryRatio < 4.5) {
    throw new Error(
      `WCAG 2.2 AA contrast gate failed for ${label}: ` +
      `primary=${primaryRatio.toFixed(2)}:1 secondary=${secondaryRatio.toFixed(2)}:1 (min 4.50:1)`
    );
  }
}

function writeFixedAscii(buf: Buffer, offset: number, size: number, text: string): void {
  const bytes = Buffer.from(text, "ascii");
  const len = Math.min(bytes.length, size - 1);
  buf.fill(0, offset, offset + size);
  bytes.copy(buf, offset, 0, len);
}

function compilePayload(): Buffer {
  verifyWcagAA("SEMANTIC_LIGHT", SEMANTIC_LIGHT);
  verifyWcagAA("SEMANTIC_DARK", SEMANTIC_DARK);

  const themeSize = 24;   // 16 name + 4 accent + 4 dim
  const wallSize = 48;    // 24 name + 6*4 wave/sky RGB colors
  const catSize = 36;     // 32 title + 4 iconRgb
  const total =
    THEME_TOKENS.length * themeSize +
    WALLPAPER_TOKENS.length * wallSize +
    SETTINGS_CATEGORIES.length * catSize;

  const out = Buffer.alloc(total);
  let off = 0;

  for (const t of THEME_TOKENS) {
    writeFixedAscii(out, off, 16, t.name);
    out.writeUInt32BE(t.accentRgb >>> 0, off + 16);
    out.writeUInt32BE(t.dimRgb >>> 0, off + 20);
    off += themeSize;
  }

  for (const w of WALLPAPER_TOKENS) {
    writeFixedAscii(out, off, 24, w.name);
    out.writeUInt32BE(w.skyTop >>> 0, off + 24);
    out.writeUInt32BE(w.skyBot >>> 0, off + 28);
    out.writeUInt32BE(w.wave1 >>> 0, off + 32);
    out.writeUInt32BE(w.wave2 >>> 0, off + 36);
    out.writeUInt32BE(w.wave3 >>> 0, off + 40);
    out.writeUInt32BE(w.wave4 >>> 0, off + 44);
    off += wallSize;
  }

  for (const c of SETTINGS_CATEGORIES) {
    writeFixedAscii(out, off, 32, c.title);
    out.writeUInt32BE(c.iconRgb >>> 0, off + 32);
    off += catSize;
  }

  return out;
}

const outPath = process.argv[2];
if (!outPath) {
  console.error("usage: node ui/src/compiler.ts <output-payload-path>");
  process.exit(2);
}

const payload = compilePayload();
mkdirSync(dirname(outPath), { recursive: true });
writeFileSync(outPath, payload);
console.log(
  `[nexora-ui-ts] Compiled NXUI2 TypeScript UI payload: ${payload.length} bytes ` +
  `(themes=${THEME_TOKENS.length}, wallpapers=${WALLPAPER_TOKENS.length}, categories=${SETTINGS_CATEGORIES.length}, wcag_aa=PASS)`
);
