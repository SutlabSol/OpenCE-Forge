# Forge (`v2.15.5`, network protocol `0x4636`)

Multiplayer > **Forge** opens an in-game 3D map editor on any Xbox (`v5`),
Custom Edition (`v609`) or MCC (`v13`) multiplayer map. Players can build alone
or together over system link, internet play and dedicated servers, save maps as
`.txt` sidecar files in `custom_maps/`, and play those saved maps in any
standard gametype. Stock non-Forge matches keep the unchanged stock network
version and gameplay behavior.

## Controls

All Forge bindings can be customized in **Settings > Control Setup** (`forge_controls.ini`).

| Action | Keyboard / Mouse | Controller |
| --- | --- | --- |
| Toggle Play / Monitor mode | `F1` | D-Pad Up |
| Open Spawn Palette | `F2` | `X` (when not holding an object) |
| Map Options (Hold-to-Delete, Held Facing, Grab Range, Edit Permission, Canvas Mode) | `F3` | `X` (when not aiming at an object) |
| Object Properties | `X` | `X` (when holding or aiming at an object) |
| Toggle 3rd-Person Monitor view | `F4` | — |
| Quick Save / Save Map As | `F5` | Pause > Save Forge Map |
| Grab / Drop object | Left Mouse Button | `A` / `B` |
| Delete object (Hold `0.5s` when Hold-to-Delete is enabled) | `Delete` / `Backspace` | `Y` |
| Rotate held object | Hold `R` + Mouse | Hold Right Trigger + Right Stick |
| Toggle Precision Nudge Mode (while holding object; locks view rotation) | `N` | — (or via Object Properties) |
| Nudge Position / Rotation (`Hold R`) while in Precision Nudge | Arrow keys + `Q`/`E` | D-Pad + LB/RB |
| Cycle Precision Nudge Step / Axes (`World`/`Camera`) / Rot Step (`1°`/`5°`) | `H` or `Tab` / `V` / `B` | — |
| Cycle rotation snap (`Off`, `15°`, `45°`, `90°`) | `G` | D-Pad Left / Right |
| Snap held object to ground | `T` | Left Stick Click |
| Clone aimed object / Stamp-place copy while holding | `C` | D-Pad Right |
| Undo / Redo | `Ctrl+Z` / `Ctrl+Y` | — |
| Assign / toggle Weld Group (`1..16`) | `Ctrl+G` | Object Properties > Weld Group |
| Monitor vertical flight (Ascend / Descend) | `Space` / `Ctrl` | Right Bumper / Left Bumper |

## Physics & Editor Ergonomics

- **True `Phased` pass-through physics**: `Normal` objects simulate dynamically
  (and `forge_item_unbury()` lifts dropped weapons/equipment above solid scenery
  so they rest on platforms instead of clipping through); `Fixed` objects freeze
  in place with full collision; `Phased` objects freeze with collision bypassed
  for players, vehicles, projectiles and physics while remaining hoverable and
  grabbable by the Monitor beam (`_object_forge_phased_bit` /
  `_collision_test_forge_phased_objects_bit`).
- **Held Facing, Rapid Stamp & Grab Range**: Map Options (`F3`) configures
  whether held objects stay `World Locked` or `Follow Cam` during
  rotation/movement, as well as minimum/maximum grab distance bounds. Precision
  Nudge (`N`) locks object orientation against camera view panning, and pressing
  `C` while holding an object stamps a settled copy while keeping the held item
  in hand (copying/dropping vehicles spawns in place without forced camera turns and enforces a 1.0s cooldown between vehicle copies).

## Sidecar map files (`custom_maps/<name>.txt`)

Saving a map writes `custom_maps/<name>.txt` beside your existing maps without
altering any `.map` file on disk (`custom_maps/<name>.txt.tmp` -> rotating old
save to `<name>.txt.prev` -> atomic rename). Sidecar v2 adds:

- **Filename & input hardening**: `forge_validate_map_leaf()` rejects path
  separators, `..`, control characters and Windows reserved device names; all
  loaded coordinates (`|coord| <= 50000.0f`), finite angles, physics modes,
  respawn timers (`[0, 3600]`) and IDs are range-checked.
- **Integrity & automatic `.prev` rollback**: Sidecars emit `FormatVersion=2`
  and `Checksum=<8-hex-crc32>` over `[ForgeState]`. Legacy files without a
  checksum still load; corrupted primary files automatically fall back to
  `<name>.txt.prev` when valid.
- **Scenario-index tracking & Canvas Mode**:
  - `Base Map:` — the underlying `maps/<name>`, `custom_maps/<name>` or
    `mcc_maps/<folder>/<name>` cache file.
  - `ClearStockObjects=1` — Canvas Mode clears stock scenario objects cleanly
    pre-spawn (`forge_should_skip_scenario_object()`).
  - `DEFAULT_EDIT|` / `DEFAULT_INDEX|<idx>|<cat>|<block_idx>` /
    `DEFAULT_PROPS|` / `DEFAULT_GAMETYPE|` — moved, rotated, deleted or
    reconfigured stock scenario objects, matched by exact `(category,
    block_index)` when present with legacy proximity fallback.
  - `OBJECT|` / `OBJECT_PROPS|` / `OBJECT_GAMETYPE|` — Forge-placed objects,
    including physics mode (`Normal`, `Fixed`, `Phased`), respawn timer, team
    alignment, weld group and gametype filter bits.
  - `SPAWN|` and `NETGAME_FLAG|` — player starting locations, two-way
    teleporter pairs (`Reference ID 1..16`) and CTF/Oddball/King/Race markers.

Saved `.txt` maps appear under **Forge Maps** in the map list. Launching a saved
map from **Standard** multiplayer loads all placed objects, donor tags,
teleporters and objective markers while keeping Monitor flight and editor
hotkeys off.

## Multiplayer Co-op Sync & Permissions (`0x4636`)

- **Edit Permission (`All Players` / `Host Only`)**: Hosts and dedicated servers
  can toggle editing permissions in Map Options, Control Setup (`EDIT PERMISSION`),
  or via `sv_forge_perm [all|host]`.
- **Server validation & rate limiting**: Replicated movement/spawn/edit messages
  are guarded per client `machine_index` with token buckets (`!FM:`,
  `!FS:/!FD:/!FP:/!FXA:`) and cooldowns (`!FQ`, `!FW`), and dedicated `!FW`
  auto-saves are restricted to updating an already-loaded `.txt` sidecar.

## Retail Xbox tag cache & Tag Options

On first launch, Forge indexes stock object tags from the installed retail Xbox
(`v5`) maps in `maps/` into `OpenCE Forge/cached_tags/xbox_catalog.txt` and
`OpenCE Forge/credits.md` (`source_cache_id = 0`), and scans object tags
already present in the active map (`source_cache_id = 3`, shown as `[MAP]`).

- **Installed Tags** in **Tag Options** lists the stock Xbox donor tags by
  category and renders a live 3D software preview (`tag_preview.c`).
- **Reset Stock Tags** rebuilds `xbox_catalog.txt` and `credits.md` from `maps/`
  if retail map files change.
- **Local donor & map tag resolution**: players resolve stock donor tags locally
  from `maps/` and map-local `[MAP]` tags from the active level, while
  dedicated Forge distributed messages (`_distributed_message_forge_up` /
  `_distributed_message_forge_down`) synchronize spawns, movement and property
  edits.
- **Donor cache hardening & lifecycle**: donor header parsing uses actual
  `inst_off` (`0x24` / `0x28`), enforces `96 MiB` physical and `64 MiB` heap
  donor allocation caps, validates collision models and vehicle seat counts,
  tracks allocated `D3DBaseTexture`, vertex buffer and triangle buffer handles,
  and releases GPU/physical/heap resources cleanly on map unload.
- **Donor flyable aircraft**: Dynamically cloned Xbox donor Pelican and
  Covenant Dropship vehicles receive donor-only driving seat/physics setup
  (wider chase camera offset, tuned hover/climb lift, and anti-tunneling sweep)
  without altering any active/custom map tags.
- **Map tag safety checks**: loaded-map object tags are checked on load and
  before runtime resolution (`forge_validate_safe_object_tag`) to reject corrupt
  definitions, out-of-range bounding spheres or node counts, dangling tag
  references and malicious creation effects.
