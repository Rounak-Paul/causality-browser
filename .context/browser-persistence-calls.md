# Persistence, calls and site identity

- `browser/session.c`: versioned tab-separated file (window, rail, groups, tabs)
  in the directory from `system/data_path.c`, mode 0600, replaced atomically.
  `window.c` saves 2 s after `tabs.changed` or a window move, and on close.
- `tabs.c` restores tabs unloaded (`BrowserTab.unloaded`, retained `url` and
  `title`) and loads on first selection.
- `system/web_platform_mac.m`: user agent tokens
  (`Version/<Safari> Safari/605.1.15 CausalityBrowser/<ver>`), screen check, and
  session-cookie save/restore. WebKit persists everything else by bundle id.
- macOS target is a signed bundle (`com.causality.browser`,
  `system/Info.plist.in`). Direct terminal launch makes TCC blame the terminal
  and kill the process on capture requests.
- Capture prompts and remembered grants live in Causality `webview_cocoa.m`.
- Verified with a scratch harness over `browser_run` (two launches) and mock
  capture devices. Not verified: real devices, Google sign-in, screen sharing,
  Windows and Linux.
- Not implemented: history UI, bookmarks, password autofill, notifications.
