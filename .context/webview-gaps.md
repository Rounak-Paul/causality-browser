# WebView gaps and freeze investigation

A freeze was reported in Gmail and Google Chat. Root cause is unconfirmed: no
hang or crash report, and the last logged run (2026-11-25 02:47-02:49) ended
with a normal exit.

Fixed on macOS: linked popups, `window.close`, queued per-tab dialogs, external
links, `blob:` navigation and downloads.

Open:

- `swapchain.c`: fence wait and image acquire use infinite timeouts on the main
  thread, which also hosts WebKit.
- Windows and Linux backends provide none of the popup or download behavior.

To diagnose a live freeze: `sample causality-browser 5 -file <path>`.
Use `/usr/bin/log`; `log` is a zsh builtin.
