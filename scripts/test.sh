#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
g++ -std=c++17 -Wall -Wextra -Werror -Ivendor tests/visual_camera_api_test.cpp -o build/visual_camera_api_test
./build/visual_camera_api_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/folia_protocol_test.cpp -o build/folia_protocol_test
./build/folia_protocol_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/cinematic_camera_test.cpp -o build/cinematic_camera_test
./build/cinematic_camera_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/cinematic_bird_test.cpp -o build/cinematic_bird_test
./build/cinematic_bird_test
g++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/afk_stability_test.cpp -o build/afk_stability_test
./build/afk_stability_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/core_test.cpp -o build/core_test
./build/core_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/api_fixture.cpp -o build/api_fixture
python3 tests/test_api_fixture.py
python3 tests/test_camera_analysis.py
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/world_camera_test.cpp -o build/world_camera_test
./build/world_camera_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/peak_style_test.cpp -o build/peak_style_test
./build/peak_style_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/settings_lifecycle_test.cpp -o build/settings_lifecycle_test
./build/settings_lifecycle_test
python3 tests/test_presets.py
g++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/lyric_lifecycle_test.cpp -o build/lyric_lifecycle_test
./build/lyric_lifecycle_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/component_layout_test.cpp -o build/component_layout_test
./build/component_layout_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/player_session_test.cpp -o build/player_session_test
./build/player_session_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/visible_animation_test.cpp -o build/visible_animation_test
./build/visible_animation_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/wall_panel_test.cpp -o build/wall_panel_test
./build/wall_panel_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/source_trace_test.cpp -o build/source_trace_test
./build/source_trace_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/wall_scene_test.cpp -o build/wall_scene_test
./build/wall_scene_test
g++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/hud_menu_policy_test.cpp -o build/hud_menu_policy_test
./build/hud_menu_policy_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/native_menu_test.cpp -o build/native_menu_test
./build/native_menu_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/menu_pages_test.cpp -o build/menu_pages_test
./build/menu_pages_test

python3 scripts/generate_menu_glyphs.py --check
g++ -std=c++17 -O2 -Isrc -Ivendor -Ivendor/imgui tests/menu_font_test.cpp vendor/imgui/imgui.cpp vendor/imgui/imgui_draw.cpp vendor/imgui/imgui_tables.cpp vendor/imgui/imgui_widgets.cpp -o build/menu_font_test
./build/menu_font_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/scene_attachment_test.cpp -o build/scene_attachment_test
./build/scene_attachment_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/source_entity_contract_test.cpp -o build/source_entity_contract_test
./build/source_entity_contract_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/source_entity_binding_test.cpp -o build/source_entity_binding_test
./build/source_entity_binding_test

# Optional replay input is generated from user DLLs, which are not redistributed.
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/source_entity_slot_replay.cpp -o build/source_entity_slot_replay

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/entity_follow_test.cpp -o build/entity_follow_test
./build/entity_follow_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/gnome_follow_test.cpp -o build/gnome_follow_test
./build/gnome_follow_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/entity_auto_motion_test.cpp -o build/entity_auto_motion_test
./build/entity_auto_motion_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/menu_visual_test.cpp -o build/menu_visual_test
./build/menu_visual_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/steam_progress_test.cpp -o build/steam_progress_test
./build/steam_progress_test
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/lx_control_driver.cpp -o build/lx_control_driver
python3 tests/test_lx_control_http.py

python3 tests/test_steam_lifecycle_boundary.py
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/media_protocol_test.cpp -o build/media_protocol_test
./build/media_protocol_test

g++ -std=c++17 -O2 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/netease_elog_test.cpp -o build/netease_elog_test
./build/netease_elog_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/auto_listening_test.cpp -o build/auto_listening_test
./build/auto_listening_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Itests -Isrc -Ivendor tests/network_isolation_test.cpp -o build/network_isolation_test
./build/network_isolation_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/visual_presets_test.cpp -o build/visual_presets_test
./build/visual_presets_test
python3 tests/test_visual_presets.py

python3 scripts/generate_factory_defaults.py --check
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/menu_navigation_test.cpp -o build/menu_navigation_test
./build/menu_navigation_test

# Game-thread and Present idle-demand policy.
g++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/runtime_demand_test.cpp -o build/runtime_demand_test
./build/runtime_demand_test
 g++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/glyph_atlas_test.cpp -o build/glyph_atlas_test
 ./build/glyph_atlas_test

g++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/cinematic_capture_cache_test.cpp -o build/cinematic_capture_cache_test
./build/cinematic_capture_cache_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/source_query_experiments_test.cpp -o build/source_query_experiments_test
./build/source_query_experiments_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/native_query_policy_test.cpp -o build/native_query_policy_test
./build/native_query_policy_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Ivendor tests/world_follow_motion_test.cpp -o build/world_follow_motion_test
./build/world_follow_motion_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/depth_calibration_test.cpp -o build/depth_calibration_test
./build/depth_calibration_test

g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/world_follow_convergence_test.cpp -o build/world_follow_convergence_test
./build/world_follow_convergence_test

# Native world stage geometry/primary-view policy (portable)
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/native_world_policy_test.cpp -o build/native_world_policy_test
./build/native_world_policy_test

# N4-A source-space glyph quad geometry and bounded transfer policy
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/native_world_geometry_test.cpp -o build/native_world_geometry_test
./build/native_world_geometry_test

# Source-ready glyph masks from exact GDI ARGB; transparent atlas border
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/native_world_bitmap_test.cpp -o build/native_world_bitmap_test
./build/native_world_bitmap_test

# Source-owned textured world panel atlas/mapping policy
g++ -std=c++17 -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc tests/native_world_mesh_policy_test.cpp -o build/native_world_mesh_policy_test
./build/native_world_mesh_policy_test
