# N4-C Source-native textured lyrics — experimental

Baseline N4-B commit 055581b972cae735fddc6f7b93c5b4868b07a97f (user log: 19,292 valid native masks, zero misses; N4-A world-quads visually accepted). N4-C is isolated on experiment/v1.2.1-native-world. No main/version release.

This build adds F7 mode 5 (after 64/250/NOZ/lyric rectangles), a native Source-owned BGRA8888 procedural atlas texture created using the verified CMaterialSystem::CreateProceduralTexture[79], an engine-owned UnlitGeneric material built with real KeyValues (client.dll functions verified against uploaded exact binary), and dynamic Source mesh with packed position/UV/vertexcolor plus triangle indices. Existing frame-by-frame lyric animation, placement, real glyph and glow masks, translation and per-panel smoothing are preserved. The atlas is limited to 4*1024² pages, each glyph mask is retained by shared ownership. Data are copied to one stable native atlas snapshot per dirty page, rather than one texture per glyph or a D3D9 texture pointer.

IVTFTexture::Width[13], Height[14], Format[19], ImageData[36] are derived from the provided Source header and checked for shape and writable storage before copying. Both Source material globals and KeyValues function entry points must match the uploaded client/materialsystem binaries before any texture/material creation. Unknown build or mesh descriptor changes refuse the native render path and draw N4-A diagnostic rectangles. This minimizes unverified calls, but x86 CI alone cannot prove runtime ABI correctness or pixel visibility.

The queued render context is recognized; texture uploads are conservatively deferred in queue mode. Existing resident pages may use queued CMatQueuedMesh Lock/Unlock/Draw with Source-owned buffers. New pages in queued mode fall back to old N4-A coloured diagnostic geometry until a safe direct-context upload can occur; queued visibility remains an explicit separate test.

No A2V deletion, no default-on native lyrics, no production release. The N4-C experimental mode requires fifth F7 press. On success, text_quads, text_batches, text_pages, text_uploads and text_regen advance; text_fails should remain zero and no fallback rectangles should be drawn. With testing off, existing world lyrics behave as before.

Only after Source textured mode is visibly correct, test AFK camera, third-person, menu, level switches, resolution reset and queued rendering. Production cutover/old-hook removal is N5.
