# NEXORA OS UI Design System & Anti-AI-Slop Quality Gate

This document codifies the mandatory UI architecture, token hierarchy,
interaction standards, accessibility thresholds, and visual QA checklist for
NEXORA OS. Every desktop surface, system app, installer screen, and Settings
panel must comply with these rules.

## 1. Design Intent

NEXORA OS provides a calm, fast, keyboard-and-pointer-first desktop inspired by
desktop Human Interface Guidelines — original NEXORA work with zero copied
Apple/Windows code, fonts, icons, wallpapers, or trademarks, running smoothly
at 1280×720+ on CPU software rendering as well as hardware-accelerated displays.

## 2. Three-Layer Token Architecture (`ui/src/tokens.ts`)

All visual values flow strictly through three layers compiled on the host from
TypeScript (`ui/src/`) into signed `NXUI` binary bundles verified post-auth on
device:

1. **Primitive tokens** — raw palette scales, radii, spacing steps, and type
   sizes (`neutral-50..950`, `accent-blue`, `space-4..48`, `radius-6..20`).
2. **Semantic tokens** — role-based aliases that switch cleanly between Light
   and Dark appearances (`surface-canvas`, `surface-glass`, `surface-elevated`,
   `ink-primary`, `ink-secondary`, `ink-muted`, `accent-primary`, `status-ok`,
   `status-warn`, `status-danger`, `border-hairline`, `border-rim`).
3. **Component tokens** — component-specific bindings (`window-bg`,
   `sidebar-bg`, `menubar-bg`, `dock-bg`, `button-primary-bg`,
   `control-focus-ring`).

**Rule:** UI rendering code must never invent ad-hoc raw hex colors outside the
semantic/component token table.

## 3. Typography & Iconography

- **Typefaces:** Open-licensed geometric/humanist sans-serif for UI
  (*Plus Jakarta Sans* / *Inter*) and clean monospace (*JetBrains Mono*) for
  Terminal, code, and diagnostics, rendered with grayscale/subpixel
  anti-aliasing via pinned freestanding TrueType rasterization (replacing
  pixelated 8×12 bitmaps as Phase 8B lands).
- **Type scale:**
  - `Display`: 26 px SemiBold (Splash / Lock Clock)
  - `Title`: 18 px SemiBold (Settings pane title, Dialog title)
  - `Headline`: 14 px Medium (Window title, Section header)
  - `Body`: 13 px Regular (Controls, list rows, descriptions — ≤ 80 chars/line)
  - `Caption`: 11 px Regular (Metadata, Menu Bar status, Dock tooltip)
  - `Mono`: 12 px Regular (Terminal, logs, diagnostics)
- **Iconography:** Consistent 1.5 px stroke vector/anti-aliased glyphs for
  monochrome toolbar/sidebar icons; cohesive rounded-squircle app icons
  supporting `Default`, `Dark`, `Clear`, and `Tinted` icon styles.

## 4. Liquid-Glass Surface, Fast Lite Mode & Contrast Rules

- **Translucent vibrancy:** Blurred cached backdrop + subtle surface tint +
  1 px luminous inner rim (`border-rim`) so foreground controls stay crisp over
  any wallpaper.
- **Low-End / GPU-less Fast Lite Mode (`lite=auto`):** On systems with
  ≤ 1 GB RAM, Low Power mode, or Reduce Motion enabled, the compositor skips
  allocating the secondary blur buffer (halving wallpaper RAM), uses fast O(1)
  flat-translucent surfaces + dirty-rectangle VRAM blits, and keeps the exact
  same spacing, hierarchy, and WCAG 2.2 AA contrast with zero GPU required.
- **WCAG 2.2 AA Contrast:** Normal text ≥ **4.5:1**, large text & interactive
  borders/icons ≥ **3.0:1** in both Light and Dark modes (enforced at TypeScript
  token compile time and verified on rendered screenshots).
- **Explicit interaction states:** Every interactive control defines
  `default`, `hover`, `focus-visible`, `active`, and `disabled` states.

## 5. Desktop Human Interface Guidelines

- **Menu Bar (always top, 28 px):** Standard menus (`App`, `File`, `Edit`,
  `View`, `Window`, `Help`) with real keyboard shortcuts (`Super+C/V/X/Z/W/Q`,
  `Super+,` Settings, `Super+Space` Spotlight) and dynamic enabled/checked
  states.
- **Multi-Window Management:** Freely draggable and resizable windows with
  sensible minimums, top-left traffic lights (Close, Minimize, Fullscreen/Tile),
  document title + unsaved dot, z-order focus, Split View/Snap, and persisted
  window frames.
- **Source-List Sidebars:** Leading-edge collapsible translucent sidebars with
  section headers, badge counts, and keyboard arrow navigation.
- **Pointer & Keyboard:** Visible cursor shapes (arrow, pointer, I-beam, resize
  handles), hover feedback, right-click context menus, Tab/Shift+Tab focus ring,
  `Esc` cancels/dismisses, `Enter` confirms default action, `Space` opens Quick
  Look.
- **Notifications:** Actionable Notification Center respecting Do Not Disturb;
  never show modal alerts for routine successful operations.

## 6. Anti-AI-Slop Policy (Prohibited Patterns)

The following generic AI-generated UI clichés are explicitly prohibited:
- Identical SaaS card grids with uniform shadows and decorative gradient washes.
- Tracked-out `ALL-CAPS` eyebrow labels above every heading.
- Decorative numbered markers (`01`, `02`, `03`) where no sequence exists.
- Preset neon/purple-on-black glow aesthetics or decorative pulsing badges.
- Appending `→` arrows to routine button/link labels or joining metadata with
  excessive middle dots (`A · B · C`).
- Unprompted bounce/slide-in entrance animations on every panel (motion must
  answer a user action and degrade instantly when **Reduce Motion** is on).

## 7. Interface Copywriting Rules

- Plain, ordinary user-facing language with active verbs (`Save changes`,
  `Disconnect`, `Move to Trash`, `Install update`) instead of internal system
  jargon.
- Keep action names consistent from button to confirmation status.
- Error states state exactly what failed and the smallest concrete fix — never
  apologetic filler or vague messages.
- Never display fake percentages, fake telemetry, or unimplemented toggles as
  working; unavailable hardware must display an honest, clear state.

## 8. Visual & Automated QA Checklist

Before marking any UI phase complete:
1. Compile TypeScript tokens (`ui/`) with zero contrast or schema errors.
2. Verify Ed25519 + BLAKE2b signature acceptance and tamper rejection in QEMU.
3. Capture 1280×720 QEMU screenshots across Light mode, Dark mode, multi-window
   layout, Menu Bar dropdowns, Settings, and Login.
4. Confirm zero clipped text, zero overlapping controls, ≥ 4.5:1 text contrast,
   frame time within software-render budget, and idle RAM ≤ 512 MiB.
