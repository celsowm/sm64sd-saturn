# Stage engine plan: Bob-omb Battlefield first, every stage after

> Status: phases 0–6 complete (2026-11-20); phase 7 rollout in progress (4 of 8, 2026-12-13).
> Measurements come from the local USA ROM (`private/sm64ds_usa.nds`), its
> level overlays and the local decomp checkout at `.external/sm64ds-decomp`
> (`44250be91a`). The frame-time figures are probe-emulator figures, not
> hardware results.

## 1. Goal

Make adding a stage **a data change, not a code change**. The stage build now
includes Castle Grounds (`EXT.BIN`), Castle 1F (`C1F.BIN`), four outdoor
courses, and a generated Castle Basement (`CASTLEB1.BIN`). The shared runtime
has moved from `src/castle.c` to `engine/stage.c` and focused `runtime/`
modules, though stage-specific orchestration and generated data contracts
still need work. Castle Basement builds and packages with the shared multi-area
renderer; its door route has not yet been verified in the probe.

The target is:

- **One engine library.** It holds the player, camera, collision, stage
  rendering, sky, actors, HUD, stage flow and profiling.
- **One generated data package per stage.** The converter derives it from the
  DS level overlay, plus a small hand-written row per stage.
- **One actor registry, keyed by DS actor ID.** A stage links only the actor
  kinds it spawns.
- **One stage graph.** Every door, painting, pipe and course exit resolves to
  a target program and entrance through generated tables.

Bob-omb Battlefield (`bombhei_map`, course 1) is the first stage built on this
engine. Castle Grounds and 1F are rebuilt on it as well. After that, each
further stage costs its table row, its new actor kinds and a test route.

**There is no backwards compatibility.** Any file, macro, target, format,
handoff struct or tool interface can be renamed, rewritten or deleted.
What has to be kept is behavior: the existing stages must still play, look the
same and run at the same frame time. Section 4 defines the checks for that.

## 2. What the ROM contains

### 2.1 All stages, found automatically

Every one of the 48 `data/stage/<name>/<name>_all.bmd` + `.kcl` pairs was
matched to its level overlay by searching the overlays for the pair's
overlay-0 file IDs. The overlay holds the `LVL_Overlay` record
(`include/LVL_Overlay.h`). So the stage → overlay map can be generated rather
than hand-written.

| Stage | Overlay | Areas | Verts | Faces | KCL today | Notes |
|---|---:|---:|---:|---:|---|---|
| `main_castle` | 9 | 1 | 1,029 | 1,337 | OK (1,243) | Castle Grounds, done |
| `castle_1f` | 10 | 8 | 2,052 | 2,889 | OK (1,462) | Castle 1F, done |
| `main_garden` | 11 | 1 | 607 | 631 | padding | Courtyard |
| `castle_b1` | 12 | 5 | 1,228 | 1,534 | padding | Basement |
| `castle_2f` | 13 | 7 | 2,546 | 3,312 | padding | 2F / 3F |
| **`bombhei_map`** | **14** | **1** | **766** | **1,137** | **degenerate** | **Bob-omb Battlefield** |
| `battan_king_map` | 15 | 1 | 854 | 1,020 | padding | Whomp's Fortress |
| `kaizoku_irie` | 16 | 1 | 471 | 784 | padding | Jolly Roger Bay |
| `kaizoku_ship` | 17 | 1 | 266 | 314 | padding | JRB ship interior |
| `snow_mt` | 18 | 1 | 1,119 | 1,350 | padding | Cool, Cool Mountain |
| `snow_slider` | 19 | 1 | 752 | 1,217 | padding | CCM slide |
| `teresa_house` | 20 | 7 | 1,961 | 2,721 | OK (1,566) | Big Boo's Haunt |
| `cave` | 21 | 8 | 2,746 | 3,656 | padding | Hazy Maze Cave |
| `fire_land` | 22 | 1 | 574 | 832 | padding | Lethal Lava Land |
| `fire_mt` | 23 | 1 | 666 | 1,039 | padding | LLL volcano |
| `desert_land` | 24 | 1 | 689 | 990 | OK (966) | Shifting Sand Land |
| `desert_py` | 25 | 2 | 1,130 | 1,494 | padding | SSL pyramid |
| `water_land` | 26 | 2 | 739 | 1,135 | OK (729) | Dire, Dire Docks |
| `snow_land` | 27 | 1 | 682 | 1,093 | OK (838) | Snowman's Land |
| `snow_kama` | 28 | 1 | 165 | 237 | OK (252) | SL igloo |
| `water_city` | 29 | 2 | 1,019 | 1,530 | OK (1,400) | Wet-Dry World |
| `high_mt` | 30 | 1 | 983 | 1,478 | degenerate | Tall, Tall Mountain |
| `high_slider` | 31 | 1 | 1,047 | 1,585 | OK (1,566) | TTM slide |
| `tibi_deka_d` | 32 | 1 | 520 | 783 | OK (792) | Tiny-Huge Island (huge) |
| `tibi_deka_t` | 33 | 1 | 532 | 800 | OK (609) | Tiny-Huge Island (tiny) |
| `tibi_deka_in` | 34 | 1 | 267 | 383 | OK (237) | THI interior |
| `clock_tower` | 35 | 1 | 1,132 | 1,401 | OK (1,102) | Tick Tock Clock |
| `rainbow_cruise` | 36 | 1 | 1,635 | 2,304 | OK (1,774) | Rainbow Ride |
| `suisou` | 38 | 1 | 265 | 334 | OK (102) | Secret Aquarium |
| `habatake` | 39 | 1 | 417 | 582 | OK (346) | Wing cap tower |
| `horisoko` | 40 | 1 | 518 | 762 | OK (607) | Vanish cap (to confirm) |
| `metal_switch` | 41 | 1 | 529 | 854 | OK (649) | Metal cap |
| `rainbow_mario` | 42 | 1 | 1,141 | 1,986 | OK (1,360) | Over the Rainbows (to confirm) |
| `koopa1_map` / `_boss` | 43 / 44 | 1 | 616 / 49 | 966 / 88 | OK | Bowser in the Dark World + arena |
| `koopa2_map` / `_boss` | 45 / 46 | 1 | 899 / 105 | 1,413 / 116 | padding / OK | Bowser in the Fire Sea + arena |
| `koopa3_map` / `_boss` | 47 / 48 | 1 | 1,006 / 60 | 1,578 / 76 | OK | Bowser in the Sky + arena |
| `ex_m_map`, `ex_l_map`, `ex_w_map` | 52, 54, 56 | 1, 5, 1 | 622–885 | 845–1,237 | mixed | Character secret stages (to confirm) |
| `ex_mario`, `ex_luigi`, `ex_wario` | 53, 55, 57 | 1 | 272–571 | 503–643 | OK | Character cap rooms (to confirm) |
| `playroom` | 58 | 3 | 1,247 | 1,366 | degenerate | To identify |
| `test_map`, `test_map_b` | 8, 49 | 1 | — | — | padding | Developer test maps, skip |

The names in the Notes column are working labels. Phase 1 replaces them with
the decomp's own stage/course table.

What this means for the design:

- **Collision is a shared blocker.** 22 KCL files fail the decoder's range
  check (marked "padding") and 3 fail on degenerate prisms. The range
  failures have one cause: the normal table's length is not a multiple of 6
  bytes, because the prism table after it is 4-byte aligned. That is 2 bytes
  of alignment padding, not corrupt data.
- **Multiple areas are normal.** 11 stages have more than one area, and the
  area count always equals the model's bone count. The 1F room and portal
  code has to become the general area system, not a 1F special case.
- **The meshes all fit the current budget.** The largest are `cave` (3,656
  faces) and `castle_2f` (3,312). Castle 1F (2,889 faces) already runs with
  room culling, so no stage needs a new renderer, only per-stage tuning.
- **Some courses are two stages.** JRB + ship, CCM + slide, LLL + volcano,
  SSL + pyramid, SL + igloo, THI's three stages, TTM + slide, and each Bowser
  map + its arena. The stage graph has to handle in-course transitions, not
  only castle ↔ course.

### 2.2 BoB level data (overlay 14)

- The `LVL_Overlay` record sits at overlay offset `0x228c + 8`. Its model and
  KCL file IDs are `0x05FD` and `0x05FB`.
- **Level-wide object table** (area −1), by sub-table category (low 5 bits):

  | Category | Count |
  |---:|---:|
  | 1 (entrances) | 4 |
  | 2 (path nodes) | 49 |
  | 3 (paths) | 4 |
  | 4 (views) | 4 |
  | 6, 7 | 4 + 4 |
  | 8, 11, 14 | 1 each |

- **Area 0:**
  - One always-present standard list with 89 objects.
  - Several more standard lists, each filtered by star (the top 3 bits of
    the sub-table byte; `LoadObjects` loads a list when the filter is 0 or
    equals the selected star).
  - A simple-object list (category 5) after each standard list.
- **Object IDs used:**
  - Always-present list: 7, 13, 15, 19, 23, 29, 30, 36, 43, 45, 49, 50,
    76 (signpost), 79, 173, 187, 188 and 304.
  - Star lists add 10, 20, 21, 48, 51, 52, 56, 254, 281, 282, 315 and 316.
- **Actor names are not resolved yet.** The object ID indexes
  `sObjToActorIdTable` (decomp `ov002:0x0210cbf4`, see
  `symbols/actor_renames.tsv`). The actor ID indexes
  `symbols/actor_debug_names.tsv` (391 names). The table was not found by
  scanning the ARM9 binary. It lives in overlay 2, and the decomp's address
  may be for another region.

### 2.3 Decomp sources for BoB's actors

| Actor | Decomp file |
|---|---|
| Bob-omb | `src/game/actors/d_a_bmb.cpp`, `include/daBmb_c.h` |
| Pink Bob-omb | `src/game/actors/d_a_red_bombhei.cpp` |
| King Bob-omb | `src/game/actors/d_a_bombking.cpp` |
| Chain Chomp, its gate | `src/game/actors/d_a_wanwan.cpp`, `d_a_obj_wanwan_shutter.cpp` |
| Cannon, cannon lid | `src/game/actors/d_a_cnn.cpp`, `d_a_obj_cannon_shutter.cpp` |
| Water bomb | `src/game/actors/d_a_wbm.cpp` |
| ? block | `src/game/actors/d_a_obj_hatena_block.cpp` |
| Painting (castle side) | `src/game/actors/d_a_pic_gate_methods.cpp`, `include/daPicGate_c.h` |

`notes/actor-naming.md` points to the N64 decomp behaviors (`bobomb.inc.c`,
`chain_chomp.inc.c`, `king_bobomb.inc.c`, …) as a second reading of the same
logic.

## 3. Architecture

### 3.1 Layers

```
tools/                        host, Python
  stage_table.py              one row per stage (hand-written, small)
  prepare_stage.py            ROM -> private/stages/<name>/ (generated C + report)
  prepare_actor.py            ROM -> private/actors/<kind>/  (models, clips, textures)
  sm64ds_pipeline/level.py    generic LVL_Overlay reader (all categories)
  sm64ds_pipeline/kcl.py      fixed decoder
  sm64ds_pipeline/stage_graph.py   exits/doors/paintings -> warp tables

engine/                       SH-2, C, built once as a static library
  frame.c        main loop, fixed 60 Hz simulation, draw pacing
  player/        movement + action table (one file per action group)
  camera.c
  collision.c    KCL queries, CLPS surface types
  stage_render.c chunks, areas/portals, support ordering, painter passes
  sky.c          VDP2 panorama
  actor.c        pool, spawn, culling, touch dispatch
  hud.c
  flow.c         disc remount and sat_exec handoff
  profile.c

actors/                       SH-2, C, one module per actor kind
  coin.c star.c hatena_block.c signpost.c door.c painting.c
  bmb.c bombking.c wanwan.c cnn.c wbm.c ...

stages/<name>/                generated, private (never committed)
  stage_data.c/.h             the descriptor + all stage data
  actor_kinds.c               the registry subset this stage links
```

Each stage program is linked from three parts: `engine` + `stages/<name>` +
the actor modules listed in its `actor_kinds.c`. Each program becomes one
`.BIN` on the disc. The intro stays its own program (`0.BIN`).

### 3.2 The stage descriptor

All per-stage differences that are now macros become fields of one constant
struct. Feature switches become nullable pointers or counts, so the engine
has no `#if` for stage features.

```c
typedef struct {
    uint8_t stage_id;              /* index in the generated stage table */
    const char *name;              /* "BOB" */
    const stage_geometry_t *geometry;   /* chunks, areas, portals, supports */
    const stage_collision_t *collision; /* KCL grid + prisms + CLPS table */
    const stage_sky_t *sky;        /* NULL for indoor stages */
    const stage_area_t *areas;     /* area_count >= 1; bones == areas */
    uint8_t area_count;
    const stage_entrance_t *entrances;  uint8_t entrance_count;
    const stage_warp_t *warps;          uint8_t warp_count;
    const stage_object_t *objects;      uint16_t object_count; /* star-filtered at spawn */
    const stage_path_t *paths;          uint8_t path_count;
    const stage_view_t *views;          uint8_t view_count;
    const stage_tuning_t *tuning;  /* camera, cull distances, render pass limits */
    uint8_t music_id, course_id;
} stage_desc_t;
```

Compile-time switches stay only for real build variants (release vs.
diagnostics), and those live in the engine, not in stage data.

### 3.3 The stage table (hand-written part)

`tools/stage_table.py` holds what the ROM cannot tell us. Everything else
comes from the overlay. One row per stage:

```python
Stage(name='bombhei_map', bin='BOB', course=1, profile='outdoor',
      convert=dict(max_edge=48, chunk_size=128, max_tile_size=48,
                   texture_samples=4, texture_budget=245760),
      tuning=dict(camera='outdoor', far_cull=None),
      ds_level_id=None)   # filled from the decomp level table in phase 1
```

- `bin` is the disc file name: up to 8 characters, ISO 9660 level 1.
- `profile` picks converter defaults:
  - `outdoor`: chunks + sky.
  - `indoor`: areas + portals, no sky.
  - `arena`: small, no chunking.
- **Rows are checked.** A build step converts every row and fails if a stage
  goes over its budget or uses a feature the engine lacks. It writes
  `private/stages/report.json` with one line per stage: faces, texture bytes,
  KCL prisms, actor kinds used, kinds still unimplemented, and estimated
  VRAM/WRAM.

### 3.4 Stage graph (warps)

Every transition is generated data:

- **Course exits** (`ExitEntry`, 14 bytes) and **teleports** come from the
  overlay. The target level ID in their parameters maps to a stage through
  the decomp's level table.
- **Doors** (`DoorEntry`) and **paintings** (castle standard objects 42 and
  275, course index in the parameter) become warp volumes. Each painting's
  course index maps to a course row in the stage table.
- **Entrances** (category 1) give the spawn position and yaw for each
  incoming warp.
- **Exit course from the pause menu** and **death** return to a per-course
  castle entrance taken from the stage table. On the DS that is the spot in
  front of the course's painting.

`stage_graph.py` checks the whole graph: every warp target exists, every
target entrance exists, and every course can be reached from the castle.
Targets that are not converted yet are reported. At runtime they show a "not
ported" message instead of warping.

Runtime warp record:

```c
typedef struct {
    sat_fx16_t min[3], max[3];   /* world-space trigger box */
    uint8_t kind;                /* door, painting, pipe, exit, teleport, area */
    uint8_t target_stage;        /* stage table index -> BIN name */
    uint8_t target_entrance;
    uint8_t flags;               /* needs airborne, needs star count, ... */
    uint16_t required_stars;     /* star doors */
} stage_warp_t;
```

Changing area inside one program (teleports, multi-area stages) uses the same
record with `target_stage` equal to the current stage. That needs no
`sat_exec`.

### 3.5 Handoff and save state

Keep the shared warp payload in `runtime/stage/transfer.h`, passed through
`sat_exec`. It must stay under `SAT_EXEC_ARG_MAX` (64 bytes):

```c
typedef struct {
    uint32_t magic, version;
    uint8_t target_entrance, star, from_stage, flags;
    sm64ds_save_t save;          /* stars per course (bit per star), keys, caps, lives, coins */
} stage_handoff_t;
```

The save block starts out living only in the handoff. Backup RAM is a later
step that adds nothing new to this struct.

### 3.6 Actors

- **Registry.** Actor kinds are indexed by **DS actor ID** (0–390). A kind has:

  ```c
  typedef struct {
      uint16_t actor_id;
      uint16_t state_size;           /* per-instance bytes from the pool */
      void (*init)(actor_t *, const stage_object_t *);
      void (*update)(actor_t *);
      void (*submit)(actor_t *, scene_t *);
      void (*on_touch)(actor_t *, player_t *);
      const actor_assets_t *assets;  /* models, clips, textures, palette */
      sat_fx16_t update_range, draw_range;
  } actor_kind_t;
  ```

  This follows the decomp's `InitResources` / `Behavior` / `Render` split, so
  a port reads side by side with the decomp file.

- **Per-stage linking.** `prepare_stage.py` resolves each object to an actor
  ID through `sObjToActorIdTable` and emits `actor_kinds.c` with only the
  kinds that stage uses and that have a module. Code and assets for other
  kinds are not linked, which is how WRAM stays bounded as the actor count
  grows. Unsupported kinds are counted in the report and on the debug HUD.
- **Assets once per kind.** `prepare_actor.py` converts a kind's models,
  BCA clips and textures into `private/actors/<kind>/`. Every stage that uses
  the kind links the same files.
- **Shared kinds.** Coins, stars, ? blocks, signposts, doors, paintings, 1-ups,
  boxes and so on are used everywhere and are ported first.
- **Palette banks.** Banks are given out per stage by the converter from the
  kinds that stage uses, not fixed by hand per actor.

### 3.7 Player

- One player module. Actions are a table (`player_action_t`: enter, update,
  exit, animation), ported from the decomp's `daPly_c` state functions.
- Courses add actions as their stars need them: grab/throw for BoB,
  swimming for JRB/DDD, sliding for the slides, caps later. The table makes
  each one an additive change.
- The current custom walk/run/jump movement is replaced by the ported
  actions as they land.

### 3.8 Collision and surfaces

- `collision.c` holds the KCL grid query code moved out of `castle.c`.
- CLPS (surface behavior) becomes a per-stage table of surface types:
  slippery, very slippery, water, death plane, lava, quicksand, hard
  ground, … Only the slippery mask exists today
  (`extract_clps_slippery_mask`). The engine handles types as players and
  stages need them. Unhandled types fall back to normal ground and are listed
  in the report.

## 4. Behavior checks for the refactor

There is no compatibility to keep, but there is behavior to keep. Before the
refactor starts, record a baseline:

1. **Routes:** `tests/castle_route.pad`, `castle_orbit.pad` and
   `castle_camera_wall.pad`, plus a new 1F route through every room. For each
   route, store the end position of Mario, the jump/landing/reset counts and
   the panic flag from the RAM dump (`tools/check_castle_capture.py`).
2. **Images:** fixed-camera captures at the spawn and in each 1F room
   (`tools/capture_castle_comparisons.py`).
3. **Frame time:** `tools/profile_castle_frames.py` on the controls and orbit
   routes (currently about 53.0 and 49.1 ms per draw).

After every refactor step, all three must match:

- **Routes:** identical end state.
- **Images:** pixel difference within the current tolerance.
- **Frame time:** within ±2% of the baseline.

The host test suite is rewritten along with the code where it tests old
interfaces.

## 5. Phases

### Phase 0: baseline

- Record the baseline in section 4. Store it under `private/baseline-engine/`.
- Write the 1F all-rooms route.

**Done when:** the baseline can be regenerated with one command.

### Phase 1: tools for all stages

**1.1 KCL decoder** (`tools/sm64ds_pipeline/kcl.py`)

- Allow alignment padding after the normal table: use `(start - n) // 6`
  normals, and accept up to 3 trailing bytes.
- Degenerate prisms: find how the DS query code treats them
  (`notes/collision-system.md`, the KCL query classes). Then drop them, or
  keep them as edge-only records, and count them in the report instead of
  failing. Dump where they are and what attribute they have, and check none
  are walkable floors.
- Fixture tests: one padded normal table and one degenerate prism.
- **Gate:** all 48 KCL files decode.

**1.2 Generic level reader** (`sm64ds_pipeline/level.py`)

- `read_level(fs, overlay_id) -> Level`. It covers every category in
  `include/LVL_Overlay.h`: entrance, exit, door, teleport source, standard,
  simple, path node, path and view records. Unknown categories are kept as
  raw bytes with their category number.
- Each list keeps its area and star filter.
- Locate the record by its (model, KCL) file-ID pair from the handle table,
  as in section 2.1.
- `extract_castle_props`, `extract_castle_1f_objects` and their constants
  are deleted. The castle stages use the generic reader.

**1.3 Names**

- Extract `sObjToActorIdTable` from overlay 2. Find it by content: object 42
  must map to `PICTURE_GATE` (actor 307), and object 80 to the Toad actor.
- Extract the decomp's level table (level ID → stage, course) the same way,
  for the stage graph.
- Both go into the stage report. A test checks that the castle object IDs
  used today (41, 42, 76, 80, 275) resolve as expected.

**1.4 Stage table and the all-stages report**

- Write `tools/stage_table.py` with rows for every stage in section 2.1.
  Rows for stages not yet playable are marked `enabled=False`. They are still
  converted for the report.
- `prepare_stage.py --all --report` converts every row and writes
  `private/stages/report.json`.
- Sky: find each outdoor stage's skybox ID (`dScStage_c::LoadSkybox` /
  `GetSkyboxID`, `notes/scene-provenance.md`). Then bake its panorama with
  `emit_sky_panorama`.

**Done when:** all 48 stages convert, and the report names every object's
actor.

### Phase 2: engine refactor

Done in steps. Each step builds, boots and passes the section 4 checks.

1. **Build system.**
   - Add a CMake function: `sm64ds_add_stage(NAME bob BIN BOB DATA_DIR …)`.
     It links the engine, the stage data and the stage's actor modules, then
     stages `<BIN>.BIN` onto the disc.
   - The unified disc's file list comes from the enabled stage-table rows.
   - `build-castle.sh` becomes `build.sh`. It calls
     `prepare_stage.py` for the enabled rows, `prepare_intro.py` and the CMake
     build.
   - Old targets and names are deleted: `sm64ds_castle`, `sm64ds_castle_1f`,
     `_castle_vdp2_sky`, `SM64DS_CASTLE_1F_DIR`, `SM64DS_GENERATED_DIR`.
2. **Split `src/castle.c`** into the `engine/` modules in section 3.1.
   Simply moving code comes first. Behavior changes come in later steps.
3. **Replace stage macros with the descriptor.**
   - Every `CASTLE_*` switch becomes a descriptor field, generated by
     `prepare_stage.py`: `CASTLE_STAGE_ID`, `CASTLE_WARP_*` and the remaining
     stage capabilities. Sky availability now comes from `stage_desc`; the
     old preview renderer is still pending deletion. Room visibility comes from the
     optional `rooms` descriptor field; `STAGE_ROOM_CAP` only sizes generated
     storage. Chunk and remaining stage switches still need migration.
   - The generated stage-specific headers are replaced by one
     `stage_data.h` schema.
4. **General areas.** The 1F room and portal code becomes the area system for
   any stage with `area_count > 1`.
5. **Warps from the stage graph.** Replace the single warp box with
   `stage_warp_t` tables and pass a `stage_handoff_t` through `sat_exec`.
6. **Actors.** Signposts, Toads, level-exit door meshes and placed stage pipes
   now come from the generic `TATEFUDA`, `KINOPIO`, `LEVEL_DOOR` and `DOKAN`
   actor kinds; bomb trees still use generated static-prop data. Move paintings
   into actor modules spawned from the generic object list. Keep internal
   pass-through door records as stage navigation data; the intro cutscene pipe
   remains part of its cutscene.
7. **Delete what is no longer used:**
   - The old VDP1 stage skybox path and `CASTLE_HAS_SKYBOX`; the standalone
     viewer keeps its optional preview asset.
   - The experiment switches `SM64DS_EXP_NO_SKY` and `SM64DS_EXP_FAR_CULL` (removed; generated sky availability controls submission and far culling reads the stage descriptor).
   - The combined handoff header, split into `stage/transfer.h`,
     `stage/descriptor.h` and `ui/loading.h`.
   - The castle-specific extractors.
   - Any `runtime/` module that is now folded into `engine/`
     (`sm64ds_background`, `sm64ds_painter`, `sm64ds_play`, `sm64ds_pose`).
   - `src/viewer.c` and `src/sprite_fixture.c`, if they have no remaining use.
8. **Diagnostics.** Visual diagnostic dispatch now lives in
   `runtime/render/diagnostics.c`; support, pair, geometric and far-depth
   strategies have dedicated modules under `runtime/render/diagnostics/`,
   outside `engine/stage.c`, and release builds link no diagnostic algorithms.
   The remaining `SM64DS_VISUAL_DIAGNOSTICS` /
   `SM64DS_DIAG_*` switches still control diagnostic builds and diagnostic-only
   engine setup; a separate diagnostics target and runtime debug menu remain.

**Done when:** Castle Grounds and 1F run on the engine and pass section 4.
`src/castle.c` no longer exists. Nothing in `engine/` mentions a specific
stage.

### Phase 3: Bob-omb Battlefield, static

- Enable the `bombhei_map` row (`BOB.BIN`, `outdoor` profile, Castle Grounds
  converter settings).
- Add a direct-boot disc option, `build.sh --direct bob`, which puts BoB at
  `0.BIN`. It works for any stage.
- Spawn at entrance 0.
- Handle the surface types BoB's CLPS table uses, at least death planes
  (reset to the spawn) and slippery slopes.
- Record `tests/bob_route.pad` (spawn → Chain Chomp → foot of the hill) and
  `tests/bob_orbit.pad`. Profile them and take DS comparison captures.

**Done when:**

- Mario can walk the whole course without falling through or getting stuck.
- Probe frame time is ≤ 55 ms per draw on both routes.
- At least 32 KB of High WRAM is still free.
- No BoB-specific code was added to `engine/`.

### Phase 4: castle ↔ course through the stage graph

- Generated painting warps take Mario from 1F into `BOB.BIN`, star 1. Star
  select is skipped for now.
- Pause → Exit course and death return Mario to the castle entrance for BoB.
- Stages that are not enabled show "not ported" at their painting or door.
- Route: 1F → BoB painting → BoB → exit → 1F in front of the painting.

**Done when:** the route passes, and the graph check reports no broken links
among the enabled stages.

The extracted `runtime/stage/flow.c` handoff also passes the focused
`tests/stage_warp_roundtrip.pad` probe: Castle Grounds → Castle 1F → Castle
Grounds. The final capture returns to the exterior spawn grounded with no
panic and no skipped faces. Separate 900-field probes also stop after the
Castle 1F load and after a 1F-to-exterior return: the former reports 115 1F
frames, the latter 100 exterior frames at entrance 1 (`z=-18`, yaw 180); both
are grounded with no panic or skipped faces. This isolates `sat_exec` handoff
behavior; the complete direct-injection painting-to-menu route now passes.
`tests/castle_1f_painting.pad` reaches `BOB.BIN` from Castle 1F; the 24,000-
field capture has 885 BoB frames, grounded, with no panic or skipped faces.
`tests/castle_1f_bob_roundtrip.pad` repeats that route and presses Start, Up,
and A in BoB. Captures show Exit Course selected at field 23,540 and `C1F.BIN`
loading at field 23,575. The 28,000-field capture returns through the Castle
disc to the generated BoB entrance in 1F (`x=-296.4`, `y=19.2`, `z=-28.8`,
yaw 90), grounded with no panic or skipped faces. One reset occurs during the approach;
Mario is alive with full health after the return. This route starts from a
direct 1F injection (`--bin build/castle/sm64ds_castle_1f.app.bin`) against
the full `build/castle/disc/sm64ds_castle.cue`; injecting the Castle Grounds
binary leaves the route in the exterior and does not test this path. The latest
post-refactor capture reports 1,662 1F frames, grounded, alive at full health,
paused=0, no panic and zero skipped faces. It does not cover intro/exterior
navigation.
The current `tests/guided_route.pad` is not a valid proof of that route: its
field-2856 capture is still on the lobby stairs, and its 4512-field run ends
in JRB; the approach and route checkpoints need correction.

### Phase 5: actor framework, shared kinds, player actions — **Done (2026-11-20)**

- `engine/actor.c`:
  - A pool sized from the stage report.
  - Star-filtered spawning.
  - Update and draw ranges.
  - Touch dispatch against Mario's cylinder.
  - A shared animation pose for identical actors that are on the same frame.
- **Shared kinds:** coin (yellow, red, blue), Power Star, ? block, signpost
  (text box), door, 1-up.
- **Player actions:** punch/kick, grab/hold/throw, damage/knockback/health,
  death/respawn, star collect. Port them from `daPly_c` into the action
  table.
- **HUD:** coins, health, stars.

**Done when:** every shared kind and action works in Castle Grounds and BoB.
The frame-time budget holds with BoB's always-present objects spawned.

**Done.** Actor pool is per kind (generated `sm64ds_actor_kind_t` with its own
buffer set), star-filtered at spawn, update-culled at 200 units and
draw-culled in `sm64ds_actor_kind_submit`. Touch dispatch is the shared
`sm64ds_actor_hit_t` (count, push, damage, coins, stars, bounce,
boss_defeated). Shared kinds: coin (yellow/red, 50-per-heart), Power Star
(`star_bit`), ? block, signpost, door, 1-up placements, Bob-omb, pink
Bob-omb, Goomba, Chain Chomp, iron ball, King Bob-omb. Player actions:
walk/run/jump (prototype), grab/hold/throw (boss), damage/knockback/health,
death/respawn, star collect. HUD: coins, health, stars, boss HP while it is
engaged. BoB's always-present objects spawn at 31.3 ms/draw (controls
route), inside the 55 ms static budget.

### Phase 6: BoB star 1 — **Done (2026-11-20)**

Port these kinds from the decomp, in this order:

1. **Bob-omb** (`d_a_bmb.cpp`): walk, notice Mario, chase, fuse, explode,
   respawn.
2. **Chain Chomp + post + gate** (`d_a_wanwan.cpp`,
   `d_a_obj_wanwan_shutter.cpp`). The chain is drawn as sprites.
3. **Moving obstacles on the climb**, as the object report shows them (for
   example the rolling iron balls).
4. **King Bob-omb** (`d_a_bombking.cpp`): grab and throw Mario, be grabbed
   from behind, three hits, defeat, star spawn.

Then the mission flow: star appears → collect → set the save bit → exit to
the castle.

**Done when:** a route defeats King Bob-omb and collects star 1. Probe frame
time is ≤ 66 ms per draw on the climb and summit routes. No WRAM overflow.

**In progress (2026-11-20).** Kinds 1, 2, 3 and 4 exist as posed actors with
behavior: Bob-omb/pink Bob-omb/Goomba chase and explode; Chain Chomp
(`WANWAN`, behavior 5) lunges at Mario and hurts on contact, drawn from the
bomb body with a procedural chain from post to head; iron balls
(`IRONBALL`, behavior 6) roll toward Mario; King Bob-omb stomps (3 HP),
stuns, and unlocks the star. Coins (yellow/red/secret) spin, are collected on
an 8-unit box and count toward the 50-per-heart rule; secret coins grant five. Grab/hold/throw on the
boss: A grabs a stunned/idle boss in reach, X throws it along Mario's facing
with an arc; a throw counts one hit, so three throws beat him, and a stomp
also works. On defeat the star spawns at the boss's death spot (`star_bit`),
is collected on touch, sets the save bit and appears in the warp arg.

Player damage is a real health model (`health`/`max_health` 8, 45-step hurt
i-frames, clamped healing, 50 coins heal 1, a 90-step down timer and respawn
at the stage spawn with the view reset). The HUD shows `HP:n/8` while hurt
and `$:n` once coins are held, and flashes the screen red during i-frames.
WRAM gate after each stage link: BoB 47 KB High / 124 KB Low free. Speeds,
ranges, fuse, blast, health and stun values are estimates, not decomp values.
The Bob-omb colour issue is unresolved.

**Bob-omb ported 1:1 (2026-12-11).** The regular Bob-omb (`BOMBHEI`, behavior 7,
`runtime/actors/behaviors/bombhei.c`) now follows the decomp's `daBmb_c`
(`d_a_bmb.cpp`) instead of the estimated chaser: the walk/turn/hop/carried/
thrown/dormant state machine, the param variants (5 steers home, 1 stands
still), notice within 400 DS units and a 45 degree front cone, a 150-frame
fuse lit at notice, the four-frame swell, damage 2 from the blast, a home
reset with a wake-up once Mario is 2,000 DS units away, grab and throw.
Distances are DS units x 0.064; speeds and accelerations use the player
port's 3/4 and 3/8 factors, frame counts double, and angle steps carry the
1.46 factor that keeps the DS turning radius. `tests/host_bombhei.c` (run by
`tests/test_play.py`) checks it on a flat floor. Since ported: the
first-blast coin (spawn slots), water-surface detonation (walking and
carried: Behavior's check covers mState 3 too, so a carried bomb over
water goes off in Mario's hands), and stomp/punch reactions (stomp
bounces + detonates, punch detonates in the facing arc; the player
gained a grounded-punch swing). Still open: the walk animation, and
mega/invincible-char kill variants — deferred with the item systems:
the port has no mega/star state, no cap or mushroom actors are baked,
and Mario is the only character, so there is no mega touch to kill
with (the shared detonate path itself is host-tested via stomp/punch;
Goomba cap/Yoshi branches are likewise deferred in `kuribo.c`, the
port having no enemy caps or Yoshi). Pink Bob-omb, Goomba, Chain Chomp and the iron balls
still use estimated values.

**Chain Chomp, iron ball and King Bob-omb ported (2026-12-15).** The Chain
Chomp (`WANWAN`, `runtime/actors/behaviors/wanwan.c`) now follows
`daWanwan_c`: WAIT/WALK hop cycle at the slack extension, the aimed ATTACK
lunge at full extension, RestrictToChain every step, front-90° contact
damage 3, and BOMB_DAMAGE from Bob-omb blasts (the port publishes
`hit.blast_*`). The escape-demo cutscene and giant-damage entry wait on
the stump/fence bake and player attack flags. The stump and fence are now baked (PILE kind with the
chomp's stump appended from the WANWAN placements, WANWAN_SHUTTER), the
player gained an airborne shoulder-press ground pound, and three pounds
sink the stump into the escape demo (fence breaks at the phase break).
The iron ball
(`IRONBALL`, `runtime/actors/behaviors/ironball.c`) follows `daIbl_c`
kind physics: slope acceleration by floor-normal multiples, flat/path
speed caps, slope-follow vertical speed, roll-off touchdown bounce and
contact damage 2. Level path tables (categories 2/3) are now baked into
the kind (`path_defs`/`path_nodes`, trimmed to referenced paths), kind 0
placements are true hidden dispensers spawning kind 2/4 balls into
runtime slots that follow AdvancePath node headings and wrap to
roll-off; spawned balls release their slot when broken, directly placed
balls stay destroyed. Spawn constants are the sublevel 6 row (BoB).
King Bob-omb (`BOMBKING`, `runtime/actors/behaviors/boss.c`) follows
`daBombking_c`'s state machine: inactive/intro/activate gating,
turn-limited chase with arena exit to walk-home and wall/airborne falls
to the return-home leap, THROW_BOMB (spawns lit Bob-ombs into BOMBHEI
slots, holds and launches them at the player, cooldown 0x64 frames),
front-contact grab -> carry -> throw of the player (new grabbed/thrown
player states driven through the hit struct), player grab from behind
into held/thrown with health lost on landing, damaged/get-up, hill
bounce, explosion knockback (health lost on entry, detonates spawned
bombs) and defeat after the third landing. The intro/home/defeat talks
show the extracted DS lines (0x96/0x94/0x9a, Mario/star-1) paged by A
or a page timer; see the dialogue update below.
`tests/host_enemies2.c` (run by `tests/test_play.py`)
checks chain restraint and lunge, slope rolling and spawner respawn,
boss activation, front grab/carry/throw launch and behind-grab landing
damage, pile sinking, the pound landing latch and the escape sequence.
BoB's High WRAM gate is 18432 B for the bob/bob_boss targets (trimmed
for the dialogue text table): measured Master stack watermark is
3552 B (2026-12-15, buddy-talk and boss pads with dialogue, lowest
written byte in the free region), so the gate still leaves the 16 KiB
linker reserve plus 2 KiB (>4.6x measured stack usage).

**Goomba and Bob-omb Buddy ported (2026-12-15).** The Goomba (`KURIBO`,
behavior 8, `runtime/actors/behaviors/kuribo.c`) now follows the decomp's
`daKrb_c` capless branch instead of the estimated chaser: STATE_WALK
wander/chase (heading-hold 25 frames, wander reroll 100 frames, chase hop
then run at the per-type table speeds), STATE_JUMP, STATE_ATTACKED_MARIO,
the 500-unit chase radius shrinking while stuck, the stuck/unstick checks,
the 50-unit ledge reach, far-player home deactivation at 1,500 units, and
the contact rules (stomp kills and bounces; a side touch in STATE_WALK
hurts for the per-type table damage — NORMAL 1 — and hops away). The
per-type tables (walk/run/jump/vertical accel/cylinder height/damage) were
extracted by content from overlay 84; the decomp's ov084 addresses are from
another ROM revision. Only NORMAL (actor 200) placements are baked in any
enabled stage, so the type index is fixed at NORMAL with the full tables in
code. Not ported: enemy caps and the flee paths, Yoshi eat/egg, tumble,
pause, king minions, silver-star rewards, water-surface death, and the DS
death-animation length (the 300-step respawn cadence is retained). The
Bob-omb Buddy (`RED_BOMBHEI`, behavior 9,
`runtime/actors/behaviors/red_bombhei.c`) is no longer an exploding chaser:
it stands still and turns to face a player within 300 units, per
`daRedBombhei_c` idle. Its talk state and the cannon-opening cutscene wait
on a talk system (since ported as input-locked pauses, with the
CANNON_SHUTTER lid rising on opening; see the 2026-12-15 talk update
below). Both ports share
approach/distance/RNG helpers (`behaviors/actor_math.c`); the generic
estimated chaser is deleted. `tests/host_kuribo.c` (run by
`tests/test_play.py`) checks wander, chase hop, stomp, side-touch hop,
ledge turn, far reset and buddy facing on a flat floor. Chain Chomp and
the iron balls still use estimated values.

**Talk system (2026-12-15).** Talks are input-locked pauses driven
through `hit.player_talk` (player.h `talking`): touching a buddy's talk
cylinder (140-unit radius) starts its talk state; cannon-role buddies
(variant from the placement X-angle byte, now baked) whose linked
shutter is closed run the opening cutscene phases (message pause, lid
rise via the CANNON_SHUTTER module, closing message) and remember
`mCannonOpened`. King Bob-omb's intro, home (after the return-home leap)
and defeat talks use the same lock. Camera cutscenes are omitted.
CANNON is baked only where a baked buddy has a cannon role (JRB/CCM
star 1); BoB/WF star-1 buddies are generic-message buddies.

**Dialogue text (2026-12-15).** The talk pauses now render the
extracted DS messages (`runtime/ui/dialogue.c`, from
`msg_data_nes.bin` via the decomp's BMG decoder, rewrapped to 36
columns; Mario lines only) in a bottom HUD box (`hud_draw_dialogue`,
five lines per page). Behaviors publish `hit.talk_msg`/`talk_page`;
generic buddy lines come from `ObjectMessageIDToActualMessageID` (the
threshold/base pair table extracted from the decompressed ARM9 binary
at 0x0208ca68: 2000->0x83, 2001->0x87, 2854->0x14e), cannon pre/post
lines are remap(param)/remap(param)+1 (2003->0x8f/0x90,
2850->0x14a/0x14b), the red-coin tutor uses its first-talk line 0x15b
then 0x15c (no red-coin counter in the port), and the boss uses
0x96/0x94/0x9a. A advances a page (sim-fed `talk_advance`); a 160-step
page timer also advances, so no-input runs finish. Verified by host
tests (message ids and paging in `tests/host_enemies2.c`) and probe
screenshots (`tests/bob_buddy_talk.pad` pages 0x83 through its last
page; `tests/bob_boss_fight.pad` shows the 0x96 intro paging).

**Cannon entry/aim/shoot (2026-12-15).** Variant 2 cannons (`cannon.c`)
run the DS load sequence: sunk wait (touch gated on the nearest linked
shutter being open), rise, turn, tilt, then aim — barrel yaw follows
the player/camera facing, pitch follows d-pad (±0x4000 clamp) — and
fire launches the rider at speed 100 decomposed by pitch through the
shared thrown state; the cannon then sinks home. Enemy variants (0/3)
aim at random headings near home and fire water bombs (`waterbomb.c`:
gravity ballistics, three bounce-hops toward the player, burst on
third landing or contact for 1 damage) when the player is within 2048
units; fragments and the dropper variant are omitted. Barrel pitch is
not posed in the baked model (yaw still turns the cannon), and the
rider stays visible in the muzzle (the DS hides them in the barrel).

**Verified boss route (updated 2026-12-15).** `tests/bob_boss_fight.pad`
starts from the summit test spawn at (150, 268, −345), walks west into the
king and stops: intro -> activate -> chase -> front grab -> carry -> throw
(verified in the probe: Mario carried overhead, then launched down the
mountain with launch damage). The pre-port pad (jump + stomp bounces)
only head-bounces on the inactive king now — stomping no longer damages
him, matching the DS; defeating him needs behind-grabs and three throws.
The full behind-grab/throw/damage/defeat cycle is host-tested through
the real sim step (`tests/host_simgrab.c`: mid-air A grab from behind in
CHASE, then X+jump throw), and the state machine itself in
`tests/host_enemies2.c`. An in-engine winning pad is still not recorded:
the behind window is ~20–60 steps (boss turns ~2°/step, apex grabs are
rejected by the vertical check, THROW_BOMB interrupts chase, and the
king walks under a stationary jumping player so attempts bounce off his
head), while the probe's steps-per-field ratio and sparse pad polls
(random phase vs keyframe holds, measured with boss-state memory dumps)
move any fixed-field grab attempt out of the window; sidestep, lap,
oscillation and A-spam variants were tried and the king front-grabs
first every time. One grab did succeed in-engine (southwest point,
boss state dumps show HELD -> THROWN) but the held king immediately
dropped via the arena-exit height branch on the slope (player below
home-10 DS units) and bounced off the west cliff with no HP loss.
A fetch-a-walking-bomb route (carry, throw at the king for KNOCKBACK)
was also scouted: long camera-relative legs rotate the camera
(strafe-hold = circular running; backward holds are stable), and the
boss false-triggered his intro at ~240 units during the scout
(suspected 32-bit overflow in `sm64ds_actor_dist_xyz`'s squared sum at
long range, which also froze the player mid-route) — recorded here as
an open anomaly to check in the distance helper. Recording the win
needs a feedback pad or deterministic poll/step locking, not more
fixed timing. Average probe time was 48.8 ms/draw before the port.

**Verified terrace route.** `tests/bob_climb.pad` starts at the main
entrance and completes two climbs. At field 950 Mario is grounded on the
upper terrace at y=57.6, with one reset from boot. Average probe time is
52.6 ms/draw. The route stops below the summit.

### Phase 7: rolling out to other stages — **in progress (2 of 8 done)**

Adding a stage follows one checklist. Nothing on it touches `engine/` unless
the stage needs a new engine feature, and such features are listed in advance
below.

**Adding a stage:**

1. Enable its row in `stage_table.py` and tune its converter settings.
2. `prepare_stage.py <name>` and read its report: faces, budgets, missing
   actor kinds, missing surface types, broken warps.
3. Port the missing actor kinds into `actors/`.
4. Record a walk route and an orbit route, then profile and capture.
5. Connect it in the graph (painting, door or pipe) and record the entry/exit
   route.

**Suggested order,** chosen so each stage needs at most one new engine
feature:

| Order | Stage(s) | New engine feature |
|---:|---|---|
| 1 | `bombhei_map` (BoB) | none beyond phases 5–6 |
| 2 | `main_garden`, `castle_b1`, `castle_2f` | star doors, key doors (multi-area already done) |
| 3 | `battan_king_map` (WF) | moving platforms / rotating terrain |
| 4 | `kaizoku_irie` + `kaizoku_ship` (JRB) | water, swimming, in-course stage transitions |
| 5 | `snow_mt` + `snow_slider` (CCM) | sliding, slide surfaces |
| 6 | `teresa_house` (BBH) | translucent actors (Boos), 7 areas |
| 7 | `koopa1_map` + `koopa1_boss` | boss arena handoff, Bowser grab/throw |
| 8 | the rest | caps (wing/metal/vanish), quicksand/lava, clock-driven terrain, size switching (THI) |

The character-specific stages (`ex_*`) and character switching are out of
scope until the decomp's character model is ported.

## 6. Budgets

`private/stages/report.json` tracks these for every stage. The build fails
when an enabled stage goes over.

| Resource | Measured by | Target |
|---|---|---|
| Frame time | probe profile block | ≤ 55 ms static, ≤ 66 ms with actors |
| High WRAM | ELF + BSS from the map file | ≥ 32 KB free |
| Low WRAM | `.wram_l` (sky band, bindings) | fits, with room for the sky band |
| VDP1 VRAM | `sat_model_vram_estimate_bytes` per stage + actor kinds + HUD | fits |
| VDP1 commands | scene stats on the routes | under the list capacity |
| CRAM | converter's bank map (stage, actors, HUD, VDP2 sky bank 3) | no overlap |

## 7. Risks

- **The refactor breaks the working stages.** This is why phase 2 goes in
  small steps, each checked against the section 4 baseline.
- **High WRAM as actors grow.** Per-stage linking keeps unused kinds out.
  If one stage still does not fit, move cold data to Low WRAM and shrink
  texture budgets per stage.
- **Frame time with many actors.** Update/draw ranges, shared poses, and
  sprite stand-ins for far actors.
- **The player port is the biggest single piece of work.** Keep it as an
  action table, so each action lands and is tested by itself.
- **Region addresses.** The decomp's addresses may be for another ROM region.
  Find every table by content (known ID pairs), never by address.
- **Hardware.** Every frame-time number comes from the probe, which has no
  cache emulation and no real VDP1 timing. Validate on hardware before tuning
  close to a budget.

## 8. Open questions

1. What exactly are level-wide categories 6, 7, 8, 11 and 14?
2. Where is the level ID → stage/course table, and in which overlay?
3. Which skybox does each outdoor stage use?
4. How does the DS collision query treat degenerate prisms?
5. Is star select needed before BoB's star 2, or will a debug menu choose
   the star until then?
6. Which stages are `horisoko`, `rainbow_mario`, `playroom` and the `ex_*`
   set? Check against the decomp's course table.

## 9. First concrete steps

1. Record the phase 0 baseline.
2. Fix `decode_kcl` (padding + degenerate prisms) until all 48 KCL files
   decode.
3. Write `level.py` and the object/level name tables.
4. Write `stage_table.py` and run the all-stages report.
5. Start the phase 2 refactor with the CMake stage function and the
   `castle.c` split.

## 10. Status

Castle signposts now use the generated `TATEFUDA` actor kind and retain their
source-area visibility. The old duplicate sign model, texture and placement
arrays are no longer emitted by the Castle prop generator. Toads use the
`KINOPIO` actor kind, including all star lists; the Castle 1F generator no
longer emits a second Toad model or placement array.
Level-exit door meshes use `LEVEL_DOOR`; its seven generated Castle 1F
placements match the previous exit-door selection. Internal passage-door
positions remain generated stage-navigation data.
Placed `DOKAN` pipes now use the actor pipeline. The Tiny-Huge Island stage
generation finds three placements and emits `actor_dokan.c`; the dynamic pipe
used in the Castle intro stays in `intro_props.c` with its cutscene transform.
Lakitu's cutscene model, pose, animation and scene submission now live in
`runtime/actors/lakitu.c`; the intro props module owns only pipe setup and
submission. Internal passage-door crossing now lives in `runtime/stage/doors.c`
and receives player, collision and door-table inputs. Internal door positions
and yaws are now nullable fields on the generated stage descriptor, replacing
the door-count capability macro. Tree texture/material
setup now belongs to the props module alongside tree and Wanwan-chain
submission. Actor texture/model initialization now goes through
`sm64ds_actor_system_init` in `runtime/actors/system.c`. Two static Castle 1F
`for_sm` paintings now use the generated
`PAINTING_SM_STATIC` actor kind selected from `PICTURE_GATE` state/course
parameters. Four state-0 paintings retain the ripple renderer, and the Bowser
portrait remains a custom static picture. The paintings module now uploads its
texture asset, constructs its materials and owns ripple state initialization;
the generated wave records use the shared `stage_ripple_wave_t` type. Painting
geometry, model, GPU buffers and ripple state now travel together in an optional
`stage_paintings_asset_t` referenced by the stage descriptor. The engine no
longer branches on `CASTLE_PAINTINGS_AVAILABLE`. Tree model data, placements,
area assignments, dimensions and GPU resources now travel together in an
optional `stage_props_asset_t`; its descriptor pointer controls initialization,
VRAM accounting and submission without `CASTLE_PROPS_AVAILABLE`.
The fixed-step gameplay update now lives in `runtime/stage/simulation.c`. Its
context explicitly supplies player, collision, camera, stage, animation and
star state; `engine/stage.c` retains the real-time accumulator and calls one
simulation step per elapsed tick.
Chunk face ranges, vertex ranges, bounds, support segments and optional water
layers now travel in an optional `stage_chunks_data_t` on the same descriptor.
The renderer branches on that pointer. `tools/write_stage_manifest.py` reads
generated capacity and optional water capabilities once, then writes explicit
per-stage module selections into the CMake manifest. CMake no longer reads
`stage_data.h` or interprets `STAGE_CHUNK_CAP` to choose implementations; the
capacity only sizes generated/runtime arrays and the bounded Slave state. The
former `CASTLE_CHUNK_CULLING` and `CASTLE_CHUNK_COUNT` selectors are gone.
Water tint follows the same module boundary: the manifest selects its real
implementation or stub, and `engine/stage.c` calls only the module interface.
The runtime engine and build system no longer use `CASTLE_WATER_LAYERS` as a
module selector.
Layer-to-pass assignment now lives in `runtime/render/water_layers.c`, with a
stub selected for stages that do not need water-layer rendering; neither the
engine nor chunk renderer reads the water-layer capability macro.
Chunk queue storage, shared stage and Mario-head background instances, and
small stage state use Low WRAM on targets with up to 96 chunk slots, keeping
BoB above its High-WRAM stack reserve while preserving JRB's tighter Low-WRAM
budget. The chunk dispatcher and Slave telemetry/state also use Low WRAM on
these targets; Mario's pose matrices and small animation/render state follow
the same placement. The dispatcher is size-optimized to preserve BoB's stack
reserve. BoB now links with 34,024 B High and 294,544 B Low WRAM free; JRB
keeps 46,932 B High and 656 B Low free.
Area/chunk meshes, instances, submission queues and terrain material bindings
are owned by `runtime/render/stage_geometry.c`; the engine supplies a context
and keeps only the returned group views for rendering and support ordering.
Per-frame room/chunk/whole-stage terrain submission now lives in
`runtime/render/stage_terrain.c`; it receives explicit scene, camera, visibility,
geometry and frame-budget inputs and returns face ranges and water/clip counts.
The engine retains phase timing and the later actor/prop composition.
Support-plane faces, normals and floor decals now travel in `stage_desc.support`;
diagnostic-only face-source and flat-face tables remain outside the runtime
asset so release stages can discard them. Room geometry ranges, bounds and
support segments are now part of `stage_desc.rooms`, alongside visibility,
adjacency and portals.
Water surface height, bounds and plane availability travel in
`stage_desc.water`. The generated CMake manifest selects `water_plane.c` or
its stub from plane availability; the engine delegates terrain capacity and
actor pass splitting through `stage_water_*`. The same manifest selects water
tint, water-layer and chunk-renderer implementations or stubs. The unselected
chunk renderer exceeded BoB's 32 KB High-WRAM reserve.
Sky availability now travels in `stage_desc`; the stage renderer uses the
VDP2 panorama and no longer links the VDP1 skybox mesh. A VDP1 preview remains
only as an optional asset for the standalone viewer.

Visual diagnostic material setup and face-ID storage now live in
`runtime/render/diagnostics_setup.c`; it receives the prepared instances and
buffers through an explicit context. The VDP1 texture budget calculation stays
in the startup coordinator because a separate call breaks BoB's 32 KiB
High-WRAM gate. Castle face-alpha material duplication and remapping now live
in `runtime/render/background.c` alongside indexed background material setup.
The shared material-program and validated instance-binding setup now lives in
`runtime/render/bindings.c`; actor submission and the stage driver use the same
helper instead of preparing those bindings independently.
Player, stage background and head mesh initialization and instance setup now
live in `runtime/render/stage_assets.c`; the stage driver supplies buffers and
retains their WRAM placement.
Depth experiments are split by strategy into
`runtime/render/diagnostics/support.c`, `pair.c`, `geometric.c` and `far.c`;
`runtime/render/diagnostics.c` now owns only the shared diagnostic interface
and dispatch.

Actor dispatch and shared collision helpers stay in `runtime/actors/actor.c`.
Behavior rules are split into `runtime/actors/behaviors/`: chasers, bosses,
stars, coins, Chain Chomps, and iron balls each have a dedicated module. The
boss module owns the defeat position shared with the star behavior; that small
state is placed in Low WRAM to preserve BoB's High-WRAM reserve.

| Phase | State |
|---|---|
| 0 baseline | Done: `tools/record_baseline.py record` / `check` (3 routes, end state exact, image diff ≤1%, frame time ±2%). A fourth route, `c1f_walk` (Castle 1F: walk and one jump), covers the 1F build. Re-recorded 2026-11-20 on the final engine (post health/coins/chain-chomp/star-handoff changes); `check` passes. |
| 1 tools | Done: KCL fix, `level.py`, `actors.py`, `stage_table.py`, `prepare_stage.py --all --report`. Level ID: sublevel = overlay − 8 (derived; matches castle 1, 1F 2, BoB 6; the decomp's SUBLEVEL_LEVEL_TABLE address does not match this ROM). Not done: baking a sky for every stage (the vrbox lookup exists). |
| 3 static BoB | Done: `BOB.BIN`, trees and signposts from the level data. The two route scripts `tests/bob_route.pad` (spawn → Chain Chomp → hill foot) and `tests/bob_orbit.pad` (full camera orbit at the spawn) are recorded and profiled at **41.53 ms/draw** and **30.93 ms/draw** in the latest engine probe (≤55 ms static budget); both end grounded with no skipped faces and one boot reset. WRAM gate: `tools/check_stage_budget.py` runs after each stage link (current BoB: 34 KB High / 287 KB Low WRAM free). A fall-reset floor (`CASTLE_KILL_Y`) is generated per stage. |
| 4 warps | The stage table generates 1F painting triggers and numbered return entrances. The complete direct-injection 1F → painting → BoB → Pause → Exit Course → 1F route passes in `tests/castle_1f_bob_roundtrip.pad`; the approach records one reset but returns alive at the generated entrance. `prepare_stage.py --all` bakes every stage's sky (all but id 11, Bowser in the Sky, which has no vrbox model). |
| 5 actor framework | Done: static posed kinds (`runtime/actors/actor.{h,c}`, `tools/actor_registry.py`, `sm64ds_pipeline/actor_model.py`, per-stage `actors=` in the stage table). BoB draws Bob-omb, pink Bob-omb, Goomba, King Bob-omb, ? blocks, the yellow, red and secret coin models (the five secret coins are worth five coins each), Chain Chomp (bomb body + procedural chain) and iron balls from the level data. Kinds have an optional behavior: `chaser` (Bob-omb, pink Bob-omb, Goomba) walks toward Mario inside a range and follows the floor; Bob-ombs light a fuse on contact (they flash), then explode, hitting Mario with a horizontal push plus a hop inside the blast radius and respawning after 300 steps; Goombas are consumed on contact; coins spin and are collected within an 8-unit box; Chain Chomp lunges at Mario; iron balls roll toward him; the star stays hidden until the boss is defeated. Player damage is a real health model (`health`/`max_health` 8, 45-step hurt i-frames, clamped healing, 50 coins heal 1, a 90-step down timer and respawn at the stage spawn with the view reset). The HUD shows `HP:n/8` while hurt and `$:n` once coins are held, and flashes the screen red during i-frames. Actor submission culls placements more than a body-height from Mario, and bosses take a tunable stun time. Probe-verified on BoB: standing still at the spawn costs one health point to the nearest Bob-omb (200 fields: 8/8, 400 fields: 7/8, landed, no death); with Chain Chomp and iron balls linked, 600 fields still 7/8, landed. WRAM gate after each stage link: BoB 54 KB High / 340 KB Low free. Speeds, ranges, fuse, blast, health and stun values are estimates, not decomp values. The Bob-omb colour issue is unresolved. The `stage_handoff_t` handoff now carries a `stars` byte, so a course exit/death can pass collected stars back to the castle; the castle persists them in `g_stars` across the warp. |
| 6 BoB star 1 | Boss defeat and star pickup pass on the summit test spawn. The main-entrance route passes two terrace climbs. The full entrance-to-summit route remains open. The Castle 1F painting approach now passes from a direct 1F injection; intro and exterior navigation remain outside that route. |
| 7 rollout | In progress: 4 of 8 rollout stages boot and profile in the probe. CCM's mountain course now builds and passes the spawn/walk probe route; its slide substage and snow-specific actor kinds are still outstanding. |
| | **`main_garden` (Castle Courtyard, `GARDEN.BIN`)** — `tests/garden_walk.pad` reaches the pond. The post-module probe submits 10 bounded water-plane faces with zero skipped faces and no panic. Average probe time is **38.75 ms/draw**. The plane uses the dominant collision water surface at y=3.2. |
| | **`battan_king_map` (Whomp's Fortress, `WF.BIN`)** — phase-7 rollout stage 2. Enabled in `stage_table.py` with shared actors (COIN, RED_COIN, KURIBO, RED_BOMBHEI, HATENA_BLOCK). Converts (1,454 render faces, 30 chunks, 243,712 tex bytes). Boots in the probe (`tests/wf_walk.pad`: 1 jump, 2 landings, 0 resets, 0 skipped faces, Mario grounded). **46.0 ms/draw** (≤55 static budget, down from 65.5 after culling coin/star spin to 48 units). WRAM after link: **142 KB High / 417 KB Low free**. |
| | **`kaizoku_irie` (Jolly Roger Bay, `JRB.BIN`)** — phase-7 rollout stage 3, static. Enabled in `stage_table.py` with shared actors (COIN, RED_COIN, KURIBO, RED_BOMBHEI, HATENA_BLOCK); its painting adds 1F entrance 5. Converts (4,820 render faces, 644 prisms, 61 coins). Boots in the probe (`tests/jrb_walk.pad`: spawn → beach → water's edge, 1 jump, 2 landings, 0 resets, 0 skipped faces, Mario grounded) and `tests/jrb_orbit.pad` orbits the bay from the spawn. **25.3 ms/draw walk / 41.5 ms/draw orbit** (≤55 static budget). WRAM after link: **64 KB High / 43 KB Low free**. Swimming and collision-based camera tint are implemented. These two routes cover the beach and pier. |
| | **`snow_mt` (Cool, Cool Mountain, `CCM.BIN`)** — enabled in `stage_table.py`; generated with 982 render faces, 44 chunks and 1,148 collision prisms. `tests/ccm_spawn.pad` and `tests/ccm_walk.pad` pass the probe's boot check: grounded, no panic or skipped faces. Walk profile after chunk renderer, water interfaces and terrain geometry extraction: **39.67 ms/draw**; spawn profile: **39.99 ms/draw**. WRAM after link: **213 KB High / 478 KB Low free**. The bake uses 16-bit collision data, a 196,608-byte texture budget, 32-pixel maximum tiles and 2× sampling; finer `--max-edge` subdivision exceeded both WRAM banks. The report lists 34 actor names; only the shared supported kinds are linked so far. `snow_slider` and the mountain's unsupported actor kinds are not complete. |

## 11. Climb to the boss: checklist (2026-12-11)

Scope: spawn → King Bob-omb's arena, playable star (star 0 + star 1 lists).
The boss fight itself, the iron-ball fight and the post-boss sequence are out
of scope. Source of truth for counts: `private/inventory_climb.py` (reads the
ROM's `bombhei_map` level data). Source of truth for behaviour: the decomp
file in the last column. The ROM has 190 objects in these lists, 29 kinds.

Status key: **P** ported 1:1, **E** kind exists but values are estimates,
**S** static (drawn, no behaviour), **S+** partial behaviour ported,
**X** not in the runtime at all.

| Actor (ROM name) | Objects | Role on the climb | Decomp source | Status |
|---|---|---|---|---|
| COIN / RED_COIN / SECRET_COIN | 60 / 8 / 5 | pickups, 50 = heart | `d_a_coin.cpp` | E: coin drop after first blast missing |
| TREE | 17 | scenery | (level data) | S |
| TATEFUDA | 12 | signposts, text | (level data) | S |
| HATENA_BLOCK | 3 | `?` block, releases an item | `d_a_obj_hatena_block.cpp` | S: no hit behaviour |
| BOMBHEI | 10 + 1 | Bob-omb, chase and fuse | `d_a_bmb.cpp` | **P** (first-blast coin, stomp/punch detonation, water detonation; colour via separate bakes) |
| RED_BOMBHEI | 2 | pink Bob-omb, star 1 only | `d_a_red_bombhei.cpp` | **P** (talk lock + extracted dialogue + cannon opening; camera omitted) |
| KURIBO | 13 + 2 | Goomba | `d_a_krb.cpp` | **P** (capless NORMAL; cap/Yoshi/tumble/minion open) |
| IRONBALL | 4 | rolling ball on the slope | `d_a_ibl.cpp` | **P** (paths baked; true spawners + slots) |
| WANWAN | 1 (star 1) | Chain Chomp at the post | `d_a_wanwan.cpp` | **P** (escape demo wired; camera/lock omitted) |
| PILE | 4 + stump | stump: pound to sink, releases chomp | `d_a_obj_pile.cpp` | **P** (coin/mega/circle sinks pending) |
| WANWAN_SHUTTER | 1 (star 1) | gate for the chomp | `d_a_obj_wanwan_shutter.cpp` | **P** (visual gate; breaks in escape demo) |
| BOMBKING | 1 (star 1) | boss: out of scope, approach only | `d_a_bombking.cpp` | **P** (intro/home/defeat dialogue shown) |
| STAR1 (STARBASE, STAR) | 2 + 1 | star spawn points | `d_a_star.cpp` | E: star collect works, the spawn-point props are S |
| UPDOWN_LIFT | 2 | up-down lift on the climb | `d_a_obj_rotate_updown_lift.cpp` | X |
| BOMB_SEESAW | 1 | seesaw | `d_a_obj_seesaw.cpp` | X |
| BLOCK_L | 2 | block on the path | `d_a_obj_block_l.cpp` | X |
| HANSWITCH | 1 | switch that opens a door | `d_a_obj_switch.cpp` | X |
| SWITCHDOOR | 2 | door opened by the switch | `d_a_obj_b_swdoor.cpp` | X |
| PILE | 4 | pile (climb obstacle) | `d_a_obj_pile.cpp` | X |
| CANNON | 6 + 2 | cannon, shortcut to the summit | `d_a_cnn.cpp` | **P** (ride/aim/shoot; baked where a cannon buddy is baked, JRB/CCM) |
| CANNON_SHUTTER | 6 | cannon lid | `d_a_obj_cannon_shutter.cpp` | **P** (lid rises on buddy opening) |
| WATERBOMB | 2 (star 1) | water bomb | `d_a_wbm.cpp` | X |
| ONEUPKINOKO | 12 | 1-up mushroom | `d_a_1up.cpp` | X |
| HEART | 1 | healing heart | `d_a_obj_heart.cpp` | X |
| YAJIRUSI_L / _R | 2 / 3 | arrow signs | `d_a_obj_yajirusi.cpp` | X |

Not on the climb (star 2+ only): OBJ_MARIO_CAP, SILVER_STAR, NOKONOKO,
ENEMY_CREATE, ENEMY_SWITCH, RACE_*, BLK_SKINOKO_TAG.

**Reachability first.** The climb is only "done" if Mario can physically reach
the arena. Collision-affecting kinds (UPDOWN_LIFT, BOMB_SEESAW, BLOCK_L,
HANSWITCH/SWITCHDOOR, PILE, CANNON) come before the enemies and items,
because a missing platform blocks the route and a missing enemy only costs
health. Order:

1. Moving platforms and blockers: UPDOWN_LIFT, BOMB_SEESAW, BLOCK_L, PILE,
   HANSWITCH + SWITCHDOOR.
2. Cannon and lid (`CANNON`, `CANNON_SHUTTER`).
3. Enemies: KURIBO, RED_BOMBHEI, WANWAN + shutter, IRONBALL, then the Bob-omb leftovers. (2026-12-15: all ported incl. shutter/stump escape, path bake and spawn slots; remaining: talk/cannon systems behind RED_BOMBHEI, Bob-omb leftovers.)
4. Items: ONEUPKINOKO, HEART, HATENA_BLOCK, coin drop.
5. Decorative: YAJIRUSI, WATERBOMB.

**Done when:** a recorded route walks spawn → arena in the probe with
no skipped faces, no death, the WRAM gate passing, and every item above is
either P or deliberately marked out of scope in this table.

### 11.1 Progress (2026-12-11)

**Phase 0 (inventory): done.** The table above is the inventory. Counts come
from `private/inventory_climb.py` (190 objects in the playable star's lists).

**Reachability: the summit is reachable on static collision.**
`tools/climb_reach.py` compiles the stage's collision with the same rules as
`prepare_castle.py` and runs a breadth-first walk search over it with the
native `sm64ds_player_step` (`tools/climb_reach.c`). From the BoB entrance
(-398, 109, 406) it reaches the summit floor (268.3) in 29 moves, ending at
(142.7, 268.3, -353.4). The route is saved in
`private/reach/route_entrance_to_summit.txt`. This is a search over the native
physics, not a probe run. Its moves are 50 steps each, one direction, optional
jump, so they are not yet a recorded pad. Consequence: the lifts, seesaw,
blocks, switches and cannons are **not needed to reach the summit**. They
still matter for 1:1 behaviour, so they stay on the list.
A coarse model of the same floor (`private/reach_bob.py`) gave the wrong
answer, because it took the highest surface per cell and misread ramps. Use
the native search instead.

**Phase 1 (clean baseline): done, with a finding.** HEAD is built in the
worktree `/Users/celso/dev/sm64sd-head-check` (remove with
`git worktree remove`). At HEAD the **castle target does not link**:
`Work RAM High: .bss leaves less than __stack_reserve bytes`, which is the
known overflow. The working tree fixes it. The other targets link at HEAD.
Route comparison with the same pads (`private/compare_bob_routes.py`): the
final frames differ by 13.5% (`bob_summit`), 39.5% (`bob_climb`) and 29.3%
(`bob_route`). The HUD differs too (on `bob_climb` the coin count is 2 at
HEAD and 1 in the tree), so the routes diverge in gameplay, not only in
rendering. The Bob-omb port is the BoB change, so that is the likely cause.
It is not isolated yet. Re-record the routes after Phase 2.

**Resolved: Goomba contact values.** The decomp's `daKrb_c` reads its damage
per type from `data_ov084_02130204`. The decomp's overlay addresses do not
match this ROM (overlay 84 here is at 0x0211e580), so the table is not at that
address. Found by content (2026-12-15): the death-sound table
(0x110/0xd6/0x111/0xd6) sits at 0x2125780 in overlay 84, and the walk/run/
jump/accel/scale/cylinder/damage tables follow at the decomp's relative
spacing. The Goomba port uses them.

**Not started:** every Phase 2 item, and Phase 3 verification. The first
Phase 2 blocker is stomp for enemies. Only the boss has a stomp path in
`runtime/actors/actor.c`. Goombas and Bob-ombs cannot be stomped, and the decomp's
rule (`JumpedOnByPlayer`, then `Bounce(0x28000)`) depends on collider
geometry the runtime does not have.

### 11.2 Probe check of the entrance-to-summit route (2026-12-11)

`tools/climb_reach.c` now (a) falls until grounded before it starts and
(b) walks diagonals at 0.75 total, as the pad does. The old 0.75-per-axis
diagonals were 40% too fast. `tools/climb_route_to_pad.py` turns the route
into a pad (fixed-camera mapping calibrated from `tests/bob_route.pad`, first
input at field 170 so Mario has landed). Ran against the probe with
`private/compare_late.py`:

- moves 1 to 16 match the search within 1 to 3 units (probe and route),
- move 17 is within 1.5 units, then move 18 climbs 34 units up a wall the
  search walked past, and the routes never reconverge,
- the full pad ends at (-142, 0, -204), short of the summit, with 219 wall hits.

So the summit is reachable on static collision, but an open-loop pad does not
reach it reliably: the native terrace climb fires a few units from where the
search predicted. The pad is kept in `private/climb-probe/` as unverified. The
next step is closed-loop recording: run the probe to a checkpoint, read Mario's
state, search again from that state, and repeat until the summit.

### 11.3 Closed-loop recording (2026-12-11)

`tools/climb_record.py` runs the probe, reads Mario's state, searches again
from that state (`tools/climb_reach.py`), and commits the next 8 moves per
round. The probe is deterministic, so the pad replays exactly. The first
attempts reached the upper terrace:

- Rounds 0 to 2 commit fields 170 to 1370 (24 moves), each from the real state.
- Health falls from 8 to 4 between fields 1220 and 1370, after the terrace
  climb. With the iron ball (`IRONBALL`, rolling, approximated in
  `runtime/actors/actor.c` `update_ironball`) disabled, that damage is gone.
  The runtime ball is a crude stand-in: constant speed toward Mario, no floor
  follow. The decomp's `IRONBALL` is `daIbl_c` in `d_a_ibl.cpp` (actor 220, the
  rolling iron ball, ov100), not `d_a_choropu.cpp`, which is the mole's rock.
  Its contact rule (`CheckContact`) hurts the player for 2 on any touch, and the
  runtime now does too. Its movement is five behaviour kinds (spawner, free roll,
  two path kinds, off-path roll-off at `mKillY`); the runtime rolls at constant
  speed toward Mario, so the port still needs the path kinds.
- With the ball off, Mario reaches about y 63 at (-57, 63.5, -344) and then
  oscillates there (`climb_count` 11, wall contacts climbing). The search keeps
  predicting 16 moves, so the search and the game disagree at that ledge. The
  likely cause is climb state (`climb_cooldown`, `climb_steps`) that the search
  does not carry over, and the probe telemetry does not report it yet.
- Disabling the Goombas (`KURIBO`, the chaser path) did not stop the damage,
  but it also changed the route, so it is inconclusive.
- The Goomba contact rule now follows the decomp (`KURIBO`): a stomp from above
  kills and bounces Mario, and a side touch hurts Mario while the Goomba stays
  alive. This is uncommitted.
- `climb_record.py` stops after 3 rounds without movement (`STALL_ROUNDS`).

Phase 2 ports have not started. Next: confirm the iron ball's decomp identity,
add the climb state to the probe telemetry, and port the ball.

**Iron ball kinds in BoB (decomp `d_a_ibl.cpp`):** the low nibble of the ROM
parameter is the kind. The two rolling balls on the climb (params 3841 = 0xF01)
are kind 1, a free roll: no path, gravity, floor roll, wall reflection, and a
kill below `mKillY` or on a wall. The spawner at (27, 168, -347) (param 288 =
0x120) is kind 0 and spawns more balls. The runtime's chaser model is wrong for
both: free rolls should not chase Mario. The next port is kind 1 (`FreeRollBehavior`),
then the spawner.
