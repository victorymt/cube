# 景观相关 7 个 commit 的 OCR 复核

范围 `cab9f763..c06d0190`（2026-11-29 22:00 → 2026-11-30 16:35），7 个 commit、81 个文件、+5,646/−592 行。OCR（`@alibaba-group/open-code-review@1.14.4`）对该范围 26 个文件产出 26 条评论，全部落在 16 个文件里：其中 `high` 2 条、`medium` 11 条、`low` 13 条。

本文不是 OCR 输出，而是逐条复核结果。每条给出判定与证据类型：**源码**（读代码即可确定）、**模块探针**（编译真实模块，跑真实输入统计）、**实机**（Hyprland 下的 debug DSL 场景）。所有探针都链接仓库内的真实归档，不使用替代实现。

判定分布：**成立 22 条**、**部分成立 3 条**（#9、#22、#23：机制成立但触发条件、量级或后果与原文不同）、**不成立 1 条**（#26）。另外在复核过程中发现 3 个 OCR 没有提到的问题，单列在最后。

## 优先处理

| 原评论 | 复核结论 | 核对方式与位置 |
|---|---|---|
| #25（high） | **成立。**机制完全正确：站点内所有语法共用同一原点，`ResolveFeatureConflicts` 只用 `ScopeOverlapsXZ` 判冲突、不看 Y（[cga_voxel.c:109](../../src/world/cga_voxel.c#L109)），第 1333 行又按 `SITE_HASH(grammarVersion)` 重排 id，于是并存候选里留下谁由哈希决定；地下井道从原点沿一个象限延伸、地牢 7×7 居中，XZ 上与房屋/院落必然重叠。原文“约有一半概率”也对得上，只是要分清两个口径。用真实规划器跑 8 种子 × 6 面整张站点格：<br>① 全格口径：本该有房屋的 12,043 个站点里 714 个被顶掉（5.93%）；<br>② 竞争口径：房屋门控与井道门控同时通过的 57,851 个站点，房屋存活 7,005 个（12.11%）；仅房屋门控通过的 19,103 个站点，房屋存活 4,643 个（24.30%）。两者之比 0.4984，即**一旦真有竞争者，房屋少掉 49.8%**，正是一半。<br>反向对照：仅井道门控通过的 79,976 个站点，井道 100% 存活（无竞争者）。古典院落 47 个候选无一丢失（院落门控与房屋互斥，房屋本来就不会与院落并存）。 | 模块探针 · [src/world/cga_voxel.c:109](../../src/world/cga_voxel.c#L109)、[src/world/cga_voxel.c:1333](../../src/world/cga_voxel.c#L1333) |
| #16（medium） | **成立，且已实机复现。**`stream profile` 把 `profiling` 记在 `game->streamAudit` 上，而 `GameStreamAuditStart()` 用整体赋值覆盖该结构体；门控只查 `active \|\| wait.active`。实机：`stream profile` 后执行 `stream audit 1`，再 `wait until render.vsync timeout 600` 超时 600 帧仍为 false；去掉 `stream audit` 的对照运行在同一场景、同一位置正常恢复 VSync 并以 0 退出。窗口会一直无 VSync、无帧率上限。 | 实机 · [src/app/game_stream_audit.c:512](../../src/app/game_stream_audit.c#L512)、[src/app/game_stream_audit.c:525](../../src/app/game_stream_audit.c#L525)、[src/app/game_debug_gate.c:107](../../src/app/game_debug_gate.c#L107) |
| #20、#21（medium） | **成立，两条都是“缺回复”且已实机确认。**`cell inspect address` 地址非法时只调 `BlockCommandError()`，不回复；`stream profile` 启动失败时只调 `GameDebugMarkCommandError()`，不回复。同一份 game.log 里 `cell inspect address 99 5000 5000 3` 只留下 DSL 的 `cell_inspect_invalid_address`、`DEBUG_CONTROL cell inspect` 计数为 0；重复 `stream profile` 只留下 `stream_profile_unavailable`，只有第一次成功那条有 `DEBUG_CONTROL` 回复。`--debug-stdin` 客户端会一直等到超时。 | 实机 · [src/app/game_debug_block.c:298](../../src/app/game_debug_block.c#L298)、[src/app/game_debug.c:637](../../src/app/game_debug.c#L637) |
| #17、#19（medium） | **成立，并给出量级。**分段 job 会重跑整套站点规划，Y 裁剪发生在规划之后。在最密的结构 chunk（face=0, u=195, v=78，16,760 次写入）实测单个 16 格高分段：结构 46.24 ms、树木 4.56 ms、地表覆盖 0.80 ms；整列一次生成 58.23 ms，而逐分段累计 212.64 ms（3.65 倍）。`TerrainCubeGenerateHomeCover` 每次无条件采样 1024 列再按分段丢弃，普通 chunk 上约 0.6–0.8 ms/分段 job。 | 模块探针 · [src/world/terrain_cube_structures.c:139](../../src/world/terrain_cube_structures.c#L139)、[src/world/terrain_cube_flora.c:258](../../src/world/terrain_cube_flora.c#L258) |
| #12（low） | **成立。**`cell inspect address` 的解析分支没有任何取值范围校验，而紧随其后的 `cell inspect X Y Z` 分支对三个坐标都做了 ±1000000 保护；非法值被静默写进 `debugControl`，靠下游契约兜底。实机非法地址确实只在下游被拒。`tests/test_debug_control.c` 的用例列表覆盖了 `stream audit`，但没有 `stream profile` 与 `cell inspect address`。 | 源码 + 实机 · [src/core/debug_control.c:244](../../src/core/debug_control.c#L244)、[src/core/debug_control.c:253](../../src/core/debug_control.c#L253) |
| #11（low） | **成立。**`echo "cube surface matrix passed: $case_count cases"` 在第 175 行先打印，第 180 行才执行 `cube_cga_seam` 场景；该场景既不在 `case_count`（脚本第 17 行要求恰好 31 个 case）也不进 `matrix-summary.tsv`，且没有传 `--timeout`，用的是 `run-scene.sh` 默认 180 秒，而矩阵本身用 `CUBE_MATRIX_E2E_TIMEOUT:-900`。 | 源码 · [tests/test_cube_surface_matrix_e2e.sh:175](../../tests/test_cube_surface_matrix_e2e.sh#L175)、[tests/test_cube_surface_matrix_e2e.sh:180](../../tests/test_cube_surface_matrix_e2e.sh#L180) |

## 逐条判定

### 规划与生成

| 评论 | 判定与证据 |
|---|---|
| #1（low）`cga_voxel.h:93` | **成立。**注释把采样坐标统称“cube site planner 中相对锚点的偏移”，但同一 `CgaTerrainSampleFn` 仍被旧路径使用，`DefaultHeightSample` 传的是世界地图坐标（[cga_voxel.c:1373](../../src/world/cga_voxel.c#L1373)、[cga_voxel.c:1405](../../src/world/cga_voxel.c#L1405)）。`CgaPlanCubeSite` 只有 X/Z 是站点相对，`scope.minY` 仍是绝对径向高度（`ground.height`、`8 + hash % 5`），消费方也按绝对径向 Y 处理。 |
| #2（low）`cga_voxel.h:119` | **成立。**`grep -rln CgaPlanCubeSite tests/` 无输出：分组哈希 lane、`allowComplex`/`allowRuins` 门控、id 排序取舍全部只靠 e2e 覆盖。 |
| #7（low）`cga_voxel.c:1319` | **成立。**`ExpandMineshaft` 用 `feature.anchorX * 64`、`ExpandDesertTemple` 用 `feature.anchorX * 128`，都不看 `feature.scope.minX/minZ`（[cga_voxel.c:354](../../src/world/cga_voxel.c#L354)、[cga_voxel.c:412](../../src/world/cga_voxel.c#L412)），而规划处传 `anchorX = anchorZ = 0`（第 1319、1330 行）。现在能对齐只因为 scope 恰以原点为基准。 |
| #8（low）`terrain.h:110` | **成立。**`TerrainHomeGroundCover` 内部 `MixSeed(Hash2DBits(...), seed)` 再混一次（[terrain.c:1775](../../src/world/terrain.c#L1775)），而两个调用方传入的 hash 已含种子：旧路径传 `HomeSurfaceHashAt()`（内部走 `HomeSurfaceHashAtSeed`），cube 路径传 `CubeFloraHash(root, 1327u, seed)`（[terrain.c:1901](../../src/world/terrain.c#L1901)、[terrain_cube_flora.c:279](../../src/world/terrain_cube_flora.c#L279)）。 |
| #23（medium）`terrain_cube_structures.c:139` | **部分成立。**“规划失败升级成整块 chunk 失败”的回退相比被删版本确实收紧了（旧版对 overflow 是 `return workspace.overflow`，见 `git show cab9f76:src/world/terrain_cube_chunk.c:124`），但触发条件在生产门控下不出现：95,256 个站点（4 个种子 × 6 面）`plan_failed=0`、`overflow=0`、`expand_failed=0`。属于容错性回退，不是当前的活 bug。 |
| #26（high）`terrain_cube_chunk.c:78` | **不成立（按原文）。**原文断言列路径下结构 op 落到“已存在未打底”的分段会使 `WriteStructureBlock` 返回 false、整块 chunk 反复失败，并会用整段 memcpy 覆盖树冠。实测都不发生：64,896 次整列生成 `failed=0`；4,320/4,320 分段方块数组与整列一致；只在含古典院落的站点上定向复检 2,391 个 chunk `chunks_with_fatal_write=0`；在整张站点格上复检 12,288 个 chunk 同样为 0。真实的生产顺序是 base → cover → trees → structures（[terrain_cube_chunk.c:98](../../src/world/terrain_cube_chunk.c#L98)、[terrain_cube_chunk.c:141](../../src/world/terrain_cube_chunk.c#L141)），结构写入前该分段要么已 resolved，要么不存在。原文描述的失败路径在代码上可达但从不触发；它指出的“已物化但未 resolved”现象确实存在，但成因和后果都不同，见下方新增发现 A。 |

### 网格与实例

| 评论 | 判定与证据 |
|---|---|
| #9（low）`chunks_cube_mesh.c:126` | **部分成立（未触发）。**`cubeNative` 转换失败时只 `continue`、不回报错误、实例保留面局部坐标这一代码事实成立（[chunks_cube_mesh.c:123](../../src/world/chunks_cube_mesh.c#L123)）。但实测 1,152 个 chunk、961 个含植物分段、13,771 个实例，`conversion_failed=0`；“被画到离原点上千格”这一后果未被观察到。 |
| #18（medium）`terrain_cube_structures.c:153` | **成立（缺校验，当前无错位）。**被删的 `WriteCubeStructureCell` 先用 `SurfaceCubeChunkAt` 并比对 key 才写（`git show cab9f76:src/world/terrain_cube_chunk.c:84-96`），新的 `WriteStructureBlock` 直接按 `cell.u % CHUNK_SIZE` 落盘（[terrain_cube_chunk.c:78](../../src/world/terrain_cube_chunk.c#L78)）。不过整张站点格回放 123,361 次写入、607 个有写入的 chunk，`foreign=0`，说明当前展开基没有 off-by-one。守卫缺失属实的风险项，不是现网错位。 |

### 覆盖物与装饰

| 评论 | 判定与证据 |
|---|---|
| #19（medium）`terrain_cube_flora.c:258` | **成立，量级偏小。**确实对 1024 列无条件 `TerrainCubeSampleColumn` 之后才按 `SurfaceSectionYFromBlockY` 丢弃（第 258–269 行）。实测普通 chunk 0.56–0.80 ms/分段 job；最密结构 chunk 上 0.80 ms，远小于同期结构规划的 46.24 ms。值得合并，但不是主要成本。 |
| — 覆盖正确性 | 顺带复核了这条改动本身的目标：13,824 个 chunk、163,325 株植物，`over_water=0`，没有把植物放进水里；该 commit 自带的 `TestGeneratedHomeCover` 夹具通过，`test_cube_generation` / `test_cga_voxel` 在 HEAD 重编重跑均通过。 |

### 性能与度量

| 评论 | 判定与证据 |
|---|---|
| #3（low）`draw-probe.c:40` | **成立。**`BeginPass` 直接覆盖 `active` 不保存外层，`EndPass` 在 `!active` 时静默返回（[draw-probe.c:31-52](../../docs/performance/homeworld-draw-2026-11-30/draw-probe.c#L31-L52)）。当前 shadow 在 `DrawWorld` 外调用所以没暴露。 |
| #4（low）`draw-probe.c:42` | **成立。**`if (++active->frames == 600)` 只在恰好 600 时打印一次，`frames/totalSeconds/calls` 从不清零：窗口改动、进程提前退出或同进程第二次 `stream profile` 都会完全没有 `DRAW_PROBE` 输出。 |
| #6（low）`perf.c:429` | **成立（可观测性）。**尾部帧因阶段标记缺失被丢时，报告只输出 `slow_draw_frames` 与 `slow_draw_complete_frames`，没有丢弃计数（[perf.c:437](../../src/core/perf.c#L437)）。实测报告为 `slow_draw_frames=31 slow_draw_complete_frames=31`，当前没有丢弃，但这正是“没有慢帧”和“埋点坏了”无法区分的地方。 |
| #14（medium）`draw-probe.c:31` | **成立。**探针硬编码 120/720/600（[draw-probe.c:31](../../docs/performance/homeworld-draw-2026-11-30/draw-probe.c#L31)、[:42](../../docs/performance/homeworld-draw-2026-11-30/draw-probe.c#L42)），而 `PERF_WARMUP_FRAMES`/`PERF_SAMPLE_FRAMES` 是 perf.c 私有宏，`PERF_TESTING` 下会变成 2/4（[perf.c:20-27](../../src/core/perf.c#L20-L27)）。 |
| #5（low）`profile-cube-landscape.sh:50` | **成立。**脚本注释写“每站点三个全新进程”、README 结论写“三次取中位数”，但三次 repeat 循环（第 50–52 行）结束后脚本就结束了（全脚本 53 行），没有任何汇总/校验/结论；中途失败时 `set -e` 静默退出，只留下部分 run 目录。 | 源码 · [scripts/profile-cube-landscape.sh:50-53](../../scripts/profile-cube-landscape.sh#L50-L53) |
| #13（low）`profile-cube-landscape.sh:38` | **成立。**`cell inspect address 4 4093 1032 10` 全部写死，而同行其余逻辑从 `spec` 推导（`1032`=`$v`、`10`=`$y`、`4093`=`4096-$wall_u`）。改 seam 的 spec 后会静默检查旧坐标。 |
| #15（medium）`profile-cube-landscape.sh:51` | **成立。**未传 `--force` 也未清空 `$dest/run$repeat`，而 `run-scene.sh` 在 `--run-dir` 非空时直接 `die`（[scripts/run-scene.sh:196](../../scripts/run-scene.sh#L196)），脚本又鼓励用 `root=${1:-...}`（第 5 行）复用目录，二次运行会在第一个站点就 `set -e` 中断。 | 源码 · [scripts/profile-cube-landscape.sh:51](../../scripts/profile-cube-landscape.sh#L51) |
| #22（medium）`perf.c:527` | **部分成立，且原文结论方向相反。**窗口语义与生命周期语义确实混用：`sample_*` 减 warmup 基线（[perf.c:527](../../src/core/perf.c#L527)），而 `queuePass`/`syncPass` 用的是累计的 `streaming.generationQueuePeak/meshQueuePeak/syncRebuilds`（[perf.c:466](../../src/core/perf.c#L466)）。但原文“队列峰值几乎必然打满 → 输出 `queue_capacity_target=fail`”不成立：峰值是在定长数组上数 `inUse && !done` 得到的（[chunks_runtime.c:53-63](../../src/world/chunks_runtime.c#L53-L63)），上限就是 `MAX_CHUNK_GEN_JOBS`/`MAX_CHUNK_MESH_JOBS`（各 64，[config.h:37-38](../../src/core/config.h#L37-L38)），而判定是 `peak <= 64`，**恒为真**。33 份已存档报告加 3 次新采样共 36 份，`report_status` 全为 `pass`、`sync_rebuilds` 全为 0、`sample_*_queue_full_events` 全为 0。真正的问题是这条预算判定永远不可能失败（见新增发现 B）。 |
| #24（medium）`chunks_runtime_diagnostics.c:12` | **成立。**`mesh_queue_full` 在“观察点”也会加计数：`ChunksSubmitDirtyMeshes` 每帧发现饱和就调一次（[chunks_runtime.c:823](../../src/world/chunks_runtime.c#L823)）、同步重建路径再调一次（[chunks_runtime.c:891](../../src/world/chunks_runtime.c#L891)）；而 `generation_queue_full` 只在真正拒绝时加（[chunks_streaming.c:1445](../../src/world/chunks_streaming.c#L1445) 等）。两者并排输出却不同语义。当前所有报告两者都为 0。 |
| #10（low）`chunks_runtime_diagnostics.c:11` | **成立（当前未污染结果）。**计数逻辑写在通用“记录最后原因”函数里（第 9–13 行），会连带被测试注入点 `ChunksTestFillGenerationQueue` 触发（[chunks_runtime.c:1257](../../src/world/chunks_runtime.c#L1257)，位于 `#ifdef CHUNKS_TESTING` 区段内）。唯一调用它的测试 `TestFullGenerationQueueDoesNotFallBackToMainThread` 只断言 `generationQueuePeak` 与 `blockedReason`，没有读该计数，所以现在没有断言被污染。 |

### 调试链路

| 评论 | 判定与证据 |
|---|---|
| #12（low）`debug_control.c:244` | 见“优先处理”。 |
| #16（medium）`game_stream_audit.c:525` | 见“优先处理”。 |
| #20（medium）`game_debug_block.c:299` | 见“优先处理”。 |
| #21（medium）`game_debug.c:637` | 见“优先处理”。 |
| #11（low）`test_cube_surface_matrix_e2e.sh:179` | 见“优先处理”。 |

## 复核中没有被 OCR 提到的问题

### A. 整列生成会留下“已物化但永远无法 resolved”的分段

`TerrainCubeGenerateChunk` 用 `INT_MIN` 调 cover/trees，树冠会通过 `ChunkGetSection(..., true)` 造出地表上方 2–3 个分段，这些分段只写入几片叶子，从没走 `GenerateCubeSectionBase`，因此 `resolvedTerrainSectionCount` 不含它们。之后没有任何路径能补上：

1. `ChunksRequestCubeSection` 的第一处判断是 `ChunkTerrainSectionIsResolved(...) || ChunkGetSectionConst(...)` 即返回 `CUBE_CHUNK_READY`（[chunks_cube.c:157](../../src/world/chunks_cube.c#L157)）；
2. 碰撞覆盖循环用同一条件跳过（[chunks_cube.c:312](../../src/world/chunks_cube.c#L312)）；
3. 即使强行提交，`GenerateCubeSectionBase` 也会因 `ChunkGetSectionConst` 非空直接返回 false（[terrain_cube_chunk.c:53](../../src/world/terrain_cube_chunk.c#L53)）。

实测：25,229 个 chunk 里 90 个这样的分段，**90/90 判为 READY**；另一组 12,288 个 chunk 里 41 个；seed 1234 的整列采样里 41,068 个 chunk 共 198,877 个已物化分段，其中 161 个未 resolved（例 `UNRESOLVED seed=1234 face=0 u=56 v=203 section=7`）。抽样内容全部是离地表 20 格以上的树冠叶（例：`face=0 u=56 v=203 section=7 y=[112,127] blocks=1 only=European Aspen Leaves`，同 chunk 地表高度 92–93）。

影响是**有界的、不是画面空洞**：55,469 个 chunk 中这些分段的基准分段内容全为空气（`slabs_missing_base_terrain=0`），所以不会出现“该有地形却没有地形”。真正的后果是账目不一致——`materialized=1` 却永远 `resolved=0`，`stream audit` 不会把它算进 `sections_implicit_only`，“物化即进度可推进”这个隐含前提在这里不成立。修复方向是让树冠写入不创建分段，或让 `GenerateCubeSectionBase` 在“存在但未 resolved”时补 base 而不是失败。

### B. `queue_capacity_target` 是一条永远不可能失败的判定

`queuePass` 比较 `streaming.generationQueuePeak <= MAX_CHUNK_GEN_JOBS && streaming.meshQueuePeak <= MAX_CHUNK_MESH_JOBS`（[perf.c:466](../../src/core/perf.c#L466)）。但这两个峰值由 `UpdateQueuePeaksLocked` 在定长数组上数 `inUse && !done` 得到（[chunks_runtime.c:53-63](../../src/world/chunks_runtime.c#L53-L63)），数组大小就是 64，峰值上界即 64，而判定是 `<=`。M5.4 报告里的 `queue_capacity_target=pass` 因此不含任何信息，`report_status` 也就少了这一道防线。若要让它有意义，应改成判定“采样窗口内是否触达上限/出现拒绝”，与 `sample_*_queue_full_events` 同源。

### C. 分段生成会重跑整套站点规划，成本随结构密度上升 3 倍以上

已在“优先处理”给出数字：最密结构 chunk 上，单个 16 格高分段的结构规划 46.24 ms，整列一次 58.23 ms，逐分段累计 212.64 ms。因为 `TerrainCubeVisitStructures` 只把 `minY/maxY` 用在写入前的 `bottom/top` 裁剪，规划与展开都按全站点做完（[terrain_cube_structures.c:139](../../src/world/terrain_cube_structures.c#L139)）。规划本身在普通 chunk 上是 0.29 ms/次（486 个 chunk 均值），所以只有结构密集处明显——而这正是玩家最容易长时间停留的区域。

## 复现方式

模块级：

```
cc -O2 -std=c99 -Isrc -Ibuild/raylib/raylib-6.0/src -pthread PROBE.c \
  -Wl,--start-group build/normal/modules/*.a -Wl,--end-group \
  build/raylib/raylib-6.0/src/libraylib.a \
  -lwayland-cursor -lwayland-egl -lwayland-client -lxkbcommon -lX11 -lGL -lm -pthread -ldl -lrt
```

必须带 `-Ibuild/raylib/raylib-6.0/src`：`ChunkSection` 内含 `Model`，缺 raylib 头会静默改变结构体布局，探针会读出错乱的方块 id。

实机：

```
scripts/run-scene.sh --no-trace --timeout 400 --scene-file SCENE.dsl --run-dir RUN --force
```

关键场景（#16）：

```
terrain varied
world seed 1234
start
wait until game.screen == "playing" timeout 7200
fly on
view distance 2
surface address 0 3 1032 4 0 -1.1
wait until stream.surface_ready timeout 1800
assert render.vsync
stream profile
assert render.vsync == false
stream audit 1
wait until perf.report_written timeout 1800
wait until render.vsync timeout 600      # 去掉上一行 stream audit 即通过
screenshot
exit 0
```

调试与探针脚手架都留在 `.review/`（未跟踪，`.gitignore` 未匹配到 `.review/` 本身所以保持不提交即可）：`ocr-landscape.json` 是 OCR 原始输出，`probe-build/` 下是本文引用的全部探针源码，索引见 `.review/probe-build/README.md`。

## 与上一份报告的关系

[全量复核](code-review-2026-11-29.md) 针对 `2a6ff226` 的 `full_scan`（2,338 条评论 → 62 个独立问题），与本范围的 7 个 commit 没有重叠。本文的 26 条只来自 `range cab9f76..HEAD`。
