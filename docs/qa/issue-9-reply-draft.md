# Draft reply to GitHub issue #9 — NOT POSTED

> Prepared 2026-12-24. The author has not published this comment; it needs
> owner review before posting.

Thanks for the report and the log. The
`ext_background_effect_surface_v1: tried to set blur region on destroyed
surface` error matches KDE bug 522547 in KWindowSystem, which was fixed
upstream in KWindowSystem 6.32 (commit
7de6ab4cecbc00896ecf98da666132e011573025). KDockW disables popup
blur/contrast when a popup closes, and on older KWindowSystem versions that
can leave a stale blur state behind for the next opening.

To confirm which part applies to you, could you please share:

1. KDE Plasma / KWin version (`plasmashell --version`,
   `kwin_wayland --version`) and the KDE Frameworks / KWindowSystem version
   (`kf6-config --version` or `dpkg -l | grep -i kwindowsystem`).
2. Is the Blur desktop effect enabled in System Settings?
3. Does the crash happen on the *first* opening of a popup after starting
   KDockW, or only after opening and closing a popup once?
4. Your KDockW version and the dock background style (Transparent,
   Acrylic, Tinted or Panel Inherit), and whether popup blur is enabled
   (Settings → Appearance).
5. If possible, a `WAYLAND_DEBUG=client` excerpt around the crash
   (object ids and `set_blur_region` / `wl_surface.destroy` lines only).

We have a fix in preparation that avoids touching popup blur on a hidden
surface, so it should help on older Frameworks too. If you are already on
KWindowSystem 6.32 or newer, please let us know — then the remaining cause
would need a closer look. Thanks!
