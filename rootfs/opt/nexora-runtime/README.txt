NEXORA OS Phase 9 Isolated Third-Party Runtime Boundary (/opt/nexora-runtime)
=============================================================================
Third-party software (including the planned Brave browser runtime) must live
strictly inside this isolated directory hierarchy and execute under Landlock +
seccomp + explicit per-app network/portal permissions (/etc/nexora/permissions.conf).
Core NEXORA OS system binaries in /sbin and /usr/bin remain 100% freestanding C.
