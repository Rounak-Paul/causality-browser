#include "theme.h"

#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

/* Shell: title bar, page and the floating island. */
static const char shell_styles[] =
    ".ca-titlebar { height: 32px; padding: 0 8px; background: var(--ca-bg-void); border-bottom-width: 0; }"
    ".ca-titlebar-title { font-size: 12px; font-weight: normal; color: var(--ca-text-medium); }"
    ".browser { background: var(--ca-bg-void); }"
    ".tool { width: 28px; height: 28px; flex-shrink: 0; padding: 0; text-align: center; font-size: 15px;"
    "        color: var(--ca-text-medium); background: transparent; border-radius: 9px; }"
    ".tool:hover, .tool:active { color: var(--ca-text-bright); background: var(--ca-bg-surface); }"
    ".tool:disabled, .tool:disabled:hover { color: var(--ca-text-dim); background: transparent; }"
    ".tool.on, .tool.on:hover { color: var(--ca-accent); }"
    ".tool.open, .tool.open:hover { color: var(--ca-on-accent); background: var(--ca-accent); }"
    ".tool:focus, .menu-item:focus, .choice:focus, .action:focus, .primary:focus,"
    ".tab-title:focus, .tab-tile:focus, .group-title:focus, .tile:focus, .link:focus, .suggestion:focus"
    "    { border: 1px solid var(--ca-accent); }"
    ".main { flex-grow: 1; flex-basis: 1px; min-width: 0; flex-direction: column; align-items: stretch;"
    "        padding: 0 4px 4px 0; }"
    ".body, .page-surface, .page-pages, .page-frame, .page { width: 100%; flex-grow: 1; min-width: 0;"
    "    min-height: 0; flex-direction: column; align-items: stretch; }"
    ".page-surface { padding: 1px; overflow: hidden; background: var(--browser-page-edge); border-radius: 15px; }"
    ".page-pages { background: var(--ca-bg-base); border-radius: 14px; }"
    ".page { border-radius: 14px; }"
    ".dock-lane { width: 100%; height: 56px; flex-shrink: 0; padding: 0 8px 8px; justify-content: center;"
    "             align-items: flex-end; }"
    ".floats .dock-lane { left: 0; bottom: 4px; }"
    ".island { flex-basis: 540px; flex-shrink: 1; min-width: 0; height: 42px; padding: 5px 6px 0;"
    "          align-items: stretch; background: var(--browser-panel-surface);"
    "          border: 1px solid var(--browser-page-edge); border-radius: 21px; }"
    ".island-row { width: 100%; height: 30px; flex-shrink: 0; gap: 3px; align-items: center; }"
    ".island-end { width: 30px; flex-shrink: 0; justify-content: flex-end; }"
    ".address-box { flex-grow: 1; flex-basis: 1px; min-width: 40px; height: 30px; padding: 0 2px 0 9px; gap: 5px;"
    "    align-items: center; overflow: hidden; background: var(--ca-bg-surface);"
    "    border: 1px solid var(--ca-bg-surface); border-radius: 13px; }"
    ".address-box:focus-within { border-color: var(--ca-accent); }"
    ".site-icon { width: 15px; font-size: 13px; text-align: center; color: var(--ca-text-muted); flex-shrink: 0; }"
    ".site-icon.insecure { color: var(--ca-warning); }"
    ".address { height: 28px; flex-grow: 1; flex-basis: 1px; min-width: 0; padding: 0 2px; font-size: 13px;"
    "           color: var(--ca-text-bright); background: transparent; }"
    ".address-box .tool { width: 24px; height: 24px; font-size: 13px; border-radius: 8px; }"
    ".address-box .tool:hover { background: var(--ca-bg-overlay); }"
    ".progress { width: 100%; height: 2px; margin: 2px 14px 0; flex-shrink: 1; background: transparent;"
    "            border-radius: 1px; }"
    ".ca-tooltip { background: var(--ca-bg-overlay); color: var(--ca-text-bright); border-radius: 8px; }"
    ".ca-context-menu { background: var(--ca-bg-elevated); color: var(--ca-text-bright); border-radius: 12px; }"
    ".ca-overlay-hover { background: var(--ca-bg-surface); }";

/* The tab rail. */
static const char sidebar_styles[] =
    ".sidebar { width: 214px; flex-shrink: 0; flex-direction: column; padding: 4px 6px 6px; gap: 6px;"
    "           align-items: stretch; background: var(--ca-bg-void); }"
    ".sidebar.collapsed { width: 46px; padding: 4px 5px 6px; }"
    ".nav-item { width: 100%; height: 32px; flex-shrink: 0; padding: 0 9px; text-align: left; font-size: 13px;"
    "            color: var(--ca-text-medium); background: transparent; border-radius: 10px; }"
    ".nav-item:hover { background: var(--ca-bg-surface); color: var(--ca-text-bright); }"
    ".sidebar.collapsed .nav-item { text-align: center; padding: 0; font-size: 16px; }"
    ".tab-list { flex-grow: 1; min-height: 0; overflow-y: auto; gap: 4px; align-items: stretch;"
    "            flex-direction: column; }"
    ".tab-slot { width: 100%; height: 36px; flex-shrink: 0; justify-content: center; align-items: center; }"
    ".tab-row { width: 100%; height: 34px; flex-shrink: 0; align-items: center; gap: 4px; padding: 0 3px 0 8px;"
    "           border-radius: 11px; overflow: hidden; }"
    ".tab-row:hover { background: var(--ca-bg-elevated); }"
    ".tab-row.grouped { padding-left: 18px; }"
    ".tab-row.active, .tab-row.active:hover { background: var(--ca-bg-surface); }"
    ".tab-icon { width: 16px; height: 16px; flex-shrink: 0; border-radius: 5px; }"
    ".tab-glyph { width: 16px; flex-shrink: 0; font-size: 13px; text-align: center; color: var(--ca-text-muted); }"
    ".tab-glyph.attention { color: var(--ca-warning); }"
    ".tab-title { flex-grow: 1; flex-basis: 1px; min-width: 0; height: 30px; padding: 0 2px; gap: 8px;"
    "    align-items: center; overflow: hidden; background: transparent; border-radius: 8px; }"
    ".tab-text { flex-grow: 1; flex-basis: 1px; min-width: 0; font-size: 12px; overflow: hidden;"
    "    text-overflow: ellipsis; color: var(--ca-text-medium); }"
    ".tab-row.active .tab-text { color: var(--ca-text-bright); }"
    ".tab-close { width: 24px; height: 24px; flex-shrink: 0; padding: 0; text-align: center; font-size: 13px;"
    "    color: var(--ca-text-muted); background: transparent; border-radius: 8px; opacity: 0; }"
    ".tab-row:hover .tab-close, .tab-row.active .tab-close, .group-row .tab-close { opacity: 1; }"
    ".tab-close:hover { background: var(--ca-bg-overlay); color: var(--ca-text-bright); }"
    ".tab-tile { width: 36px; height: 36px; flex-shrink: 0; align-items: center; justify-content: center;"
    "            background: var(--ca-bg-elevated); border-radius: 12px; padding: 0; text-align: center;"
    "            font-size: 14px; color: var(--ca-text-medium); }"
    ".tab-tile:hover { background: var(--ca-bg-surface); }"
    ".tab-tile.active, .tab-tile.active:hover { background: var(--ca-bg-overlay); color: var(--ca-accent); }"
    ".tab-tile .tab-glyph { color: var(--ca-text-medium); }"
    ".tab-tile.active .tab-glyph { color: var(--ca-accent); }"
    ".group-row { width: 100%; height: 30px; flex-shrink: 0; align-items: center; gap: 4px;"
    "             background: var(--ca-bg-elevated); border-radius: 10px; padding: 0 3px; }"
    ".group-title { flex-grow: 1; flex-basis: 1px; min-width: 0; height: 26px; padding: 0 6px; text-align: left;"
    "    font-size: 12px; font-weight: bold; overflow: hidden; text-overflow: ellipsis;"
    "    color: var(--ca-text-medium); background: transparent; border-radius: 8px; }"
    ".group-title:hover { background: var(--ca-bg-surface); color: var(--ca-text-bright); }"
    ".group-name { width: 100%; height: 26px; padding: 0 6px; font-size: 12px; color: var(--ca-text-bright);"
    "    background: var(--ca-bg-base); border: 1px solid var(--ca-accent); border-radius: 8px; }"
    ".sidebar-foot { width: 100%; flex-shrink: 0; flex-direction: column; gap: 2px; }";

/* Panels that float above the page. */
static const char overlay_styles[] =
    ".overlay-row { position: absolute; left: 0; bottom: 56px; width: 100%; padding: 0 12px; z-index: 20;"
    "    justify-content: center; align-items: flex-end; }"
    ".popover { flex-direction: column; align-items: stretch; padding: 6px; gap: 2px;"
    "           background: var(--ca-bg-elevated); border: 1px solid var(--browser-page-edge); border-radius: 18px; }"
    ".suggestions { flex-basis: 540px; flex-shrink: 1; min-width: 0; }"
    ".suggestion { width: 100%; height: 34px; flex-shrink: 0; padding: 0 8px; gap: 8px; align-items: center;"
    "    background: transparent; border-radius: 8px; }"
    ".suggestion:hover { background: var(--browser-hover); }"
    ".suggestion.selected, .suggestion.selected:hover { background: var(--browser-selected); }"
    ".suggestion-title { flex-grow: 1; flex-basis: 1px; min-width: 0; font-size: 13px; overflow: hidden;"
    "    text-overflow: ellipsis; color: var(--ca-text-bright); }"
    ".suggestion-url { flex-grow: 1; flex-basis: 1px; min-width: 0; font-size: 12px; overflow: hidden;"
    "    text-overflow: ellipsis; color: var(--ca-text-muted); }"
    ".menu-span { flex-basis: 540px; flex-shrink: 1; min-width: 0; justify-content: flex-end;"
    "    align-items: flex-end; }"
    ".menu { width: 272px; flex-shrink: 0; }"
    ".menu-item { width: 100%; height: 30px; flex-shrink: 0; padding: 0 8px; gap: 8px; align-items: center;"
    "    background: transparent; border-radius: 7px; }"
    ".menu-item:hover, .menu-item:active { background: var(--browser-hover); }"
    ".menu-icon { width: 18px; font-size: 14px; text-align: center; color: var(--ca-text-muted); flex-shrink: 0; }"
    ".menu-label { flex-grow: 1; flex-basis: 1px; font-size: 13px; color: var(--ca-text-bright); }"
    ".menu-item:disabled .menu-label { color: var(--ca-text-dim); }"
    ".menu-key { font-size: 12px; color: var(--ca-text-muted); text-align: right; flex-shrink: 0; }"
    ".menu-rule { width: 100%; height: 1px; flex-shrink: 0; margin: 4px 0; background: var(--browser-page-edge); }"
    ".menu-row { width: 100%; height: 34px; flex-shrink: 0; padding: 0 2px 0 8px; gap: 8px; align-items: center; }"
    ".segment { height: 30px; gap: 2px; padding: 2px; align-items: center; background: var(--ca-bg-surface);"
    "    border-radius: 9px; flex-shrink: 0; }"
    ".segment .tool { width: 28px; height: 26px; }"
    ".segment .zoom-value { width: 54px; font-size: 12px; }"
    ".choice { height: 26px; width: 62px; flex-shrink: 0; padding: 0; text-align: center; font-size: 12px;"
    "    color: var(--ca-text-medium); background: transparent; border-radius: 7px; }"
    ".choice:hover { background: var(--browser-hover); color: var(--ca-text-bright); }"
    ".choice.selected, .choice.selected:hover { background: var(--ca-bg-base); color: var(--ca-text-bright); }"
    ".toast-row { position: absolute; left: 0; top: 14px; width: 100%; justify-content: center; z-index: 25; }"
    ".toast { height: 40px; padding: 0 6px 0 14px; gap: 10px; align-items: center; flex-direction: row;"
    "    background: var(--ca-bg-elevated); border: 1px solid var(--browser-page-edge); border-radius: 20px; }"
    ".toast-text { font-size: 13px; color: var(--ca-text-bright); max-width: 520px; overflow: hidden;"
    "    text-overflow: ellipsis; }"
    ".toast .tool { width: 28px; height: 28px; font-size: 13px; }"
    ".card { position: absolute; right: 18px; top: 16px; width: 340px; padding: 16px; gap: 10px; z-index: 28; }"
    ".card-title { font-size: 14px; font-weight: bold; color: var(--ca-text-bright); }"
    ".card-text { font-size: 13px; color: var(--ca-text-medium); }"
    ".card-actions { width: 100%; height: 32px; gap: 8px; justify-content: flex-end; align-items: center; }"
    ".primary, .action { height: 30px; flex-shrink: 0; padding: 0 14px; font-size: 13px; text-align: center;"
    "    border-radius: 8px; }"
    ".primary { color: var(--ca-on-accent); background: var(--ca-accent); }"
    ".action { color: var(--ca-text-bright); background: var(--ca-bg-surface); }"
    ".action:hover { background: var(--ca-bg-overlay); }";

/* The Start Page and the library, which replace the page. */
static const char content_styles[] =
    ".start, .library { width: 100%; flex-grow: 1; min-height: 0; flex-direction: column; overflow-y: auto;"
    "    align-items: center; background: var(--ca-bg-base); border-radius: 15px; }"
    ".centered { width: 100%; justify-content: center; align-items: flex-start; flex-shrink: 0; }"
    ".column { flex-basis: 768px; flex-shrink: 1; min-width: 0; flex-direction: column; align-items: stretch;"
    "    padding: 0 24px 72px; gap: 6px; }"
    ".entries { width: 100%; flex-direction: column; align-items: stretch; gap: 4px; flex-shrink: 0; }"
    ".start-row { width: 100%; height: 46px; margin-top: 64px; flex-shrink: 0; justify-content: center; }"
    ".start-mark { width: 46px; height: 46px; align-items: center; justify-content: center;"
    "              background: var(--ca-bg-surface); border-radius: 14px; }"
    ".start-icon { font-size: 25px; color: var(--ca-accent); }"
    ".start-title { width: 100%; margin-top: 6px; margin-bottom: 12px; text-align: center; font-size: 27px;"
    "    font-weight: bold; color: var(--ca-text-bright); }"
    ".search-box { width: 100%; height: 46px; flex-shrink: 0; padding: 0 8px 0 14px; gap: 10px; align-items: center;"
    "    background: var(--ca-bg-surface); border: 1px solid var(--browser-page-edge); border-radius: 14px; }"
    ".search-box:focus-within { border-color: var(--ca-accent); background: var(--ca-bg-base); }"
    ".search-box .address { height: 40px; font-size: 15px; }"
    ".section { width: 100%; margin-top: 26px; margin-bottom: 4px; font-size: 12px; font-weight: bold;"
    "    color: var(--ca-text-muted); }"
    ".start-links { width: 100%; flex-direction: column; align-items: stretch; gap: 4px; flex-shrink: 0; }"
    ".tiles { width: 100%; flex-direction: row; flex-wrap: wrap; gap: 10px; }"
    ".tile { width: 102px; height: 88px; flex-shrink: 0; flex-direction: column; gap: 10px; padding: 14px 8px 8px;"
    "    align-items: center; background: transparent; border-radius: 12px; }"
    ".tile:hover { background: var(--browser-hover); }"
    ".tile-badge { width: 40px; height: 40px; flex-shrink: 0; align-items: center; justify-content: center;"
    "    background: var(--ca-bg-surface); border-radius: 12px; }"
    ".tile-icon { width: 22px; height: 22px; border-radius: 5px; }"
    ".tile-letter { font-size: 18px; color: var(--ca-accent); text-align: center; }"
    ".tile-title { width: 100%; font-size: 12px; text-align: center; overflow: hidden; text-overflow: ellipsis;"
    "    color: var(--ca-text-medium); }"
    ".link-row { width: 100%; height: 40px; flex-shrink: 0; align-items: center; gap: 4px; }"
    ".link { flex-grow: 1; flex-basis: 1px; min-width: 0; height: 38px; padding: 0 10px; gap: 12px;"
    "    align-items: center; background: transparent; border-radius: 9px; }"
    ".link:hover { background: var(--browser-hover); }"
    ".link-title { flex-grow: 3; flex-basis: 1px; min-width: 0; font-size: 13px; overflow: hidden;"
    "    text-overflow: ellipsis; color: var(--ca-text-bright); }"
    ".link-url { flex-grow: 2; flex-basis: 1px; min-width: 0; font-size: 12px; overflow: hidden;"
    "    text-overflow: ellipsis; color: var(--ca-text-muted); }"
    ".link-time { width: 44px; flex-shrink: 0; font-size: 12px; text-align: right; color: var(--ca-text-dim); }"
    ".link-row .tool { opacity: 0; }"
    ".link-row:hover .tool { opacity: 1; }"
    ".library-head { width: 100%; height: 40px; margin-top: 28px; margin-bottom: 8px; flex-shrink: 0; gap: 10px;"
    "    align-items: center; }"
    ".library-title { flex-grow: 1; font-size: 22px; font-weight: bold; color: var(--ca-text-bright); }"
    ".library .search-box { height: 38px; border-radius: 10px; }"
    ".library .search-box .address { height: 34px; font-size: 13px; }"
    ".empty { width: 100%; margin-top: 40px; text-align: center; font-size: 13px; color: var(--ca-text-muted); }";

static const uint32_t canvas_rgb[BROWSER_THEME_COUNT] = {
    [BROWSER_THEME_DARK] = 0x171b22,
    [BROWSER_THEME_LIGHT] = 0xf0f3f8,
    [BROWSER_THEME_DUSK] = 0x211b28,
};

static const uint32_t panel_color[BROWSER_THEME_COUNT] = {
    [BROWSER_THEME_DARK] = 0x222832f2,
    [BROWSER_THEME_LIGHT] = 0xfffffff2,
    [BROWSER_THEME_DUSK] = 0x302638f2,
};

static const uint32_t page_edge_color[BROWSER_THEME_COUNT] = {
    [BROWSER_THEME_DARK] = 0x303947ff,
    [BROWSER_THEME_LIGHT] = 0xd7dfeaff,
    [BROWSER_THEME_DUSK] = 0x493c55ff,
};

static const struct {
    const char *variable;
    uint32_t rgb[BROWSER_THEME_COUNT];
} palette[] = {
    /* CSS color role          Dark       Light      Dusk */
    { "--ca-bg-base",       { 0x191e26,  0xf7f9fc,  0x282030 } },
    { "--ca-bg-elevated",   { 0x222832,  0xffffff,  0x302638 } },
    { "--ca-bg-surface",    { 0x2c3441,  0xe8edf5,  0x3d3048 } },
    { "--ca-bg-overlay",    { 0x3e4a5c,  0xd7e2f0,  0x51405f } },
    { "--ca-separator",     { 0x354050,  0xd2dbe8,  0x4b3c56 } },
    { "--ca-text-bright",   { 0xeaf0f8,  0x172130,  0xf4eaf8 } },
    { "--ca-text-medium",   { 0xc6d0df,  0x38465a,  0xdfcce8 } },
    { "--ca-text-muted",    { 0xa1afc2,  0x55647a,  0xbda8ca } },
    { "--ca-text-dim",      { 0x6c798c,  0x8d99ab,  0x84728f } },
    { "--ca-accent",        { 0xa3c8ff,  0x2458a8,  0xdfb8ff } },
    { "--ca-on-accent",     { 0x12233b,  0xffffff,  0x301344 } },
    { "--ca-success",       { 0x92d6ad,  0x176348,  0x9dd6b2 } },
    { "--ca-warning",       { 0xf2c18c,  0x8a4700,  0xf7c694 } },
    { "--ca-danger",        { 0xad3c4e,  0xaf3042,  0xa74065 } },
    { "--ca-on-danger",     { 0xffffff,  0xffffff,  0xffffff } },
};

Ca_Instance *browser_create_ui_instance(const char *app_name)
{
    Ca_InstanceDesc desc = {.app_name = app_name};
#if defined(__APPLE__)
    desc.font_path = "/System/Library/Fonts/Supplemental/Arial.ttf";
    desc.bold_font_path = "/System/Library/Fonts/Supplemental/Arial Bold.ttf";
#elif defined(_WIN32)
    char directory[MAX_PATH];
    char regular[MAX_PATH + 24], bold[MAX_PATH + 24];
    UINT length = GetWindowsDirectoryA(directory, sizeof(directory));
    if (length && length < sizeof(directory)) {
        snprintf(regular, sizeof(regular), "%s\\Fonts\\segoeui.ttf", directory);
        snprintf(bold, sizeof(bold), "%s\\Fonts\\segoeuib.ttf", directory);
        desc.font_path = regular;
        desc.bold_font_path = bold;
    }
#elif defined(__linux__)
    static const char *const fonts[][2] = {
        {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
         "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"},
        {"/usr/share/fonts/TTF/DejaVuSans.ttf",
         "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"},
        {"/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf",
         "/usr/share/fonts/liberation-sans/LiberationSans-Bold.ttf"},
    };
    for (size_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); ++i) {
        if (access(fonts[i][0], R_OK) == 0 && access(fonts[i][1], R_OK) == 0) {
            desc.font_path = fonts[i][0];
            desc.bold_font_path = fonts[i][1];
            break;
        }
    }
#endif
    return ca_instance_create(&desc);
}

const char *browser_theme_name(BrowserTheme theme)
{
    static const char *const names[BROWSER_THEME_COUNT] = {
        [BROWSER_THEME_DARK] = "Dark",
        [BROWSER_THEME_LIGHT] = "Light",
        [BROWSER_THEME_DUSK] = "Dusk",
    };
    return names[theme];
}

Ca_Stylesheet *browser_theme_create(BrowserTheme theme, uint32_t *canvas_color)
{
    const char *const parts[] = {shell_styles, sidebar_styles, overlay_styles, content_styles};
    char css[sizeof(shell_styles) + sizeof(sidebar_styles) + sizeof(overlay_styles) +
             sizeof(content_styles)];
    snprintf(css, sizeof(css), "%s%s%s%s", parts[0], parts[1], parts[2], parts[3]);
    Ca_Stylesheet *stylesheet = ca_css_parse(css);
    if (!stylesheet)
        return NULL;

    /* Causality stores colors as RRGGBBAA. These palette entries are opaque. */
    uint32_t canvas = (canvas_rgb[theme] << 8) | 0xffu;
    bool themed = ca_css_set_color_var(stylesheet, "--ca-bg-void", canvas) &&
        ca_css_set_color_var(stylesheet, "--browser-panel-surface", panel_color[theme]) &&
        ca_css_set_color_var(stylesheet, "--browser-page-edge", page_edge_color[theme]);
    for (size_t i = 0; themed && i < sizeof(palette) / sizeof(palette[0]); ++i)
        themed = ca_css_set_color_var(stylesheet, palette[i].variable,
                                      (palette[i].rgb[theme] << 8) | 0xffu);
    if (!themed) {
        ca_css_destroy(stylesheet);
        return NULL;
    }
    *canvas_color = canvas;
    return stylesheet;
}
