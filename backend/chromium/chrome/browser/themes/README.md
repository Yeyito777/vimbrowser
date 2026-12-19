# Browser themes

[ThemeService](theme_service.h) selects the native system theme or a local
color preference, subject to profile policy. [BrowserThemePack](browser_theme_pack.h)
derives an in-memory palette for the color provider. Vimbrowser does not install
theme extensions, load theme packs from disk or sync themes.
