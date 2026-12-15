cmake_minimum_required(VERSION 3.24)
project(sm64ds_saturn LANGUAGES C)

# Keep ROM-derived C/H outside the source tree and therefore outside Git.
if(NOT DEFINED SM64DS_GENERATED_DIR OR NOT EXISTS "${SM64DS_GENERATED_DIR}/mario_preview.c")
  message(FATAL_ERROR "Set -DSM64DS_GENERATED_DIR=/private/derived to your locally generated mario_preview.c/.h")
endif()

find_package(LibSaturn 0.1 CONFIG REQUIRED)
option(SM64DS_ENABLE_SKYBOX "Render camera-following skybox alongside Mario" OFF)
set(viewer_sources
  src/viewer.c
  runtime/render/pose.c
  runtime/render/background.c
  "${SM64DS_GENERATED_DIR}/mario_preview.c")
if(SM64DS_ENABLE_SKYBOX)
  if(NOT EXISTS "${SM64DS_GENERATED_DIR}/skybox_preview.c" OR
     NOT EXISTS "${SM64DS_GENERATED_DIR}/skybox_preview.h")
    message(FATAL_ERROR "SM64DS_ENABLE_SKYBOX requires locally generated skybox_preview.c/.h")
  endif()
  list(APPEND viewer_sources "${SM64DS_GENERATED_DIR}/skybox_preview.c")
endif()
add_executable(sm64ds_viewer ${viewer_sources})
target_compile_definitions(sm64ds_viewer PRIVATE
  SM64DS_ENABLE_SKYBOX=$<BOOL:${SM64DS_ENABLE_SKYBOX}>)
target_include_directories(sm64ds_viewer PRIVATE
  "${CMAKE_SOURCE_DIR}/runtime"
  "${SM64DS_GENERATED_DIR}")
target_link_libraries(sm64ds_viewer PRIVATE LibSaturn::Saturn)
libsaturn_configure_executable(sm64ds_viewer)
libsaturn_add_binary(sm64ds_viewer)
libsaturn_add_disc(sm64ds_viewer NAME sm64ds_viewer)

option(SM64DS_BUILD_SPRITE_FIXTURE "Build the ROM-free triangle UV fixture" OFF)
if(SM64DS_BUILD_SPRITE_FIXTURE)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(fixture_header "${CMAKE_CURRENT_BINARY_DIR}/sprite_fixture_data.h")
  add_custom_command(OUTPUT "${fixture_header}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/make_sprite_fixture.py" --out "${fixture_header}"
    DEPENDS tools/make_sprite_fixture.py tools/sm64ds_pipeline/textures.py tools/sm64ds_pipeline/common.py
    VERBATIM)
  add_executable(sm64ds_sprite_fixture src/sprite_fixture.c "${fixture_header}")
  target_include_directories(sm64ds_sprite_fixture PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_link_libraries(sm64ds_sprite_fixture PRIVATE LibSaturn::Saturn)
  libsaturn_configure_executable(sm64ds_sprite_fixture)
  libsaturn_add_binary(sm64ds_sprite_fixture)
  libsaturn_add_disc(sm64ds_sprite_fixture NAME sm64ds_sprite_fixture)
endif()

option(SM64DS_BUILD_NOTE_SEQ_SPIKE "Build the native note-sequencer spike (one ROM-derived sequence as an SCSP score)" OFF)
if(SM64DS_BUILD_NOTE_SEQ_SPIKE)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(SM64DS_SPIKE_ROM "${CMAKE_SOURCE_DIR}/private/sm64ds_usa.nds" CACHE FILEPATH "ROM converted by the note-sequencer spike")
  set(SM64DS_NOTE_SEQ_SEQ "NCS_BGM_CHIJOU" CACHE STRING "DS sequence converted by the note-sequencer spike")
  set(_note_seq_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/note_seq_spike")
  add_custom_command(OUTPUT "${_note_seq_gen_dir}/note_seq_data.c" "${_note_seq_gen_dir}/note_seq_data.h"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/convert_note_seq.py"
      --rom "${SM64DS_SPIKE_ROM}" --seq "${SM64DS_NOTE_SEQ_SEQ}" --out "${_note_seq_gen_dir}"
    DEPENDS tools/convert_note_seq.py tools/sm64ds_pipeline/sdat.py
      tools/sm64ds_pipeline/filesystem.py tools/sm64ds_pipeline/common.py
      "${SM64DS_SPIKE_ROM}"
    COMMENT "Converting ${SM64DS_NOTE_SEQ_SEQ} to a native note score"
    VERBATIM)
  add_executable(sm64ds_note_seq_spike src/note_seq_spike.c "${_note_seq_gen_dir}/note_seq_data.c")
  target_include_directories(sm64ds_note_seq_spike PRIVATE "${_note_seq_gen_dir}")
  target_link_libraries(sm64ds_note_seq_spike PRIVATE LibSaturn::Saturn)
  libsaturn_configure_executable(sm64ds_note_seq_spike)
  libsaturn_add_binary(sm64ds_note_seq_spike)
  libsaturn_add_disc(sm64ds_note_seq_spike NAME sm64ds_note_seq_spike)
endif()

option(SM64DS_BUILD_CASTLE "Build the playable castle exterior" OFF)
set(SM64DS_STAGE_MANIFEST "" CACHE FILEPATH "Generated enabled-stage rows from tools/stage_table.py")
if(SM64DS_STAGE_MANIFEST AND EXISTS "${SM64DS_STAGE_MANIFEST}")
  include("${SM64DS_STAGE_MANIFEST}")
endif()
set(SM64DS_BOB_BOSS_DIR "" CACHE PATH "Optional generated Bob-omb Battlefield summit spawn (packaged as BOSS.BIN)")
set(SM64DS_INTRO_DIR "" CACHE PATH "Optional generated directory for SM64DS intro (packaged as 0.BIN)")
set(SM64DS_MUSIC_DIR "" CACHE PATH "Optional generated stage-music directory (MUSIC.BIN + stage_music_meta.h from tools/prepare_stage_music.py)")
option(SM64DS_VISUAL_DIAGNOSTICS "Enable deterministic visual diagnostic controls" OFF)
option(SM64DS_VDP2_SKY "Draw the castle sky as a VDP2 panorama when sky_panorama.c was generated" ON)
set(SM64DS_DIAG_OBJECTS "15" CACHE STRING "Diagnostic object mask: sky=1, castle=2, body=4, head=8")
set(SM64DS_DIAG_CLIP "0" CACHE STRING "Diagnostic frozen clip index")
set(SM64DS_DIAG_FRAME "0" CACHE STRING "Diagnostic frozen animation frame at 30 Hz")
option(SM64DS_DIAG_LIVE_ANIMATION "Run gameplay animation during diagnostic captures" OFF)
option(SM64DS_DIAG_GROUND_POSE "Keep a grounded animated body above its collision floor" OFF)
option(SM64DS_DIAG_NO_CULL "Disable face culling for diagnostic captures" OFF)
option(SM64DS_DIAG_SOLID "Replace textures with distinct diagnostic colors" OFF)
option(SM64DS_DIAG_FACE_IDS "Render body faces with individually encoded colors" OFF)
option(SM64DS_DIAG_CASTLE_FACE_IDS "Render castle faces with individually encoded colors" OFF)
option(SM64DS_DIAG_CASTLE_FALLBACK_COLOR "Highlight castle flat clipping fallback in magenta" OFF)
option(SM64DS_DIAG_FIXED_CAMERA "Freeze player and camera at a chosen point for matching captures" OFF)
option(SM64DS_DIAG_OVERRIDE_PLAYER_Y "Override player height in fixed diagnostic captures" OFF)
set(SM64DS_DIAG_PLAYER_Y "0" CACHE STRING "Fixed diagnostic player Y in world units")
option(SM64DS_DIAG_ORBIT_PLAYER "Allow camera input while the diagnostic player stays fixed" OFF)
set(SM64DS_DIAG_FAR_DEPTH_FIRST "0" CACHE STRING "Experimental first castle render face for far-depth test")
set(SM64DS_DIAG_FAR_DEPTH_COUNT "0" CACHE STRING "Experimental number of castle render faces for far-depth test")
option(SM64DS_DIAG_GEOMETRIC_DEPTH "Gate experimental depth adjustments on projected triangle comparisons" OFF)
option(SM64DS_DIAG_PAIR_DEPTH "Experiment with per-body-face depth corrections" OFF)
option(SM64DS_DIAG_SUPPORT_DEPTH "Experiment with ordering flat support ground behind the actor" OFF)
option(SM64DS_DIAG_SUPPORT_GUARD "Preserve potentially overlapping scenery in support-depth experiment" ON)
option(SM64DS_DIAG_SUPPORT_AUTO "Find support-plane candidates from generated source-face metadata" OFF)
option(SM64DS_DIAG_SLOPED_SUPPORT "Experiment with walkable sloped support planes" OFF)
option(SM64DS_DIAG_WALL_FIXTURE "Submit a fixed diagnostic wall at the matched orbit pose" OFF)
option(SM64DS_DIAG_WALL_PARTIAL "Use a narrow diagnostic wall" OFF)
option(SM64DS_DIAG_ABSOLUTE_CAMERA "Use absolute diagnostic eye and target coordinates" OFF)
option(SM64DS_DIAG_DS_ASPECT "Use the DS top screen 4:3 camera aspect in diagnostics" ON)
option(SM64DS_DIAG_SHOW_UI "Show the Saturn control overlay in diagnostic captures" OFF)
set(SM64DS_DIAG_X "0" CACHE STRING "Fixed diagnostic player X in world units")
set(SM64DS_DIAG_Z "256" CACHE STRING "Fixed diagnostic player Z in world units")
set(SM64DS_DIAG_CAMERA_X "0" CACHE STRING "Absolute diagnostic camera eye X in world units")
set(SM64DS_DIAG_CAMERA_Y "48" CACHE STRING "Absolute diagnostic camera eye Y in world units")
set(SM64DS_DIAG_CAMERA_Z "166" CACHE STRING "Absolute diagnostic camera eye Z in world units")
set(SM64DS_DIAG_TARGET_X "0" CACHE STRING "Absolute diagnostic camera target X in world units")
set(SM64DS_DIAG_TARGET_Y "8" CACHE STRING "Absolute diagnostic camera target Y in world units")
set(SM64DS_DIAG_TARGET_Z "256" CACHE STRING "Absolute diagnostic camera target Z in world units")
set(SM64DS_DIAG_CAMERA_DISTANCE "65" CACHE STRING "Fixed diagnostic camera distance in world units")
set(SM64DS_DIAG_FACING "180" CACHE STRING "Fixed diagnostic Mario facing in degrees")
set(SM64DS_DIAG_FOV_Y "60" CACHE STRING "Fixed diagnostic vertical field of view in degrees")
set(SM64DS_DIAG_FLOOR_CEILING "512" CACHE STRING "Maximum floor height for fixed diagnostic player")
set(SM64DS_DIAG_YAW "180" CACHE STRING "Fixed diagnostic camera yaw in degrees")
option(SM64DS_DIAG_CLOSE_CAMERA "Use close camera for fixed diagnostic captures" ON)
if(SM64DS_BUILD_CASTLE)
  if(NOT EXISTS "${SM64DS_GENERATED_DIR}/stage_data.c")
    message(FATAL_ERROR "Run tools/prepare_castle.py into SM64DS_GENERATED_DIR first")
  endif()
  set(SM64DS_DIAG_EFFECTIVE_FACE_FIRST "${SM64DS_DIAG_FAR_DEPTH_FIRST}")
  set(SM64DS_DIAG_EFFECTIVE_FACE_COUNT "${SM64DS_DIAG_FAR_DEPTH_COUNT}")
  if(SM64DS_DIAG_SUPPORT_AUTO)
    set(SM64DS_DIAG_EFFECTIVE_FACE_FIRST "0")
    set(SM64DS_DIAG_EFFECTIVE_FACE_COUNT "CASTLE_FACE_COUNT")
  endif()
  # Keep the engine module set in one place so every stage links the same
  # runtime responsibilities; each target adds only generated stage data.
  set(_sm64ds_stage_engine_sources
    engine/stage.c
    runtime/actors/actor.c runtime/actors/behaviors/actor_math.c runtime/actors/behaviors/boss.c runtime/actors/behaviors/star.c runtime/actors/behaviors/coin.c runtime/actors/behaviors/wanwan.c runtime/actors/behaviors/ironball.c
    runtime/actors/player_render.c runtime/actors/render.c runtime/actors/transform.c runtime/actors/system.c runtime/player/play.c runtime/player/swim.c runtime/player/climb.c
    runtime/world/collision.c
    runtime/camera/controller.c
    runtime/render/pose.c runtime/render/skinning.c runtime/render/shadow.c runtime/render/background.c runtime/render/bindings.c runtime/render/painter.c runtime/render/sky.c
    runtime/render/stage_assets.c runtime/render/stage_geometry.c runtime/render/stage_terrain.c
    runtime/render/support_order.c
    runtime/render/slave_chunks.c runtime/render/chunks.c
    runtime/render/diagnostics.c runtime/render/diagnostics_setup.c
    runtime/render/diagnostics/support.c runtime/render/diagnostics/pair.c
    runtime/render/diagnostics/geometric.c runtime/render/diagnostics/far.c
    runtime/ui/hud.c
    runtime/ui/dialogue.c
    runtime/ui/pause_menu.c
    runtime/stage/transition.c runtime/stage/warps.c runtime/stage/flow.c runtime/stage/session.c runtime/stage/profile.c runtime/stage/telemetry.c runtime/stage/frame_metrics.c runtime/stage/controls.c
    runtime/stage/props.c runtime/stage/rooms.c
    runtime/stage/simulation.c runtime/stage/stage_audio.c
    runtime/stage/doors.c runtime/stage/paintings.c
    runtime/stage/paintings/ripples.c runtime/stage/intro.c)
  # The painter's support-plane pass sits on top of a nearly full High WRAM
  # budget in Castle Grounds; size optimization keeps the extracted module
  # from consuming the Master stack reserve.
  set_source_files_properties(runtime/render/support_order.c PROPERTIES COMPILE_OPTIONS "-Os")
  # HUD/audio code stays size-optimized: BoB's High WRAM margin is thin.
  set_source_files_properties(runtime/ui/hud.c runtime/ui/dialogue.c runtime/stage/stage_audio.c
    PROPERTIES COMPILE_OPTIONS "-Os")
  set_source_files_properties(runtime/actors/behaviors/kuribo.c
    runtime/actors/behaviors/red_bombhei.c runtime/actors/behaviors/actor_math.c
    runtime/actors/behaviors/wanwan.c runtime/actors/behaviors/ironball.c
    runtime/actors/behaviors/boss.c runtime/actors/behaviors/bombhei.c
    runtime/actors/behaviors/pile.c runtime/actors/behaviors/cannon_shutter.c
    runtime/actors/behaviors/cannon.c runtime/actors/behaviors/waterbomb.c
    runtime/player/swim.c runtime/player/play.c runtime/stage/intro.c
    runtime/stage/interior.c runtime/stage/rooms.c runtime/stage/props.c
    runtime/camera/controller.c runtime/stage/simulation.c runtime/stage/transition.c
    runtime/actors/render.c runtime/actors/system.c runtime/render/background.c
    runtime/render/pose.c runtime/render/shadow.c runtime/render/sky.c
    runtime/render/slave_chunks.c runtime/render/painter.c runtime/world/collision.c
    PROPERTIES COMPILE_OPTIONS "-Os")
  set_source_files_properties(
    runtime/render/stage_assets.c runtime/render/stage_geometry.c runtime/render/stage_terrain.c
    runtime/stage/paintings/ripples.c
    runtime/stage/intro_runtime.c runtime/stage/intro_props.c
    runtime/actors/lakitu.c runtime/actors/player_render.c
    PROPERTIES COMPILE_OPTIONS "-Os")
  # The shared stage driver also runs close to the High-WRAM stack reserve;
  # size optimization keeps its orchestration and runtime capability checks
  # within the same memory gate across actor-heavy stages.
  set_source_files_properties(engine/stage.c PROPERTIES COMPILE_OPTIONS "-Os")
  function(sm64ds_select_stage_modules out_chunks out_tint out_layers out_plane
      has_chunks has_water_layers has_water_plane)
    if(has_chunks)
      set(_chunks runtime/render/stage_chunks.c)
    else()
      set(_chunks runtime/render/stage_chunks_stub.c)
    endif()
    if(has_water_layers)
      set(_tint runtime/world/water_tint.c)
      set(_layers runtime/render/water_layers.c)
    else()
      set(_tint runtime/world/water_tint_stub.c)
      set(_layers runtime/render/water_layers_stub.c)
    endif()
    if(has_water_plane)
      set(_plane runtime/stage/water_plane.c)
    else()
      set(_plane runtime/stage/water_plane_stub.c)
    endif()
    set(${out_chunks} "${_chunks}" PARENT_SCOPE)
    set(${out_tint} "${_tint}" PARENT_SCOPE)
    set(${out_layers} "${_layers}" PARENT_SCOPE)
    set(${out_plane} "${_plane}" PARENT_SCOPE)
  endfunction()
  # This dispatcher is deliberately small and stage-specialized by its
  # generated header. Favor code size here: several legacy stages have only
  # 32 KiB of High WRAM headroom, while chunk traversal is not the frame hot
  # path (projection and face rasterization are).
  set_source_files_properties(runtime/render/stage_chunks.c PROPERTIES
    COMPILE_OPTIONS "-Os")
  sm64ds_select_stage_modules(_castle_chunk_renderer _castle_water_tint
    _castle_water_layers _castle_water_plane "${SM64DS_CASTLE_CHUNKED}"
    "${SM64DS_CASTLE_WATER_LAYERS}" "${SM64DS_CASTLE_WATER_PLANE}")
  set(_castle_sources
    ${_sm64ds_stage_engine_sources}
    "${CMAKE_SOURCE_DIR}/${_castle_chunk_renderer}"
    "${CMAKE_SOURCE_DIR}/${_castle_water_tint}"
    "${CMAKE_SOURCE_DIR}/${_castle_water_layers}"
    "${CMAKE_SOURCE_DIR}/${_castle_water_plane}"
    "${SM64DS_GENERATED_DIR}/mario_preview.c"
    "${SM64DS_GENERATED_DIR}/stage_data.c"
    "${SM64DS_GENERATED_DIR}/mario_head.c")
  file(GLOB _castle_actor_sources "${SM64DS_GENERATED_DIR}/actor_*.c")
  list(APPEND _castle_sources ${_castle_actor_sources})
  # Outdoor stages use a VDP2 panorama; indoor stages have no sky asset.
  set(_castle_vdp2_sky 0)
  if(SM64DS_VDP2_SKY AND EXISTS "${SM64DS_GENERATED_DIR}/sky_panorama.c")
    set(_castle_vdp2_sky 1)
    list(APPEND _castle_sources "${SM64DS_GENERATED_DIR}/sky_panorama.c")
  endif()
  set(_castle_includes runtime src "${SM64DS_GENERATED_DIR}")
  if(EXISTS "${SM64DS_GENERATED_DIR}/lakitu_actor.h" AND NOT SM64DS_VISUAL_DIAGNOSTICS)
    list(APPEND _castle_sources
      runtime/actors/lakitu.c
      runtime/stage/intro_audio_stub.c runtime/stage/intro_runtime.c runtime/stage/intro_props.c
      "${SM64DS_GENERATED_DIR}/lakitu_actor.c"
      "${SM64DS_GENERATED_DIR}/warp_pipe.c"
      "${SM64DS_GENERATED_DIR}/castle_intro_sfx.c")
  else()
    list(APPEND _castle_sources runtime/stage/intro_runtime_stub.c)
  endif()
  if(SM64DS_INTRO_DIR AND EXISTS "${SM64DS_INTRO_DIR}/intro_audio_meta.h")
    list(APPEND _castle_includes "${SM64DS_INTRO_DIR}")
  endif()
  set(_castle_music 0)
  if(SM64DS_MUSIC_DIR AND EXISTS "${SM64DS_MUSIC_DIR}/stage_music_meta.h" AND EXISTS "${SM64DS_MUSIC_DIR}/MUSIC.BIN")
    set(_castle_music 1)
    list(APPEND _castle_includes "${SM64DS_MUSIC_DIR}")
  endif()
  set(_castle_sfx 0)
  if(SM64DS_MUSIC_DIR AND EXISTS "${SM64DS_MUSIC_DIR}/stage_sfx_meta.h" AND EXISTS "${SM64DS_MUSIC_DIR}/SFX.BIN")
    set(_castle_sfx 1)
    list(APPEND _castle_includes "${SM64DS_MUSIC_DIR}")
  endif()
  add_executable(sm64ds_castle ${_castle_sources})
  target_include_directories(sm64ds_castle PRIVATE ${_castle_includes})
  target_compile_definitions(sm64ds_castle PRIVATE
    SM64DS_CAMERA_STATE_LOW=1
    SM64DS_STAGE_MUSIC=${_castle_music}
    SM64DS_STAGE_SFX=${_castle_sfx}
    SM64DS_MUSIC_KEY_MACRO=STAGE_MUSIC_KEY_CASTLE_GROUNDS
    SM64DS_PROPS_WRAM_LOW=1
    SM64DS_VDP2_SKY=${_castle_vdp2_sky}
    SM64DS_VISUAL_DIAGNOSTICS=$<BOOL:${SM64DS_VISUAL_DIAGNOSTICS}>
    SM64DS_DIAG_OBJECTS=${SM64DS_DIAG_OBJECTS}
    SM64DS_DIAG_CLIP=${SM64DS_DIAG_CLIP}
    SM64DS_DIAG_FRAME=${SM64DS_DIAG_FRAME}
    SM64DS_DIAG_LIVE_ANIMATION=$<BOOL:${SM64DS_DIAG_LIVE_ANIMATION}>
    SM64DS_DIAG_GROUND_POSE=$<BOOL:${SM64DS_DIAG_GROUND_POSE}>
    SM64DS_DIAG_NO_CULL=$<BOOL:${SM64DS_DIAG_NO_CULL}>
    SM64DS_DIAG_SOLID=$<BOOL:${SM64DS_DIAG_SOLID}>
    SM64DS_DIAG_FACE_IDS=$<BOOL:${SM64DS_DIAG_FACE_IDS}>
    SM64DS_DIAG_CASTLE_FACE_IDS=$<BOOL:${SM64DS_DIAG_CASTLE_FACE_IDS}>
    SM64DS_DIAG_CASTLE_FALLBACK_COLOR=$<BOOL:${SM64DS_DIAG_CASTLE_FALLBACK_COLOR}>
    SM64DS_DIAG_FIXED_CAMERA=$<BOOL:${SM64DS_DIAG_FIXED_CAMERA}>
    SM64DS_DIAG_OVERRIDE_PLAYER_Y=$<BOOL:${SM64DS_DIAG_OVERRIDE_PLAYER_Y}>
    SM64DS_DIAG_PLAYER_Y=${SM64DS_DIAG_PLAYER_Y}
    SM64DS_DIAG_ORBIT_PLAYER=$<BOOL:${SM64DS_DIAG_ORBIT_PLAYER}>
    SM64DS_DIAG_FAR_DEPTH_FIRST=${SM64DS_DIAG_EFFECTIVE_FACE_FIRST}
    SM64DS_DIAG_FAR_DEPTH_COUNT=${SM64DS_DIAG_EFFECTIVE_FACE_COUNT}
    SM64DS_DIAG_GEOMETRIC_DEPTH=$<BOOL:${SM64DS_DIAG_GEOMETRIC_DEPTH}>
    SM64DS_DIAG_PAIR_DEPTH=$<BOOL:${SM64DS_DIAG_PAIR_DEPTH}>
    SM64DS_DIAG_SUPPORT_DEPTH=$<BOOL:${SM64DS_DIAG_SUPPORT_DEPTH}>
    SM64DS_DIAG_SUPPORT_GUARD=$<BOOL:${SM64DS_DIAG_SUPPORT_GUARD}>
    SM64DS_DIAG_SUPPORT_AUTO=$<BOOL:${SM64DS_DIAG_SUPPORT_AUTO}>
    SM64DS_DIAG_SLOPED_SUPPORT=$<BOOL:${SM64DS_DIAG_SLOPED_SUPPORT}>
    SM64DS_DIAG_WALL_FIXTURE=$<BOOL:${SM64DS_DIAG_WALL_FIXTURE}>
    SM64DS_DIAG_WALL_PARTIAL=$<BOOL:${SM64DS_DIAG_WALL_PARTIAL}>
    SM64DS_DIAG_ABSOLUTE_CAMERA=$<BOOL:${SM64DS_DIAG_ABSOLUTE_CAMERA}>
    SM64DS_DIAG_DS_ASPECT=$<BOOL:${SM64DS_DIAG_DS_ASPECT}>
    SM64DS_DIAG_SHOW_UI=$<BOOL:${SM64DS_DIAG_SHOW_UI}>
    SM64DS_DIAG_X=${SM64DS_DIAG_X}
    SM64DS_DIAG_Z=${SM64DS_DIAG_Z}
    SM64DS_DIAG_CAMERA_X=${SM64DS_DIAG_CAMERA_X}
    SM64DS_DIAG_CAMERA_Y=${SM64DS_DIAG_CAMERA_Y}
    SM64DS_DIAG_CAMERA_Z=${SM64DS_DIAG_CAMERA_Z}
    SM64DS_DIAG_TARGET_X=${SM64DS_DIAG_TARGET_X}
    SM64DS_DIAG_TARGET_Y=${SM64DS_DIAG_TARGET_Y}
    SM64DS_DIAG_TARGET_Z=${SM64DS_DIAG_TARGET_Z}
    SM64DS_DIAG_CAMERA_DISTANCE=${SM64DS_DIAG_CAMERA_DISTANCE}
    SM64DS_DIAG_FACING=${SM64DS_DIAG_FACING}
    SM64DS_DIAG_FOV_Y=${SM64DS_DIAG_FOV_Y}
    SM64DS_DIAG_FLOOR_CEILING=${SM64DS_DIAG_FLOOR_CEILING}
    SM64DS_DIAG_YAW=${SM64DS_DIAG_YAW}
    SM64DS_DIAG_CLOSE_CAMERA=$<BOOL:${SM64DS_DIAG_CLOSE_CAMERA}>)
  target_link_libraries(sm64ds_castle PRIVATE LibSaturn::Saturn)
  libsaturn_configure_executable(sm64ds_castle)
  libsaturn_add_binary(sm64ds_castle)
  set(_castle_disc_root_files "")
  if(_castle_music)
    list(APPEND _castle_disc_root_files "${SM64DS_MUSIC_DIR}/MUSIC.BIN")
  endif()
  if(_castle_sfx)
    list(APPEND _castle_disc_root_files "${SM64DS_MUSIC_DIR}/SFX.BIN")
  endif()
  set(_castle_disc_deps "")
  # Generic stage: prepare_castle.py --stage <name> output in <dir>.
  function(sm64ds_add_stage target dir bin camera_low has_chunks has_water_layers has_water_plane music_key)
    sm64ds_select_stage_modules(_stage_chunk_renderer _stage_water_tint
      _stage_water_layers _stage_water_plane "${has_chunks}"
      "${has_water_layers}" "${has_water_plane}")
    set(_src ${_sm64ds_stage_engine_sources}
      "${CMAKE_SOURCE_DIR}/${_stage_chunk_renderer}"
      "${CMAKE_SOURCE_DIR}/${_stage_water_tint}"
      "${CMAKE_SOURCE_DIR}/${_stage_water_layers}"
      "${CMAKE_SOURCE_DIR}/${_stage_water_plane}"
      "${dir}/mario_preview.c" "${dir}/stage_data.c" "${dir}/mario_head.c")
    set(_sky 0)
    if(SM64DS_VDP2_SKY AND EXISTS "${dir}/sky_panorama.c")
      set(_sky 1)
      list(APPEND _src "${dir}/sky_panorama.c")
    endif()
    file(GLOB _actor_src "${dir}/actor_*.c")
    list(APPEND _src ${_actor_src})
    if(EXISTS "${dir}/lakitu_actor.h")
      list(APPEND _src
        runtime/actors/lakitu.c
        runtime/stage/intro_audio_stub.c runtime/stage/intro_runtime.c runtime/stage/intro_props.c
        "${dir}/lakitu_actor.c" "${dir}/warp_pipe.c" "${dir}/castle_intro_sfx.c")
    else()
      list(APPEND _src runtime/stage/intro_runtime_stub.c)
    endif()
    if(EXISTS "${dir}/actor_bombhei.c")
      list(APPEND _src runtime/actors/behaviors/bombhei.c)
    endif()
    if(EXISTS "${dir}/actor_kuribo.c")
      list(APPEND _src runtime/actors/behaviors/kuribo.c)
    endif()
    if(EXISTS "${dir}/actor_red_bombhei.c")
      list(APPEND _src runtime/actors/behaviors/red_bombhei.c)
    endif()
    if(EXISTS "${dir}/actor_pile.c")
      list(APPEND _src runtime/actors/behaviors/pile.c)
    endif()
    if(EXISTS "${dir}/actor_cannon_shutter.c")
      list(APPEND _src runtime/actors/behaviors/cannon_shutter.c)
    endif()
    if(EXISTS "${dir}/actor_cannon.c")
      list(APPEND _src runtime/actors/behaviors/cannon.c)
    endif()
    if(EXISTS "${dir}/actor_waterbomb.c")
      list(APPEND _src runtime/actors/behaviors/waterbomb.c)
    endif()
    add_executable(${target} ${_src})
    target_include_directories(${target} PRIVATE runtime src "${dir}")
    set(_stage_music 0)
    set(_stage_music_macro "STAGE_MUSIC_KEY_GROUNDS")
    set(_stage_disc_root_files "")
    if(NOT music_key STREQUAL "off" AND SM64DS_MUSIC_DIR AND
       EXISTS "${SM64DS_MUSIC_DIR}/stage_music_meta.h" AND
       EXISTS "${SM64DS_MUSIC_DIR}/MUSIC.BIN")
      string(TOUPPER "${music_key}" _music_upper)
      set(_stage_music 1)
      set(_stage_music_macro "STAGE_MUSIC_KEY_${_music_upper}")
      target_include_directories(${target} PRIVATE "${SM64DS_MUSIC_DIR}")
      set(_stage_disc_root_files "${SM64DS_MUSIC_DIR}/MUSIC.BIN")
    endif()
    # SFX share the sequencer buffers, so they only accompany music here
    # (JRB has neither until its buffers fit; see stage_table.py).
    set(_stage_sfx 0)
    if(_stage_music AND SM64DS_MUSIC_DIR AND
       EXISTS "${SM64DS_MUSIC_DIR}/stage_sfx_meta.h" AND
       EXISTS "${SM64DS_MUSIC_DIR}/SFX.BIN")
      set(_stage_sfx 1)
      target_include_directories(${target} PRIVATE "${SM64DS_MUSIC_DIR}")
      list(APPEND _stage_disc_root_files "${SM64DS_MUSIC_DIR}/SFX.BIN")
    endif()
    target_compile_definitions(${target} PRIVATE SM64DS_VDP2_SKY=${_sky}
      SM64DS_VISUAL_DIAGNOSTICS=0 SM64DS_DIAG_SHOW_UI=0
      SM64DS_STAGE_MUSIC=${_stage_music} SM64DS_STAGE_SFX=${_stage_sfx}
      SM64DS_MUSIC_KEY_MACRO=${_stage_music_macro})
    if(camera_low)
      target_compile_definitions(${target} PRIVATE SM64DS_CAMERA_STATE_LOW=1)
    endif()
    target_link_libraries(${target} PRIVATE LibSaturn::Saturn)
    libsaturn_configure_executable(${target})
    libsaturn_add_binary(${target})
    # BoB carries the boss/chomp/iron-ball/pile/cannon ports and the
    # dialogue text table; its High WRAM gate is 18432 instead of
    # 32768. Measured Master stack watermark on BoB (buddy-talk pad)
    # and the boss variant (boss pad) is 3552 B (2026-12-15, lowest
    # written byte in the free region, dialogue included), so at this
    # gate the stack (linker reserve 16 KiB + 2 KiB) still has >4.6x
    # the measured usage below the reserve floor.
    set(_min_free_hwram 32768)
    if(target STREQUAL "sm64ds_bob" OR target STREQUAL "sm64ds_bob_boss")
      set(_min_free_hwram 18432)
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND python3 "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_stage_budget.py"
        "$<TARGET_FILE:${target}>" --min-free-hwram ${_min_free_hwram}
      COMMENT "Checking ${target} WRAM budget" VERBATIM)
    if(_stage_disc_root_files)
      libsaturn_add_disc(${target} NAME ${target} ROOT_FILES ${_stage_disc_root_files})
    else()
      libsaturn_add_disc(${target} NAME ${target})
    endif()
    set(_bin "${CMAKE_CURRENT_BINARY_DIR}/${bin}")
    add_custom_command(OUTPUT "${_bin}"
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_BINARY_DIR}/${target}.app.bin" "${_bin}"
      DEPENDS ${target} VERBATIM)
    add_custom_target(${target}_stage_bin DEPENDS "${_bin}")
  endfunction()
  if(SM64DS_STAGE_MANIFEST AND EXISTS "${SM64DS_STAGE_MANIFEST}")
    list(LENGTH SM64DS_ENABLED_STAGE_NAMES _stage_count)
    foreach(_rows IN ITEMS SM64DS_ENABLED_STAGE_TARGETS SM64DS_ENABLED_STAGE_BINS
                           SM64DS_ENABLED_STAGE_DIRS SM64DS_ENABLED_STAGE_CAMERA_LOW
                           SM64DS_ENABLED_STAGE_CHUNKED SM64DS_ENABLED_STAGE_WATER_LAYERS
                           SM64DS_ENABLED_STAGE_WATER_PLANE SM64DS_ENABLED_STAGE_MUSIC)
      list(LENGTH ${_rows} _row_count)
      if(NOT _row_count EQUAL _stage_count)
        message(FATAL_ERROR "Stage manifest lists must have the same number of rows")
      endif()
    endforeach()
    if(_stage_count GREATER 0)
      math(EXPR _stage_last "${_stage_count}-1")
      foreach(_index RANGE 0 ${_stage_last})
        list(GET SM64DS_ENABLED_STAGE_NAMES ${_index} _stage_name)
        list(GET SM64DS_ENABLED_STAGE_TARGETS ${_index} _stage_target)
        list(GET SM64DS_ENABLED_STAGE_BINS ${_index} _stage_bin)
        list(GET SM64DS_ENABLED_STAGE_DIRS ${_index} _stage_dir)
        list(GET SM64DS_ENABLED_STAGE_CAMERA_LOW ${_index} _camera_low)
        list(GET SM64DS_ENABLED_STAGE_CHUNKED ${_index} _stage_chunks)
        list(GET SM64DS_ENABLED_STAGE_WATER_LAYERS ${_index} _stage_water_layers)
        list(GET SM64DS_ENABLED_STAGE_WATER_PLANE ${_index} _stage_water_plane)
        list(GET SM64DS_ENABLED_STAGE_MUSIC ${_index} _stage_music_key)
        get_filename_component(_stage_dir "${_stage_dir}" ABSOLUTE
          BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        if(EXISTS "${_stage_dir}/stage_data.c")
          sm64ds_add_stage(${_stage_target} "${_stage_dir}" ${_stage_bin} ${_camera_low}
            ${_stage_chunks} ${_stage_water_layers} ${_stage_water_plane} ${_stage_music_key})
          list(APPEND _castle_disc_root_files "${CMAKE_CURRENT_BINARY_DIR}/${_stage_bin}")
          list(APPEND _castle_disc_deps ${_stage_target}_stage_bin)
        else()
          message(STATUS "Skipping enabled stage ${_stage_name}: ${_stage_dir}/stage_data.c is missing")
        endif()
      endforeach()
    endif()
  endif()
  if(SM64DS_BOB_BOSS_DIR AND EXISTS "${SM64DS_BOB_BOSS_DIR}/stage_data.c")
    # Same course, Mario spawns at the summit: a short route to the boss.
    list(FIND SM64DS_ENABLED_STAGE_NAMES "bombhei_map" _bob_stage_index)
    if(_bob_stage_index LESS 0)
      message(FATAL_ERROR "The optional BoB boss target requires bombhei_map in the stage manifest")
    endif()
    list(GET SM64DS_ENABLED_STAGE_CAMERA_LOW ${_bob_stage_index} _bob_camera_low)
    list(GET SM64DS_ENABLED_STAGE_CHUNKED ${_bob_stage_index} _bob_chunks)
    list(GET SM64DS_ENABLED_STAGE_WATER_LAYERS ${_bob_stage_index} _bob_water_layers)
    list(GET SM64DS_ENABLED_STAGE_WATER_PLANE ${_bob_stage_index} _bob_water_plane)
    sm64ds_add_stage(sm64ds_bob_boss "${SM64DS_BOB_BOSS_DIR}" BOSS.BIN
      ${_bob_camera_low} ${_bob_chunks} ${_bob_water_layers} ${_bob_water_plane} boss)
    list(APPEND _castle_disc_root_files "${CMAKE_CURRENT_BINARY_DIR}/BOSS.BIN")
    list(APPEND _castle_disc_deps sm64ds_bob_boss_stage_bin)
  endif()
  if(SM64DS_INTRO_DIR AND EXISTS "${SM64DS_INTRO_DIR}/mario_face.c")
    # Ship LibSaturn's small Cinepak logo movie as a CD file. The intro player
    # streams it before entering the existing SM64DS splash/title sequence.
    find_file(SM64DS_LIBSATURN_INTRO_MOVIE libsaturn_intro.mov
      HINTS
        "${LibSaturn_DIR}/../../../share/libsaturn/assets/movies"
        "${CMAKE_SOURCE_DIR}/../lib-saturn/assets/movies")
    set(_intro_movie "")
    if(SM64DS_LIBSATURN_INTRO_MOVIE)
      set(_intro_movie "${CMAKE_CURRENT_BINARY_DIR}/LSINTRO.MOV")
      add_custom_command(OUTPUT "${_intro_movie}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
          "${SM64DS_LIBSATURN_INTRO_MOVIE}" "${_intro_movie}"
        DEPENDS "${SM64DS_LIBSATURN_INTRO_MOVIE}"
        COMMENT "Staging LibSaturn intro movie for the Saturn disc"
        VERBATIM)
      add_custom_target(sm64ds_intro_movie DEPENDS "${_intro_movie}")
      list(APPEND _castle_disc_root_files "${_intro_movie}")
      list(APPEND _castle_disc_deps sm64ds_intro_movie)
    endif()

    add_executable(sm64ds_intro
      src/intro.c
      runtime/render/pose.c
      runtime/render/background.c
      "${SM64DS_INTRO_DIR}/mario_face.c"
      "${SM64DS_INTRO_DIR}/yoshi_face.c"
      "${SM64DS_INTRO_DIR}/intro_star.c"
      "${SM64DS_INTRO_DIR}/peach_actor.c"
      "${SM64DS_INTRO_DIR}/intro_2d.c"
      "${SM64DS_INTRO_DIR}/intro_audio.c")
    target_include_directories(sm64ds_intro PRIVATE runtime "${SM64DS_INTRO_DIR}")
    if(_intro_movie)
      target_compile_definitions(sm64ds_intro PRIVATE SM64DS_HAS_LIBSATURN_INTRO_MOVIE=1)
    endif()
    target_link_libraries(sm64ds_intro PRIVATE LibSaturn::Saturn)
    libsaturn_configure_executable(sm64ds_intro)
    libsaturn_add_binary(sm64ds_intro)

    set(_intro_audio_dir "${SM64DS_INTRO_DIR}/disc_audio")
    set(_ext_bin "${CMAKE_CURRENT_BINARY_DIR}/EXT.BIN")
    add_custom_command(OUTPUT "${_ext_bin}"
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_BINARY_DIR}/sm64ds_castle.app.bin" "${_ext_bin}"
      DEPENDS sm64ds_castle
      COMMENT "Staging EXT.BIN for multi-stage Saturn disc"
      VERBATIM)
    add_custom_target(sm64ds_stage_desc_ext DEPENDS "${_ext_bin}")

    # Direct Castle Grounds disc for isolated testing (0.BIN = sm64ds_castle)
    libsaturn_add_disc(sm64ds_castle NAME sm64ds_castle_direct
      ROOT_FILES ${_castle_disc_root_files}
      ROOT_DIRS "${_intro_audio_dir}"
      DEPENDS ${_castle_disc_deps})

    # Full unified boot-to-gameplay disc (0.BIN = intro -> EXT.BIN <-> C1F.BIN + AUDIO/*.ADX)
    libsaturn_add_disc(sm64ds_intro NAME sm64ds_castle
      ROOT_FILES "${_ext_bin}" ${_castle_disc_root_files}
      ROOT_DIRS "${_intro_audio_dir}"
      DEPENDS sm64ds_stage_desc_ext ${_castle_disc_deps})
  else()
    libsaturn_add_disc(sm64ds_castle NAME sm64ds_castle
      ROOT_FILES ${_castle_disc_root_files}
      DEPENDS ${_castle_disc_deps})
  endif()
endif()
