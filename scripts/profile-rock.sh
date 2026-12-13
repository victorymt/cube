#!/usr/bin/env bash
# Run from repo root. An empty output directory outside the checkout keeps indexers quiet.
set -euo pipefail
out=${1:?output directory required}
mkdir -p "$out"
if [[ -n $(ls -A -- "$out") ]]; then
    echo "Use an empty directory to avoid mixing runs" >&2
    exit 2
fi
sha256sum build/normal/voxelcraft > "$out/binary.sha256"
git rev-parse HEAD > "$out/revision"
paths=(v8 mesh16 dda16 mesh32 dda32)
for scene in walk overlap coast-timed overlap-timed; do
    for run in 1 2 3; do
        for i in {0..4}; do
            path=${paths[$(((i+2*(run-1))%5))]}
            dest=$out/$scene/$path/run$run
            base=docs/visual/pine-bay-rock.dsl
            view=final
            [[ $scene == *-timed ]] && view=timed
            setup=''
            motion=''
            case $scene in
                walk)
                    rock='209.35 109.85 344 3 1'
                    motion=$'let move = debug.frame + 118\nwait until debug.frame >= move timeout 180\ninput 1 0 0 1 600'
                    ;;
                overlap*)
                    setup=$'fly on\nteleport 210.85 109.8 350 3.141593 0\nwait until stream.cube.local_terrain_ready timeout 360'
                    rock='209.35 109.85 344 3 27'
                    ;;
                coast-timed)
                    base=docs/visual/pine-bay-rock-coast.dsl
                    rock='241.1 83.25 269.5 3 1'
                    ;;
            esac
            echo "$(date -Is) $scene $path $run"
            extra="$setup
render rock $path $view $rock
stream profile
$motion
wait until perf.report_written timeout 1800
assert render.window_isolated && stream.cube.local_terrain_ready && render.coverage.main_drawn_sections > 0
screenshot
render rock off"
            scripts/run-scene.sh --no-trace --scene-file "$base" --run-dir "$dest" --append-dsl "$extra" > /dev/null
            renderer=$(sed -n 's/^GAME_WINDOW mode=hidden backend=wayland framebuffer=1280x720 renderer=//p' "$dest/game.log")
            if [[ -z $renderer || $renderer =~ llvmpipe|softpipe|swrast || $renderer != "${device:-$renderer}" ]]; then
                echo "Unexpected renderer in $dest/game.log" >&2
                exit 1
            fi
            device=$renderer
            for field in window_mode=hidden warmup_frames=120 sample_frames=600 gpu_samples=600; do
                grep -qx "$field" "$dest/scene-perf.keyvalue" || {
                    echo "Missing $field in $dest/scene-perf.keyvalue" >&2
                    exit 1
                }
            done
            grep -q '^render.graphics_quality=Medium' "$dest"/screenshots/*.txt
            if [[ $view == timed ]]; then
                grep -q '^MICRO_TIMER samples=600 ' "$dest/game.log"

                # Preserve the collector output. Only the last line of the comparison copy comes from the GPU timestamps.
                mv "$dest/scene-perf.keyvalue" "$dest/scene-perf.original"
                cat "$dest/scene-perf.original" > "$dest/scene-perf.keyvalue"
                sed -n 's/^MICRO_TIMER samples=600 //p' "$dest/game.log" >> "$dest/scene-perf.keyvalue"
            fi
        done
    done
done
