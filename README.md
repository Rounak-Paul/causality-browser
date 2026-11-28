# Causality Browser

A desktop browser foundation built on Causality's native WebView. The
bottom address dock and Start Page open websites or search with DuckDuckGo.
The address field's trailing control switches between Go, Reload, and Stop.
Pages that open another window get a tab, which they can message and close.
A bell on a background tab means it is waiting to show a dialog. Downloads
save to the Downloads folder, and mail and telephone links open in the
system's default app. Linked popups, queued dialogs, downloads, and external links
are macOS features.

The Causality title bar and tab panel share a solid theme color. The page
sits inside a rounded frame with a thin edge and slim right and bottom
gutters. The Causality address dock floats over the page on macOS 26 and
later. Other builds place it in a compact bottom lane.

## Address bar

Clicking the address bar selects it; click again to place the cursor, drag to
select, double-click for a word and triple-click for everything. Typing
completes from bookmarks and history, with the added part selected. Standard
editing, undo and redo shortcuts work, and a right-click offers cut, copy,
paste, **Paste and go**, select all, undo and redo.

## Tabs

Use **+** on the left tab panel to open a tab. The bottom **›** expands the rail to
show tab titles and group names. **‹** returns to tab icons and folder tiles.
Click a folder to show or hide its tabs.

Drag one tab onto another to group them, or drop a tab onto an existing
folder. In the expanded rail, the folder button next to **Tabs** can create
a named group or move the active tab. A group's **+** opens a tab inside it,
and **×** removes the group while keeping its tabs. An individual tab's **×**
closes that tab.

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

## History and bookmarks

**Bookmark this page** (Cmd/Ctrl+D) saves the current address. **Bookmarks**
and **History** (Cmd/Ctrl+Y) open a searchable list of the newest 100 matches;
**×** removes an entry and **Clear history** erases the history. Up to 5,000
visited addresses are kept.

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

## Appearance

Open the **…** browser menu to return to the Start Page, copy the current
address, or change page zoom. Under **Appearance**, choose **Dark**,
**Light**, or **Dusk**. The palette applies immediately to the browser chrome
and is saved for your next launch. Websites render their own styles.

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
