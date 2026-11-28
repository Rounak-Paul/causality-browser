# Causality Browser

A desktop browser built on Causality's native WebView. Pages fill a rounded
frame beside a slim tab rail, and a floating **island** at the bottom holds
navigation, the address bar and the menu. On macOS the island floats over the
full-height page, covering what lies directly beneath it, and scrolling over it
scrolls the page; elsewhere it sits in a strip below the page.

## The island

It holds Back, Forward, the address bar with the bookmark star and
Reload or Stop, the **…** menu and a load progress line. Panels open upward
from it.

Typing shows matching bookmarks and history; the arrow keys choose one and
Enter opens it. The best match also completes inline. Clicking the address
selects it, a second click places the cursor, double-click selects a word and
triple-click everything. Right-click offers editing commands and **Paste and
go**. Searches use DuckDuckGo.

The **…** menu has new and reopened tabs, bookmarks and history, the Start
Page, copy address, zoom, the **Dark**, **Light** and **Dusk** themes, and
clearing of site permissions and saved passwords.

## Tabs

The rail shows site icons; **›** expands it to titles and group names and
**‹** collapses it. Right-click a tab to reload, duplicate, group, move or
close it. Drag a tab onto another to group them, or onto a group to move it.
Right-click a group to rename it, open a tab inside, ungroup or close it.

## Start Page and library

A new tab shows search, your bookmarks and recently visited pages.
**Bookmarks** and **History** open a searchable page, grouped by day, listing
the newest 100 matches. Up to 5,000 visited addresses are kept.

## Shortcuts

Use Cmd on macOS and Ctrl elsewhere.

| Keys | Action |
|---|---|
| Cmd+T / W | New tab / close tab |
| Cmd+Shift+T | Reopen a closed tab |
| Cmd+1–8, Cmd+9 | Select a tab, or the last one |
| Ctrl+Tab, Cmd+Shift+] / [ | Next or previous tab |
| Cmd+L / R | Address bar / reload |
| Cmd+[ / ] | Back / forward |
| Cmd+D | Bookmark the page |
| Cmd+Shift+B, Cmd+Y | Bookmarks, history |
| Cmd+Shift+H | Start Page |
| Cmd + / - / 0 | Zoom in, out, reset |
| Cmd+\ | Expand or collapse the tab rail |
| Esc | Close a panel, abandon an edit or stop loading |

## Pages

Pages that open another window get a tab, which they can message and close.
A bell on a background tab means it is waiting to show a dialog. Downloads
save to the Downloads folder, and mail and telephone links open in the
system's default app. Linked popups, queued dialogs, downloads and external
links are macOS features.

## Between launches

The browser restores its tabs, groups, selected tab, per-tab zoom, tab rail,
and window size and position. Restored pages load when first selected, and a
restored tab does not send notifications until then. Back and forward history
is restored on macOS 12 and later.

On macOS, website sign-ins and storage are kept, including cookies a site
marks for the current session only, so sign out of a site to end its session;
quitting does not. This data lives in your user Library, readable by your
account.

## Calls (macOS)

The first time a site asks for the camera or microphone, the browser asks you,
then macOS may ask about the app. Approvals are remembered; **Reset site
permissions** in the **…** menu clears them. Open the app through Finder or
`open`: if you run the executable from a terminal, macOS attributes the request
to the terminal and can end the browser.

## Passwords (macOS)

When you sign in on an HTTPS site, the browser offers to save the password in
your keychain, and fills it in the next time. Sign-in forms inside embedded
frames are not filled. **Forget saved passwords** removes everything the
browser saved. macOS may ask to allow keychain access after a rebuild.

## Notifications (macOS 11 and later)

A site that asks to notify you needs your approval, and macOS asks once to
allow the app's notifications. Click a notification to return to its tab.
Notifications arrive only while the browser is running with that page loaded;
background push is not supported.

## Build

From the repository root, with CMake 3.22 or newer and a C/C++ toolchain:

```sh
git submodule update --init --recursive
cmake -S . -B build
cmake --build build --config Release --parallel
```

The Release build goes to `bin/causality-browser.app` on macOS,
`bin/causality-browser` on Linux, or `bin/causality-browser.exe` on Windows.
Intermediate artifacts go to the configured build directory. The browser
accepts an optional initial HTTP or HTTPS address as its only launch argument:

```sh
open bin/causality-browser.app --args https://example.com
```

The macOS bundle is signed ad hoc, so macOS may ask for camera and microphone
access again after a rebuild. Pass `-DBROWSER_CODESIGN_IDENTITY="..."` to sign
with your own identity.

- **macOS** uses Xcode's command-line toolchain and the Vulkan SDK. Set
  `VULKAN_SDK` to the SDK's macOS directory if CMake cannot find it. MoltenVK
  is linked statically and the browser uses the OS's WebKit framework.
  For one binary with both Mac architectures, pass
  `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` at configure time. The default
  deployment target is macOS 11, subject to the GPU and Vulkan requirements.
- **Windows** uses Visual Studio's C/C++ tools and the Vulkan SDK. Extract the
  `Microsoft.Web.WebView2` NuGet package and pass
  `-DCAUSALITY_WEBVIEW2_SDK_DIR=C:/path/to/extracted/package` at configure
  time. The executable links the WebView2 loader statically. The target computer
  needs the Microsoft Edge WebView2 Runtime, the MSVC runtime, and a
  Vulkan 1.3-capable graphics driver.
- **Linux** uses a C/C++ toolchain and the Vulkan, shaderc, glslang,
  SPIRV-Tools, and GLFW platform development dependencies. Install the
  `pkg-config` development packages for GTK 3 (`gtk+-3.0`) and
  WebKitGTK (`webkit2gtk-4.1` or `webkit2gtk-4.0`). The target computer
  needs the matching libraries, an X11 or XWayland session, and a
  Vulkan 1.3-capable driver.

CMake reports the selected Causality WebView backend at configure time.
If the Windows or Linux SDK is missing at build time, the executable can
open the browser shell and display a WebView availability message.

Copy the app or executable for the destination's OS and architecture. The app uses
the target system's libraries, GPU driver, and WebView runtime.
