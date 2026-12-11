# Research-only LDGF F7 stage witness

This branch leaves the ordinary World Follow Lyrics feature intact.
With DANGO_LDGF_F7_RESEARCH=1 at compile time, the pre-existing verified
post-scene capture callback emits a 36-byte scalar packet to the LDB stream
at most 24 times, at least 45 valid post-scene serials apart.
It does so **only** when World Follow Lyrics or its preview is active,
on the original producer/render thread, after RT0/Depth COM identity and
full viewport/size/MSAA tests already passed. If the LDB research
extension is absent, ordinary lyrics continue normally.

The packet has no pointer, textures or GPU resource. No added hook,
shader, graph transition or depth copy. It is not authorization for
LDGF FSR3 or an engine-authenticated HUD boundary. The receiving LDGF
Host must independently check its bound DXVK surfaces, order and format.

Build: the dedicated workflow creates an isolated research-only x86
L4D2DangoMusic.dll, NOT a release ZIP. This file MUST NOT be put in
an ordinary VAC/multiplayer installation. Back up/replace only the
game's bin/neko/plugins/L4D2DangoMusic.dll for offline testing,
retain its normal config.json and turn on World Follow Lyrics.
Keep the companion LDGF research HostPluginsPhaseSurface DLL/INI
with [LDGF] F7StageProbe=1. Restore the original DangoMusic DLL when done.
