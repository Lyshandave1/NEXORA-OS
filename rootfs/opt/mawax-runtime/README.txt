MAWAX OS Phase 9 Isolated Third-Party Runtime Boundary (/opt/mawax-runtime)
=============================================================================
Third-party software (including the planned Brave browser runtime) must live
strictly inside this isolated directory hierarchy and execute under Landlock +
seccomp + explicit per-app network/portal permissions (/etc/mawax/permissions.conf).
Core MAWAX OS system binaries in /sbin and /usr/bin remain 100% freestanding C.
