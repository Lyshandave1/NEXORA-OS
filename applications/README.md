# applications/

Phase 4 includes the NEXORA sample application `welcome/`:

- `welcome/nexora_welcome.c` - freestanding NEXORA app built with the SDK
  (`tools/nexora-sdk/build-app.sh`). It reads its message file, verifies the
  sandbox denies `/etc/nexora/users.conf` (`EACCES`) and `socket(AF_INET)`
  (`EPERM`), writes per-user state under `~/.local/share/welcome/state.txt`
  atomically, and prints its `NEXORA-WELCOME` marker.
- `welcome/app.json` - manifest for 1.0 (installed into the rootfs by the
  signed package `nexora-app-welcome-1.0.nxp`).
- `welcome/app-1.1.json` - manifest for 1.1 (embedded in the signed
  `nexora-update-1.1.nxu` update bundle and exercised by the M4 test).

NEXORA applications are built against the NEXORA SDK and shipped as signed
`NXPKG2` packages with per-app sandbox profiles. Windows and Apple products are
design inspiration only; no `.exe` or macOS compatibility is promised and no
Windows or Apple code is used. Additional NEXORA applications are planned for
later phases.

No third-party browser or desktop software is installed in Phase 5 (no Brave,
Chrome, Firefox, Chromium or Electron): the desktop's Welcome, Files,
Terminal, Settings and About views are compiled-in NEXORA components, and the
only packaged apps are the `nexora-hello` demo and the `welcome` SDK sample
(text-mode sandbox runtime). **Brave is the planned target browser** (roadmap
Phase 7, not started): integrating the Chromium-based browser requires a
runtime/architecture plan for the freestanding userspace, a sandbox profile,
signed packaging/updates, input/audio/rendering support, explicit per-app
network policy, telemetry-off defaults and provenance/license review; it is
not implemented or claimed yet.

Hardware enablement and drivers, external sandboxed GUI apps, a browser/app
runtime, and physical laptop/USB validation are planned for later phases (see
`docs/roadmap.md` Phase 6B and Phase 7); 100% compatibility across all laptop
brands/ports is not claimed. The real install-to-disk → reboot → sign-in →
desktop flow is planned as Phase 6A (installer and first-boot account setup)
plus Phase 6B (physical hardware). Functional Settings/Appearance and everyday
system apps are planned for Phase 8; Wi-Fi, Bluetooth, Ethernet and networking
are planned for Phase 9 (no Wi-Fi/Bluetooth stack or settings UI exists yet).
