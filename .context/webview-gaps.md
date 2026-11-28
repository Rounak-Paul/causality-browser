# WebView gaps and freeze investigation

A freeze was reported in Gmail and Google Chat. Root cause is unconfirmed: no
hang or crash report existed. Popup, dialog, link and download gaps found then
are fixed on macOS, and swapchain waits are now bounded (250 ms, then retry).

Open:

- `viewport.c` still waits without a timeout (unused by the browser).
- No service worker push, screen sharing check, or login filling in subframes.
- Windows and Linux backends lack the macOS-only web view features.

To diagnose a live freeze: `sample causality-browser 5 -file <path>`.
Use `/usr/bin/log`; `log` is a zsh builtin.
