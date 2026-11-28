# Persistence, calls, library, passwords, notifications

- `system/data_path.c`: private data directory, bounded reads, atomic 0600
  writes and the tab-separated field helpers shared by session and places.
- `browser/session.c`: window, rail, groups, tabs, and base64 `state` records
  (WKWebView history). `window.c` saves 2 s after changes and on close.
- `tabs.c` restores tabs unloaded and restores state or URL on first selection.
  `on_event(tab, ...)` observes every tab; `window.c` filters active-tab chrome.
- `browser/places.c`: history (5000, deduplicated, oldest first) and bookmarks.
  `browser/library.c`: panel replacing `page_surface`, rebuilt on `revision`.
- `browser/passwords.c`: isolated-world script, save prompt, fill by origin.
  Secrets in `system/credentials_mac.m` (generic keychain items).
- Notifications: Causality supplies the page API and per-site permission;
  `system/notifications_mac.m` posts them. Token is `<tab key> <id>`.
- `system/web_platform_mac.m`: user agent tokens, screen check, session cookies.
- macOS target is a signed bundle (`com.causality.browser`). Direct terminal
  launch makes TCC kill the process on capture requests.
- Verified with a scratch harness over `browser_run` (two launches, mock capture
  devices, fake notification module, test-named keychain items). Not verified:
  real devices, system notification delivery, real sites' sign-in forms and
  Google, screen sharing, a stalled GPU, Windows and Linux.
