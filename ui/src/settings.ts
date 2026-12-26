/*
 * NEXORA OS - Phase 8 TypeScript System Settings Schema
 *
 * Defines the 10-category macOS-inspired System Settings sidebar and colors
 * compiled into the signed NXUI1 UI bundle.
 */

export interface SettingsCategory {
  readonly id: string;
  readonly title: string;
  readonly iconRgb: number;
}

export const SETTINGS_CATEGORIES: readonly SettingsCategory[] = [
  { id: "appearance", title: "Appearance",         iconRgb: 0xEC4899 },
  { id: "wifi",       title: "Wi-Fi",              iconRgb: 0x0A84FF },
  { id: "bluetooth",  title: "Bluetooth",          iconRgb: 0x3B82F6 },
  { id: "network",    title: "Network",            iconRgb: 0x06B6D4 },
  { id: "display",    title: "Display",            iconRgb: 0x6366F1 },
  { id: "sound",      title: "Sound",              iconRgb: 0xEF4444 },
  { id: "battery",    title: "Battery & Power",    iconRgb: 0x22C55E },
  { id: "input",      title: "Keyboard & Mouse",   iconRgb: 0x64748B },
  { id: "privacy",    title: "Privacy & Security", iconRgb: 0x0D9488 },
  { id: "general",    title: "General & Updates",  iconRgb: 0x94A3B8 },
] as const;
