# VRoid Avatar for Subnautica 2

Play Subnautica 2 (Steam) as your own VRoid Studio character.

**Download:** [`release/VRoidAvatar-1.0.0.zip`](release/VRoidAvatar-1.0.0.zip). Everything is included.
If you already use UE4SS 4.x, take the `mod-only` zip next to it instead.

1. Close the game. In Steam: right-click Subnautica 2 > Manage > Browse local files.
2. Drag everything in the zip into that folder and merge.
3. Start the game. Click **Add avatar...** in the window that opens and pick your `.vrm`. **F8** reopens the window.

The game's animations drive the avatar, which keeps its own proportions and is scaled to the character's height.
Every texture can be given one of 26 materials. Materials darken and gloss as they soak, thin sleeves and leg fabric go
sheer, and hair and cloth float under water and hang heavy when they come out.

> Tested against a simulated game built from the real game's reflection data, not yet in the live game.
> If something goes wrong the mod restores the normal character and writes `VRoidAvatar.log` in its folder.

## For developers

| Path | What it is |
| --- | --- |
| `src/core` | VRM 0.x/1.0 loader, retargeting, wetness, physics, texture baking (no engine code) |
| `src/win` | Engine bridge, settings window, background worker, DLL entry |
| `package` | Files that go into the zip as they are |
| `tests` | Core checks, software renderer, and a mock game that runs the finished DLL under Wine |

`build.sh` cross-compiles the DLL with mingw-w64, `package.sh <UE4SS v4.0.0 folder>` builds the zips.
`tests/core.cpp` takes any `.vrm`; `tests/run.sh` builds the mock and `tests/play.sh` plays a session.
