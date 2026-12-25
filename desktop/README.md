# desktop/

The implemented Phase 5 desktop sources live in `system/desktop/`:

- `system/desktop/nexora_splash.c` - freestanding software-rendered boot splash
- `system/desktop/nexora_desktop.c` - desktop shell/compositor with built-in
  Welcome, Files, Terminal, Settings and About views and teal/violet themes
- `system/include/nexora_gfx.h` - original fbdev CPU software renderer
- `system/include/nexora_font5x7.h` - original NEXORA 5x7 bitmap font data
- `system/auth/nexora_login.c` - graphical Argon2id login and framebuffer fd
  handoff to the uid 1000 desktop

See `docs/architecture.md` for the design and `docs/roadmap.md` for verified
Phase 5 results and deferred work. Hardware notes: Phase 5 rendering is a CPU
fbdev software renderer on the basic EFI framebuffer (QEMU/OVMF 1280x720
only); there is no GPU/DRM, backlight or rotation driver, no keyboard/touchpad
input (desktop commands are serial), and no laptop/USB driver support.
100% compatibility across all laptop brands/ports is not claimed; drivers,
physical laptop validation and external GUI application sandboxing are planned
for roadmap Phase 6A/6B; browsers and third-party applications are planned for
Phase 7. Installed-OS physical hardware testing (UEFI USB installer → internal
disk install → reboot → graphical sign-in → desktop) is the Phase 6B
reference-laptop acceptance goal after the Phase 6A installer is built.

No browser is installed in Phase 5. **Brave is the planned target browser**
(roadmap Phase 7, not started); it is not yet integrated into the built-in
desktop and has no sandbox/runtime/signing implementation or evidence yet.

The built-in **Settings** view is read-only status in Phase 5 and Appearance is
limited to the teal/violet theme toggle. A functional Settings hub, Appearance
(light/dark, accents, wallpapers, fonts, icons, panel/dock, animations, high
contrast), window management/notifications/workspaces, accessibility, accounts/
session, everyday apps and sound/display/power/input settings are planned for
roadmap **Phase 8**. Wi-Fi, Bluetooth, Ethernet, airplane mode, WPA2/WPA3 and
per-app network permissions are planned for roadmap **Phase 9** and are not
implemented or claimed yet.
