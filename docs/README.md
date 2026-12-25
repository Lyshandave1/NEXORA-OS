# NEXORA OS documentation

| Document | Contents |
| --- | --- |
| [architecture.md](architecture.md) | Design principles, Secure Boot boot flow, Phase 2/3/4/5 component map, Phase 5 desktop, hardware/driver support matrix, planned Phases 6A/6B/7/8/9, installed software/browser limits, build data flow, resource budgets, known limitations and deferrals |
| [build-and-test.md](build-and-test.md) | WSL2 setup, build commands, Secure Boot/update signing keys/vars, ISO/rootfs variants/layout, signed package/update tests, `make test`/M3/M4/M5 tests/`make debug`, manual GDB, physical-hardware/settings/connectivity/browser testing limits, troubleshooting |
| [security.md](security.md) | Security requirements, per-requirement Phase 5 status, implemented hardening/auth/sandbox/network/package/update/desktop baseline, physical-hardware/peripheral and planned Brave/Settings/Wi-Fi/Bluetooth security gaps/non-claims |
| [provenance.md](provenance.md) | Kernel/Argon2/TweetNaCl pins and verification, GPL-2.0/public-domain obligations, NEXORA-owned files including the original desktop renderer/font, driver/firmware provenance note, planned Brave (not included) provenance requirements, third-party components, Apache-2.0 project license |
| [roadmap.md](roadmap.md) | Phase progress checklist (✅ done / ⬜ pending), Phase 5/4 deliverables/deferrals, currently installed software inventory, feature status table (Settings, Appearance, Wi-Fi, Bluetooth, apps, browser, hardware), hardware compatibility matrix, planned Phase 6A installer/first-boot sign-in, Phase 6B physical hardware, Phase 7 applications/browser (**Brave target**), Phase 8 Settings/Appearance/desktop completeness, Phase 9 Wi-Fi/Bluetooth/networking, verified results and budgets |

Start with the top-level [README](../README.md) for quick-start commands and
the Phase 5 verification summary.
