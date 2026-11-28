# Browser UI

Identity (keep): Causality title bar, slim tab rail, rounded page, and the
floating bottom island. The user rejected a conventional top toolbar with a
native frame.

## Modules
- `browser/window.c`: coordinator. Owns state; `on_command` is the single
  dispatcher for island, rail, menu and keys. `update_surface` picks web page,
  Start Page or library.
- `browser/commands.c`: shortcut table. `system/shortcuts_mac.m` routes it
  while WebKit has focus.
- `browser/tabs.c`: tab and group model, no widgets besides page hosts.
- `ui/sidebar.c` rail, `ui/toolbar.c` island and suggestions, `ui/menu.c`,
  `ui/notices.c`, `ui/start_page.c`, `ui/library.c`, `ui/site_icon.c`.
- `browser/favicons.c` plus `system/favicon_mac.m`: icons by host, cached raw.
- `appearance/theme.c`: all CSS and the Dark, Light, Dusk palettes.

## Causality behaviors relied on
- `floating` divs are cut out of native web views; panels open upward.
- Pages use the full frame under the island (`floating` + `scroll_through`); do
  not inset page content, the user rejected pages ending short.
- `flex-basis: 0` means content size, so shared columns use `1px`.
- `max-width` does not centre; use a centred row with a shrinking basis.
- `ca_reconcile_begin` needs a UI context (`ca_ui_begin` or `on_frame`). Release
  builds drop the assert, and building pages outside it destroys other web views.
- `ca_div_screen_rect` takes divs only, not widgets.

## Verification
Scratch harness drives `browser_run` with synthetic events and
`ca_window_capture` (Causality layer only, never page pixels). Synthetic input
must also fake `+[NSEvent pressedMouseButtons]` and `mouseLocation`, which the
title-bar and resize passes read. Restore checks must load every restored tab, not just count them. Page size
matching the frame is checked through `innerWidth`/`innerHeight`. Not verified:
island over a real rendered
page, scroll forwarding, favicons from real sites, Windows and Linux.
