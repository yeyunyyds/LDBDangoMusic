# S1 — native scene proof, stage 1

Baseline fc928bcb9cb36a83d146c983d383def17da6858c; experimental branch only, never package as v1.2.0.

Static evidence from uploaded engine(5).dll SHA256 d451800729322f25bfc65d58a408edb4f4243a8ea8c26fabccbba4bc7ecc1db3 and client(6).dll SHA256 4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d:
- client RenderView function 0x1d6e00, GetClientMode call 0x1d7513, virtual slot 36 call 0x1d7523 return 0x1d7525, subsequent DrawViewModels call 0x1d7532 into 0x1d6980.
- ClientMode array 0x7b1b8c, two objects constructed at 0x7c3240 with stride 0x148, table 0x5bd504, slot 36 -> 0xc2f50 (ret 4). Verified constructor 0x273ea0. Refuse unknown tables or prior hook.
- engine VEngineRenderView013 factory 0x1158c0, object 0x428f6c, table 0x3778dc, slot 53 -> 0x1161a0 (ret 0x14, invokes ComputeViewMatrices 0xc32e0 and ComputeWorldToScreenMatrix 0xc2980).
- CViewSetup copied as 0xd0 bytes in DrawViewModels, engine reads width at 0x10, height 0x18; RenderView passes x,y,width,height in source order from offsets 0,8,0x10,0x18.

S1 only accepts a native matrix from the exact main callsite during the existing render scope, same thread/armed frame/epoch/full viewport/canonical RT+DS, and at least two successful actual depth-writing indexed draws matching native projection + 9-point NDC tolerances. Bounded eight candidates per pair. When native corroborated, draw with native matrix even if unrelated shader projections occur; reject overflow and contradictory/unproven data. Existing calibration remains otherwise unchanged, including sample cadence; conflicting frames deliberately keep sampling until proven. Native hook can be refused without preventing legacy path. No direct GPU drawing inside the client callback. No guarantee of depth history on mixed-depth passes; user visual checks remain required. No S2 or new public settings. Logs every five seconds while active for the experiment.
