# Custom lyric fonts — initial development milestone

This branch implements a single global lyric font using the existing GDI rasterizer and D3D9 renderer. Original lyrics, translation, title and artist share the selected font. Menu fonts are unchanged.

Exit L4D2 and edit `bin/neko/plugins/L4D2DangoMusic/config.json`:

```json
"lyricFont": {
  "face": "Microsoft YaHei",
  "file": "",
  "weight": 400,
  "italic": false
}
```

For an installed font specify its Windows font family name in `face`. For a private font, place a trusted TTF/OTF/TTC file in `bin/neko/plugins/L4D2DangoMusic/fonts/`, specify its filename in `file`, and specify its actual GDI family name in `face` (not necessarily the filename). Only a filename is accepted. TTC selection uses the requested family. GDI-compatible font formats and face names are required. Invalid or unavailable selections fall back to the default. Default settings preserve the previous font creation path.

Font changes invalidate the glyph atlas and layout revision through the existing render settings boundary. Private resources are released after deselecting/deleting the GDI font. Existing visual presets retain the selected font. No new game hooks, executable or DLL dependencies.

Not yet implemented: menu selection, font enumeration, immediate preview, explicit missing-glyph fallback, character spacing, diagnostics of the actual resolved face. GDI font linking may provide some fallback but is not guaranteed for every script. Windows runtime testing is required (including font height/overhang, mixed scripts, TTC, and reset/unload behavior). No release claim.
