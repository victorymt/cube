#!/usr/bin/env bash
set -euo pipefail

game_binary=$(realpath "${1:-build/normal/voxelcraft}")
if [[ -z "${HYPRLAND_INSTANCE_SIGNATURE:-}" || -z "${WAYLAND_DISPLAY:-}" ||
      -z "${XDG_RUNTIME_DIR:-}" || ! -S "${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}" ]]; then
    echo 'an active Hyprland/Wayland session is required' >&2
    exit 2
fi
runtime_dir=$(mktemp -d "${TMPDIR:-/tmp}/voxelcraft-topology-v31.XXXXXX")
ln -s "$(pwd)/assets" "$runtime_dir/assets"
printf 'topology V32 replay artifacts: %s\n' "$runtime_dir"
command_timeout=${TOPOLOGY_E2E_TIMEOUT:-120}
printf 'assert settings.autosave == false\n' > "$runtime_dir/start.dsl"
coproc GAME_PROCESS {
    cd "$runtime_dir"
    exec env -u LIBGL_ALWAYS_SOFTWARE "$game_binary" --debug-stdin \
        --debug-script "$runtime_dir/start.dsl" --debug-resolution=640x480 2>&1
}
game_pid=$GAME_PROCESS_PID
exec {game_output}<&"${GAME_PROCESS[0]}"
exec {game_input}>&"${GAME_PROCESS[1]}"
cleanup() {
    if kill -0 "$game_pid" 2>/dev/null; then
        kill "$game_pid" 2>/dev/null || true
        wait "$game_pid" 2>/dev/null || true
    fi
}
trap cleanup EXIT
debug_protocol_log="$runtime_dir/replies.log"
source tests/debug_stdin_protocol.sh
wait_for_reply '^DEBUG_CONTROL ready '
wait_for_reply '^DEBUG_SCRIPT complete source='
run_command() {
    send_command "$1"
    wait_for_reply '^DEBUG_SCRIPT complete source=stdin$'
}
save_world() {
    send_command save
    wait_for_reply '^DEBUG_CONTROL save result=Saved map '
    wait_for_reply '^DEBUG_SCRIPT complete source=stdin$'
}
load_world() {
    send_command load
    wait_for_reply '^DEBUG_CONTROL load result=Loaded '
    wait_for_reply '^DEBUG_SCRIPT complete source=stdin$'
}
reject_load() {
    send_command load
    wait_for_reply "^DEBUG_CONTROL load result=Load failed: $1"
    wait_for_reply '^DEBUG_SCRIPT error source=stdin .*code=callback .*load_failed$'
}
run_command 'start'
run_command 'pause on'
run_command 'assert world.surface_topology == "cube-grid" && world.surface_topology_version == 2'
run_command 'teleport 4 200 8 0 0'
run_command 'wait until stream.surface_ready timeout 2400'
run_command 'look 0 -1.0'
run_command 'wait until render.coverage.main_visible_sections > 0 timeout 120'
# A fresh normal Homeworld must stream through the cube coverage path without
# first running the explicit debug activation command.
run_command 'assert stream.cube.active == true'
run_command 'assert stream.cube.available == true && stream.cube.local_terrain_ready'
run_command 'assert stream.cube.requested > 0 && stream.cube.admitted > 0'
run_command 'assert stream.cube.target_lod_ready >= 0 && stream.cube.target_lod_missing_sections >= 0'
run_command 'assert render.coverage.observation_sequence > 0'
run_command 'assert stream.cube.observation_sequence == render.coverage.observation_sequence'
run_command 'assert render.coverage.admitted == stream.cube.admitted'
run_command 'assert render.coverage.main_candidate_sections >= render.coverage.main_visible_sections'
run_command 'assert render.coverage.main_drawn_sections > 0'
run_command 'assert render.coverage.shadow_candidate_sections >= render.coverage.shadow_visible_sections'
run_command 'flora near 64'
run_command 'assert flora.near_active && flora.near_count >= 0'
run_command 'render pick 320 240'
run_command 'assert render.pick.active && render.pick.screen == vec3(320,240,0) && render.pick.distance >= -1'
run_command 'block set 4 200 8 Glass'
run_command 'let home_pose = player.position'
save_world
cp "$runtime_dir/voxelcraft_save.txt" "$runtime_dir/home.save"
run_command 'teleport 20 200 20 0 0'
load_world
run_command 'assert player.position == home_pose && world.dimension == "home"'
run_command 'assert world.surface_topology == "cube-grid" && world.surface_topology_version == 2'

# The planet checkpoint must retain this edited Homeworld sample, even when
# the corrupt Homeworld stream has already installed an empty sample.
run_command 'render subvoxel on'
run_command 'render subvoxel carve 27 0 -2 43 8 2'
run_command 'surface debug planet temperate 991'
run_command 'assert world.surface_topology == "legacy-map" && world.surface_topology_version == 1'
run_command 'assert world.cube_cell == vec3(-1,-1,-1)'
run_command 'teleport 40 200 50 0 0'
run_command 'stream wait 1200'
run_command 'block set 40 200 55 Brick'
run_command 'let planet_pose = player.position'
run_command 'let planet_body = world.surface_body'
save_world
run_command 'surface debug home'
load_world
run_command 'assert world.dimension == "planet" && world.surface_body == planet_body && player.position == planet_pose'
# Produce byte fixtures without asking the game to generate unsupported saves.
save_world
cp "$runtime_dir/voxelcraft_save.txt" "$runtime_dir/planet.save"
python3 - "$runtime_dir" <<'PY'
from pathlib import Path
import struct, sys
p = Path(sys.argv[1])
data = (p / 'planet.save').read_bytes()
assert data[:19] == b'VOXELCRAFT_SAVE_V32'
assert data[19:27] == b'TOPOL002'
offset = data.rindex(b'SUBVOX01')
assert struct.unpack_from('<I', data, offset + 8)[0] == 1
assert struct.unpack_from('<I', data, offset + 28)[0] == 512
bad = bytearray(data)
bad[offset+36:offset+40] = bad[offset+32:offset+36]
(p / 'duplicate.save').write_bytes(bad)
assert struct.unpack_from('<4I', data, 27) == (2, 2, 1, 1)
for version in range(18, 32):
    (p / f'v{version}.save').write_bytes(f'VOXELCRAFT_SAVE_V{version}'.encode() + data[43:])
for name, offset, value in [('unknown', 35, 99), ('version', 39, 2), ('v1-cube', 31, 1),
                            ('legacy-home', 27, 1)]:
    buf = bytearray(data)
    struct.pack_into('<I', buf, offset, value)
    if name == 'legacy-home': struct.pack_into('<I', buf, 31, 1)
    (p / f'{name}.save').write_bytes(buf)
(p / 'truncated.save').write_bytes(data[:35])
(p / 'late.save').write_bytes((p / 'home.save').read_bytes()[:-1])
PY
for version in {18..31}; do
    cp "$runtime_dir/v${version}.save" "$runtime_dir/voxelcraft_save.txt"
    reject_load 'unsupported save format\.'
    cmp "$runtime_dir/v${version}.save" "$runtime_dir/voxelcraft_save.txt"
done
for case in unknown version v1-cube truncated; do
    cp "$runtime_dir/$case.save" "$runtime_dir/voxelcraft_save.txt"
    reject_load '(unknown surface topology|topology metadata)'
    cmp "$runtime_dir/$case.save" "$runtime_dir/voxelcraft_save.txt"
done
cp "$runtime_dir/legacy-home.save" "$runtime_dir/voxelcraft_save.txt"
reject_load 'surface topology policy is not installable\.'
cmp "$runtime_dir/legacy-home.save" "$runtime_dir/voxelcraft_save.txt"
run_command 'assert world.dimension == "planet" && world.surface_body == planet_body && player.position == planet_pose'
run_command 'assert world.surface_topology == "legacy-map" && world.surface_topology_version == 1'
save_world
cmp "$runtime_dir/planet.save" "$runtime_dir/voxelcraft_save.txt"
cp "$runtime_dir/duplicate.save" "$runtime_dir/voxelcraft_save.txt"
reject_load 'subvoxel edits are corrupted\.'
save_world
cmp "$runtime_dir/planet.save" "$runtime_dir/voxelcraft_save.txt"
# This file passes preflight, restores Home subsystems, then fails at the trailer.
# The transaction must restore the live planet and both bodies' edit records.
cp "$runtime_dir/late.save" "$runtime_dir/voxelcraft_save.txt"
reject_load 'collected material fractions are corrupted\.'
run_command 'assert world.dimension == "planet" && world.surface_body == planet_body && player.position == planet_pose'
run_command 'assert world.surface_topology == "legacy-map" && world.surface_topology_version == 1'
save_world
cmp "$runtime_dir/planet.save" "$runtime_dir/voxelcraft_save.txt"
run_command 'stream wait 1200'
send_command 'block set 40 200 55 Brick'
wait_for_reply '^DEBUG_CONTROL block set ok .*previous_name="Brick"'
run_command 'surface debug home'
run_command 'assert world.surface_topology == "cube-grid" && world.surface_topology_version == 2'
run_command 'wait until stream.cube.active timeout 1800'
run_command 'teleport 4 200 8 0 0'
run_command 'wait until stream.surface_ready timeout 1800'
send_command 'block set 4 200 8 Glass'
wait_for_reply '^DEBUG_CONTROL block set ok .*previous_name="Glass"'
# Normal gameplay ascent provides a non-surface save without a topology switch.
run_command 'teleport 0 400100 0 0 0'
run_command 'pause off'
run_command 'wait until world.dimension == "space" timeout 600'
run_command 'pause on'
run_command 'assert world.surface_topology == "none" && world.surface_topology_version == 0'
run_command 'assert world.cube_cell == vec3(-1,-1,-1)'
save_world
load_world
run_command 'assert world.dimension == "space" && world.surface_topology == "none" && world.surface_topology_version == 0'
run_command 'surface debug home'
run_command 'assert world.surface_topology == "cube-grid" && world.surface_topology_version == 2'
# The paused flight has runtime-only controls. A valid save plus one byte
# must preserve them on rollback. Loading the valid file must apply its brake.
run_command 'teleport 0 1800 0 0 0'
run_command 'marker add 0 900 amber North Gate'
run_command 'marker target 1'
run_command 'ship begin'
run_command 'ship loadout laden'
run_command 'ship autopilot on'
run_command 'assert ship.autopilot.active && ship.loadout == "laden" && !ship.braking'
save_world
cp "$runtime_dir/voxelcraft_save.txt" "$runtime_dir/flight.save"
printf '!' >> "$runtime_dir/voxelcraft_save.txt"
reject_load 'save file has trailing data\.'
run_command 'assert ship.autopilot.active && ship.loadout == "laden" && !ship.braking'
cp "$runtime_dir/flight.save" "$runtime_dir/voxelcraft_save.txt"
load_world
run_command 'assert ship.driving && !ship.autopilot.active && ship.loadout == "explorer" && ship.braking'
send_command 'exit 0'
wait_for_reply '^DEBUG_SCRIPT exit code=0$'
wait "$game_pid"
printf '%s\n' 'topology V32 replay passed: round trips, retired/unsupported headers, late rollback, non-surface save'
