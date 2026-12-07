# Native World Renderer N4-A

This experimental branch changes neither main nor released v1.2.0. The previous user's native N1–N3 game session reported NO visible rectangle, although post-scene callbacks, game camera matrices and actual Source RenderTriangle calls all returned successfully. Those counters do not prove pixels on screen.

## Progress

N4-A carries the existing lyric system's per-glyph local panel x/y/width/height/rotation/color/opacity and slot, plus distance/angle/yaw-follow settings, through immutable shared world-geometry snapshots. The Source callback rebuilds world-space quads from native main-scene camera data. No D3D9 texture pointer crosses this interface. Text animation, lyric timing, translation, metadata, colors and fade keep using the existing DangoMusic planner; GPU texture upload is NOT yet ported.

The experimental renderer currently paints plain colored bounding rectangles, not actual glyph strokes. An opaque/double-sided test is offered to isolate the visual failure. Source texture material and batching must be verified in a later experiment before native glyphs are deployable.

F7 cycle: OFF -> 64 units depth ON -> 250 units depth ON -> 64 units depth OFF -> native lyric bounds depth ON -> OFF. A 2D status HUD on the proven Present renderer displays active mode, main-scene callbacks, native matrix reads, submits, submitted glyph quads and material refusals. Test modes 1–3 do not require any music; mode 4 uses live world-follow data or a preview sentence.

Interpretation: HUD absent means the Present path or DLL state must be checked. HUD visible but NO-DEPTH 3D rectangle absent means geometry or color/RT execution remains unproven. Depth-on-only failure suggests Z/occlusion. Mode4 uses real lyric geometry but no Source glyph texture. Do not claim success before the user sees the output. Keep old A2V production unchanged until this is settled. No new D3D hooks or unknown material ABI.
