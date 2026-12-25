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
Phase 5 results and deferred work (physical hardware, keyboard/mouse input,
GPU acceleration, externally sandboxed GUI apps, FDE/installer/key custody).
