# Reply to GitHub issue #9 — POSTED 2026-12-25

Posted after v0.8.1 publication:
https://github.com/thicking/kdockw/issues/9#issuecomment-8062630580
Issue #9 remains OPEN pending reporter confirmation.

Hi @nespjin,

Thank you for the report and the log. The `ext_background_effect_surface_v1: tried to set blur region on destroyed surface` error matches KDE bug 522547 in KWindowSystem, which is fixed upstream in KWindowSystem 6.32 (commit `7de6ab4cecbc00896ecf98da666132e011573025`).

KDockW v0.8.1 is now available: https://github.com/thicking/kdockw/releases/tag/kdockw-v0.8.1

It improves Wayland popup lifecycle handling to mitigate crashes when opening or closing the Application Launcher and Downloads Stack: popups keep their blur and contrast while open instead of disabling blur on a hidden surface. This is a mitigation and does not guarantee that the upstream defect is eliminated on every system; on KWindowSystem 6.32 or newer the upstream fix covers the underlying bug.

Could you please test v0.8.1 and let us know whether opening and closing the Application Launcher and Downloads Stack still crashes? Packages are available for Debian 13, Ubuntu 26.04 LTS, and Fedora 45. Please include your KDE Plasma / KWin / KWindowSystem versions and KDockW version if the problem persists.

Thanks!
