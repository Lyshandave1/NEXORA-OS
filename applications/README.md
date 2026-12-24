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
