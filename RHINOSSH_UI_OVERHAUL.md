# RhinoSSH UI notes

Dark theme colors used in `rhinossh_theme.h`:

- `RHINO_BG_DEEP`: `#0d1117` (window / dialog background)
- `RHINO_BG_SURFACE`: `#161b22` (panels, cards)
- `RHINO_BG_EDIT`: `#1c2128` (edit fields)
- `RHINO_BG_HEADER`: `#10141b` (caption / header strip)
- `RHINO_BORDER`: `#30363d` (control border)
- `RHINO_ACCENT`: `#29b6f6` (cyan accent, window border)
- `RHINO_ACCENT_HOVER`: `#4fc3f7` (cyan hover)
- `RHINO_TEXT`: `#f0f6fc` (primary text)
- `RHINO_TEXT_MUTED`: `#8b949e` (secondary text)
- `RHINO_SUCCESS`: `#4caf50`
- `RHINO_ERROR`: `#f44336`
- `RHINO_WARNING`: `#ff9800`

UI additions live in `rhinossh_darkmode.c`, `rhinossh_sidebar.c`, `rhinossh_modernui.c`, `rhinossh_content.c`, `rhinossh_settings.c`, `rhinossh_clipring.c`, and `rhinossh_msgbox.c`.
