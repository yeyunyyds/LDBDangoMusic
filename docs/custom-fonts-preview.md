# Custom lyric fonts — initial development milestone

This branch implements a single global lyric font using the existing GDI rasterizer and D3D9 renderer. Original lyrics, translation, title and artist share the selected font. Menu fonts are unchanged.

Exit L4D2 and edit `bin/neko/plugins/L4D2DangoMusic/config.json`:

```json
"lyricFont": {
  "face": "Microsoft YaHei",
  "file": "",
  "weight": 400,
  "italic": false,
  "spacing": 0
}
```

For an installed font specify its Windows font family name in `face`. For a private font, place a trusted TTF/OTF/TTC file in `bin/neko/plugins/L4D2DangoMusic/fonts/`, specify its filename in `file`, and specify its actual GDI family name in `face` (not necessarily the filename). Only a filename is accepted. TTC selection uses the requested family. GDI-compatible font formats and face names are required. Invalid or unavailable selections fall back to the default. Default settings preserve the previous font creation path.

Font changes invalidate the glyph atlas and layout revision through the existing render settings boundary. Private resources are released after deselecting/deleting the GDI font. Existing visual presets retain the selected font. No new game hooks, executable or DLL dependencies.

Game menu: Appearance & Presets → Lyric Font. Select installed fonts or private font families discovered in the fonts folder, preview immediately, change weight/italic/spacing, refresh the list, or restore default. Save from the root menu. Explicit missing-BMP-glyph fallback uses Microsoft YaHei; multi-codepoint runs and supplementary characters use GDI font linking. Full complex-script shaping and all-script coverage are not guaranteed. The family catalog reads bounded SFNT/TTC name tables without loading every private file. Actual font resolution and visual metrics still need runtime verification. Windows runtime testing is required (including font height/overhang, mixed scripts, TTC, and reset/unload behavior). No release claim.

Menu refinement: system fonts have common, A–F, G–L, M–R, S–Z, other-language and all-font groups. Selected rows are highlighted. The font menu reports the resolved GDI face and fallback state; preview is forced to screen space without altering saved world settings. Private font registrations are non-enumerable to avoid polluting the system-font list. Full Unicode font names still depend on the existing HUD font coverage.

Resource lifecycle: atlas eviction and glow changes now retain the selected GDI font; changing font/size or requesting a reload releases it at the render boundary. Device reset/shutdown still releases both. Re-selecting a successful font is a no-op; refresh retries a private or failed font. The fonts directory is created at plugin startup when possible. A Windows x86 fixture checks installed font enumeration, SFNT name parsing, invalid data rejection, and private GDI resource load/measure/release. The fixture is not a substitute for in-game validation.
