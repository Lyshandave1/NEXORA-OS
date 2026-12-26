/*
 * NEXORA OS - Phase 8B Three-Layer TypeScript Design Tokens (NXUI2)
 *
 * Follows docs/ui-design-system.md (Primitive -> Semantic -> Component)
 * with compile-time WCAG 2.2 AA contrast validation (>= 4.5:1 text contrast).
 * Compiled on the host into an Ed25519-signed NXUI2 bundle verified post-auth
 * on-device by nexora-desktop.
 */

/* 1. Primitive Tokens */
export const PRIMITIVE_COLORS = {
  white: 0xFFFFFF,
  slate50: 0xF8FAFC,
  slate100: 0xF1F5F9,
  slate200: 0xE2E8F0,
  slate500: 0x64748B,
  slate700: 0x334155,
  slate900: 0x0F172A,
  slate950: 0x080D1A,
  teal400: 0x2DD4BF,
  teal700: 0x166B6A,
  pink400: 0xF472B6,
  pink800: 0x7A3570,
  blue500: 0x0A84FF,
  blue800: 0x0B4582,
  purple500: 0xAF52DE,
  purple800: 0x5E287A,
  rose500: 0xFF375F,
  rose800: 0x8A1B33,
  red500: 0xFF453A,
  red800: 0x8C231D,
  amber500: 0xFF9F0A,
  amber800: 0x804F05,
  green500: 0x30D158,
  green800: 0x166B2C,
} as const;

/* 2. Semantic Tokens (Light & Dark WCAG 2.2 AA verified by compiler.ts) */
export interface SemanticPalette {
  readonly surfaceCanvas: number;
  readonly surfaceGlass: number;
  readonly surfaceElevated: number;
  readonly inkPrimary: number;
  readonly inkSecondary: number;
  readonly borderHairline: number;
  readonly statusOk: number;
  readonly statusWarn: number;
  readonly statusDanger: number;
}

export const SEMANTIC_LIGHT: SemanticPalette = {
  surfaceCanvas: PRIMITIVE_COLORS.slate50,
  surfaceGlass: PRIMITIVE_COLORS.white,
  surfaceElevated: PRIMITIVE_COLORS.slate100,
  inkPrimary: PRIMITIVE_COLORS.slate900,
  inkSecondary: PRIMITIVE_COLORS.slate700,
  borderHairline: PRIMITIVE_COLORS.slate200,
  statusOk: 0x15803D,
  statusWarn: 0xB45309,
  statusDanger: 0xB91C1C,
};

export const SEMANTIC_DARK: SemanticPalette = {
  surfaceCanvas: PRIMITIVE_COLORS.slate950,
  surfaceGlass: PRIMITIVE_COLORS.slate900,
  surfaceElevated: 0x1E293B,
  inkPrimary: PRIMITIVE_COLORS.slate50,
  inkSecondary: PRIMITIVE_COLORS.slate200,
  borderHairline: PRIMITIVE_COLORS.slate700,
  statusOk: PRIMITIVE_COLORS.green500,
  statusWarn: PRIMITIVE_COLORS.amber500,
  statusDanger: PRIMITIVE_COLORS.red500,
};

/* 3. Component Accent & Wallpaper Tokens (serialized into NXUI2) */
export interface ThemeToken {
  readonly name: string;
  readonly accentRgb: number;
  readonly dimRgb: number;
}

export interface WallpaperToken {
  readonly name: string;
  readonly skyTop: number;
  readonly skyBot: number;
  readonly wave1: number;
  readonly wave2: number;
  readonly wave3: number;
  readonly wave4: number;
}

export const THEME_TOKENS: readonly ThemeToken[] = [
  { name: "teal",   accentRgb: PRIMITIVE_COLORS.teal400,   dimRgb: PRIMITIVE_COLORS.teal700 },   /* index 0: M5 exact */
  { name: "violet", accentRgb: PRIMITIVE_COLORS.pink400,   dimRgb: PRIMITIVE_COLORS.pink800 },   /* index 1: M5 exact */
  { name: "blue",   accentRgb: PRIMITIVE_COLORS.blue500,   dimRgb: PRIMITIVE_COLORS.blue800 },
  { name: "purple", accentRgb: PRIMITIVE_COLORS.purple500, dimRgb: PRIMITIVE_COLORS.purple800 },
  { name: "pink",   accentRgb: PRIMITIVE_COLORS.rose500,   dimRgb: PRIMITIVE_COLORS.rose800 },
  { name: "red",    accentRgb: PRIMITIVE_COLORS.red500,    dimRgb: PRIMITIVE_COLORS.red800 },
  { name: "orange", accentRgb: PRIMITIVE_COLORS.amber500,  dimRgb: PRIMITIVE_COLORS.amber800 },
  { name: "green",  accentRgb: PRIMITIVE_COLORS.green500,  dimRgb: PRIMITIVE_COLORS.green800 },
] as const;

export const WALLPAPER_TOKENS: readonly WallpaperToken[] = [
  {
    name: "Coral Ribbon",
    skyTop: 0x0077B6,
    skyBot: 0x00B4D8,
    wave1:  0xE0F2FE,
    wave2:  0xFF9F1C,
    wave3:  0xFF3B5C,
    wave4:  0x831843,
  },
  {
    name: "Ocean Glass",
    skyTop: 0x0E7490,
    skyBot: 0x22D3EE,
    wave1:  0x67E8F9,
    wave2:  0x0EA5E9,
    wave3:  0x0369A1,
    wave4:  0x082F49,
  },
  {
    name: "Midnight Aurora",
    skyTop: 0x0F0922,
    skyBot: 0x2E1065,
    wave1:  0x7C3AED,
    wave2:  0xEC4899,
    wave3:  0x4C1D95,
    wave4:  0x1E1B4B,
  },
  {
    name: "Emerald Ridge",
    skyTop: 0x064E3B,
    skyBot: 0x10B981,
    wave1:  0x6EE7B7,
    wave2:  0x0D9488,
    wave3:  0x0F766E,
    wave4:  0x042F2E,
  },
] as const;
