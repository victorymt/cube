---
name: voxelcraft-dsl
description: >-
  给 Voxelcraft 的 debug DSL 加命令或运行时字段：解析器、dispatch、截图报告、
  文档与四层测试的完整改动路径。当缺少需要的调试能力、要读新状态、或要改
  DEBUG_CONTROL/DEBUG_SCRIPT 回复格式时使用。Use when extending the debug DSL
  with a new command or field, or when changing debug reply formats.
metadata:
  version: "2"
---

# 扩展 debug DSL

缺能力就扩展 DSL，**不要改用 hyprctl 或桌面截图**。扩完必须更新 `docs/debug-dsl.md`。固定视点的性能采样使用 `stream profile`，并等待 `perf.report_written`。跨面方块回归可用 `cell inspect address FACE U V RADIAL` 读取固定格，再断言 `cell.known` 和 `cell.block`。

只检查运动、碰撞和生态时，可用 `--debug-simulate` 搭配 `--debug-script` 或 `--debug-stdin`。地形等待会推进 `debug.frame`，按移动时长编排动作时读取 `debug.simulation_tick`。`stream wait` 在此模式只等地形。截图和视觉字段会返回 `renderer_unavailable`，详见[无窗口模拟](../../../docs/debug-dsl.md#running-the-simulation-without-a-window)。

开局后改 `world seed`、找不到 `look monument` 的目标或 `load` 失败都会中止当前脚本块。通过标准输入测试读档失败时，先等 `DEBUG_CONTROL load result` 和 `DEBUG_SCRIPT error`，再另发一块检查原来的世界状态。

多次调参复拍可用 `--debug-script PATH --debug-stdin --debug-on-demand`。初始脚本省略 `exit`，收到终态回执后再发送下一个块。每张图另查 `DEBUG_CONTROL capture ok` 和对应报告。空闲时主循环休眠，依赖世界推进的步骤显式写 `wait`。冷启动、存档恢复和性能对比用独立进程。

按需输入块的 `capture.prepare_ms` 从执行器接收该块开始计时。同一块内的多次截图共用起点，比较单次调参时每块只拍一张。`capture.render_ms` 包含换帧等待，回读、PNG 压缩和写盘各自计时。上述字段只供截图报告使用。

调度中的 Debug View 会给隐藏的按需会话加上 `--debug-idle-png`。每个单图 stdin 块依次等待 `DEBUG_SCRIPT complete`、`DEBUG_CONTROL capture cpu` 和 `DEBUG_CONTROL capture ok`。第二条允许让出 GPU，第三条才允许读图。手工驱动时一次只发一个块。

在母星用 `ui key 0` 选择飞船，瞄准平地 `mouse right` 部署，再瞄准船体右键登船。`ship exit` 只有在近地且刹停时才能离舱，检查 `ship.docked` 和 `ship.dock_distance`。参见 `docs/visual/planet-docking.dsl`。

在球面母星登船后用 `ship cruise 150` 设巡航速度，`ship brake` 取消输入并刹停。用 `ship.input_frames` 和 `ship.braking` 等待输入结束或停车，`ship.waits` 和 `ship.contacts` 覆盖两次截图之间的短暂停船。

在母星选定标记后，`ship.nav.turn` 表示机头还要转过的角度，右转为正。先检查 `ship.nav.bearing_valid`，再读取转角。用 `docs/visual/planet-guidance.dsl` 核对接近、制动、越过目标和取消标记。`ship.nav.eta` 为零时没有可用的倒计时。

摄影回放用 `photo on` 和 `photo off`。移动后等待 `camera.surface_ready`，退出后等待 `!camera.returning && stream.surface_ready`。飞行时可同时检查燃料和速度是否冻结。

用 `ship autopilot on` 追踪选定的母星航点。核对 `ship.autopilot.phase`、速度和剩余距离，用 `ship brake` 接管。比较步行机位时等停步后的 `camera.fov` 稳定。

用 `ui wheel X Y DELTA` 在指针处缩放地图，等待 `!world.map_zooming` 后再看 `world.map_contours`。窄屏导航回放使用 `--resolution 640x480`。

`ready` 的命令列表包含 `photo`。新增根命令后同时检查 `./dev dsl check` 和 `make test-one TEST=test_debug_control`。

摄影模式下用 `photo light 0.25`、`photo fog 0.125` 和 `photo exposure -1` 分别比较直射光、雾和曝光。两次调整间用 `photo neutral` 保留相机并恢复默认光照。`photo reset` 还会重置机位。

在母星悬停，确认 `ship.approach.pad == "ready"` 后用 `ship land on`。`ship.land.phase` 从 `descend` 变成 `flare` 表示进入最后两米。等待接地再用 `ship exit`，中途用 `ship land off` 取消并制动。

在球形母星驾驶时先用 `ship brake`，等 `!ship.braking && ship.speed == 0 && ship.input_frames == 0` 后执行 `ship loadout laden`。读档会恢复 `explorer`。比较转弯时看 `player.velocity`，视线可以先于航向转动。

母星上强制晴天后，等 `weather.cloud_layers == 0 && render.cloud_layers == 0` 再拍晴空。前者统计天气选定的云层，后者包括上次准备本地画面时仍在淡出的云层。

打开母星区域图后用 `ui key g` 切换地质侧栏。用 `world.map_sampled` 判断当前岩芯是否有读数。地图选点与玩家同格时，地表层 0 米和 8 米的 `world.map_sample` 应分别等于 `site.ground` 和 `site.below`。

用 `ui key x` 复验取消降落。等速度归零后核对 `ship.mode == "MANEUVER"`。打开地图前后分别记录 `player.velocity`，检查垂直速度是否保持。

用 `ui key v` 在区域图上切换三维视图。等一帧后查看 `world.map_focus` 和 `world.map_target`，前两项为屏幕坐标。第三项为 2 时点位可见，为 1 时受遮挡，为 0 时当前层有缺口，返回 `(-1,-1,-1)` 时点位不在图内或不可用。

在母星上模拟飞船快捷键前，先确认首套远景已经发布。进度条可见时控制与交互暂停，脚本仍按绘制帧推进。参见 `docs/visual/planet-autopilot.dsl`。

母星初次加载时用 `wait until render.coverage.far_published > 0 timeout 7200` 等首套远景。比较最终细节时还要等 `render.coverage.far_pending`、`render.coverage.far_tickets` 与 `render.coverage.live_pending` 都为零。

在单独的运行目录用 `render shader export` 导出内置片元程序，编辑可信的 `world.frag` 和 `water.frag` 后用 `render shader reload` 检查。失败时读完整个 `DEBUG_SCRIPT error` 再重试。用 `render shader builtin` 恢复内置程序。

地形就绪后，实景、灰模和阴影还要在同一帧等 `render.coverage.landscape_pending == 0`。若要确认本帧实际绘制了远景阴影，检查 `render.coverage.landscape_shadows > 0`。

检查穿洞时先等 `stream.surface_ready`，再用 `wait until player.input_frames == 0 || camera.inside_solid timeout 660` 监测移动，接着断言 `assert !camera.inside_solid`。字段与截图报告共用碰撞查询。还要检查终点位移，排除被挡在入口外的情况。

母星定位用 `surface address FACE U V ALTITUDE YAW PITCH`。面号为 0 到 5，U、V 的范围是 0 到 262143。高度相对于当地地面。海床上空的镜头可能仍在水下，复拍要同时检查地面、海平面和相机高度。

`surface monuments` 列出母星遗址。用 `surface monument KIND INDEX X Y Z LOOK_X LOOK_Y LOOK_Z` 按遗址甲板中心的米制坐标定位和朝向。同类序号从零开始。只转向时用 `look monument KIND INDEX X Y Z`，回复包含所在位置的遗址局部坐标。最近遗址会随位置改变，跨区读档用 `world.monument_key` 和 `world.monument_local` 复核。参见 `docs/visual/planet-survey.dsl`。

用 `hud visible off` 隐藏界面和交互提示，`render debug clay` 查看实时灰模。等 `render.coverage.target_missing_sections == 0`、`render.coverage.live_pending == 0` 和 `render.coverage.far_pending == 0` 后复拍。用 `render debug final` 和 `hud visible on` 恢复。参见 `docs/visual/planet-clay.dsl`。

近看巨构时检查 `render.coverage.monument_walk > 0` 和 `render.coverage.monument_missing == 0`。关掉浮空后可沿甲板移动并用 `world.monument_local.y` 检查相对甲板的脚部高度。阴影贴图复用帧的 `render.coverage.monument_shadows` 可以为零。

脚本和 stdin 默认隐藏且静音。用 `assert render.window_isolated` 检查原生状态。需要人工接管时显式传 `--debug-visible`，单独的 `input manual` 不会显示窗口。

母星上的 `render subvoxel on` 按脚下位置和当前水平朝向放置细分体素展台，角色自动后退 1.8 格。移动相机后展台保持原位，再次 `on` 会重新放置。用 `docs/visual/subvoxel-gallery.dsl` 核对树干、孔洞和透光阴影，用 `render subvoxel off` 清除展台。V31 保存展台和细格删除记录。用 `target.subvoxel`、`target.owner` 和 `target.fine` 检查选取。`mouse left` 砍树段，`mouse right` 挖一个细格。`render subvoxel carve 27 0 -2 43 8 2` 将窗改成门，支持 `undo` 与 `redo`。

`render rock` 在现有 `render` 命令组内切换样品。用 `render rock lod final 241.1 83.25 269.5 3 1` 检查离线网格的远近切换，沿同一路线用 `mesh16` 和 `mesh32` 对照。以 `render rock off` 收尾。整帧采样用 `final`，局部计时另跑 `timed`，检查 `MICRO_TIMER` 的有效样本数。

`render.coastal_rock.*` 只写入截图报告。`lod final` 跟随场景光照并投影，比较轮廓时用 `lod mask` 与两档固定网格的 `mask` 对照。`render rock off` 只移除预览。

`render.windmill.*` 只写入截图报告。用 `weather force strong-wind 1 36000` 检查叶轮停转，用 `pause on` 核对模拟时钟冻结。

## 先决定你要加的是哪一类

| 你要的 | 改哪里 |
| --- | --- |
| 新命令（做动作、改状态） | `src/core/debug_control.{h,c}` 解析 → `src/app/game_debug*.c` 执行 → `DebugControlReply` 回复 |
| 新运行时字段（`assert`/`wait` 可读） | `src/app/game_debug.c` 的 resolver 表 → 文档命名空间表 |
| 截图报告新字段 | `src/app/screenshot.c` 的 `REPORT_LINE` → 升 `format.version` |
| 新语句/表达式语义 | `src/core/debug_dsl*.c`（很少需要，改动面最大） |

## 改动类型与最小验证路径

| 改动 | 最低验证 | 需要图形会话的情形 |
| --- | --- | --- |
| 命令语法、参数校验或 CLI 参数 | `make test-debug-cli`；解析命令时运行 `make build/normal/tests/test_debug_control && ./build/normal/tests/test_debug_control` | 不要求，仅验证解析/启动错误路径 |
| stdin 协议或语句/表达式语义 | `make test-debug-stdin-protocol` 或对应 DSL 测试 | 若改动影响运行时执行结果，再跑真实场景 |
| 命令执行/dispatch 或 DSL runtime resolver | 对应单测/架构检查；字段改动再跑 `make docs-probe` | 实际命令行为须由场景或 stdin 连到运行进程验证；图形效果须跑相应 E2E |
| 截图报告字段或报告 schema | 按报告格式测试并更新版本/文档 | 使用产生该报告的对应场景或 E2E；检查实际报告字段和值 |
| 命令组 / `ready` 清单 | `make docs-probe`，并同步文档中的 ready 行 | 若 probe 需要运行中的游戏，则使用项目提供的运行时环境；不得把 probe 未运行说成通过 |
| 插件边界或服务契约 | `make test-plugins`，涉及头文件时加 `make test-headers`，并执行架构检查 | 实际加载及服务观测须构建插件并运行相应插件 E2E；接口本身不等于代理 Tool/MCP 能力 |

“最低验证”只覆盖对应层，不替代集成验证。区分检查结果：被环境条件跳过、没有执行与通过是不同状态；图形路线需要活动 Hyprland/Wayland 会话和 GPU。不能执行时记录具体原因，不以无窗口测试代替图形验收。

## 加一个命令：五步

1. **解析**：在 `src/core/debug_control.c` 找到对应域的函数（`DebugControlParseBasic`、`ParseMotion`、`ParseUi`、`ParseStreamAudit`、`ParseBlock`、`ParseFlora`、`ParseGeology`、`ParseWeather`、`ParseFluid`、`ParseView`、`ParseShip`、`ParseEvolution`、`ParseMarker`）。在 enum `src/core/debug_control.h` 里加 `DEBUG_CONTROL_COMMAND_*`，把参数存到 `DebugControl` 结构体的字段。
2. **校验要严**：`sscanf` 只数返回值不够。`%u` 会把 `-1` 包成 `4294967295`，`%c` 用来抓尾随字符。数字范围、枚举拼写、多余参数都要显式拒绝并返回 `DEBUG_CONTROL_COMMAND_INVALID`。
3. **执行**：在 `src/app/game_debug.c` 的 `GameDispatchDebugCommandValue` 分发链里接上。按域放进对应的 `GameDebug*Dispatch`。**注意 `game_debug.c` 有 2100 行上限**（`make test-architecture` 强制），接近上限时把新域拆成独立 `game_debug_<domain>.{h,c}`，像 `game_debug_world.c` 那样——由 `game_debug.c` 调一个 `bool GameDebug<Domain>Dispatch(game, command)`。 <!-- volatile-counts:allow -->
可选数值参数要区分省略和非法尾串：例如 `weather tornado force 0.7 360 far` 应报错。

4. **回复**：用 `DebugControlReply`，格式 `DEBUG_CONTROL <域> <ok|error> key=value...`。命令失败时调用 `GameDebugMarkCommandError` 让 DSL 块中止，不要只打日志。例如 `save` 写入失败会以 `save_failed` 中止当前块。**失败也必须回复**：只标记不回复会让 `--debug-stdin` 客户端一直等到超时（`cell inspect address` 的非法地址和重复 `stream profile` 都曾如此），stdin 路径的命令因此至少要保证每个分支都有 `ok` 或 `error` 行。
5. **文档 + 测试**：见下。

新模块要同时补 `tests/test_architecture.sh` 的归属断言，否则下一个人会把逻辑搬回 `game_debug.c`。

## 加一个运行时字段：两步

在 `src/app/game_debug.c` 的 `gameDebugDslResolvers[]` 里找到负责的 resolver（`GameDebugDslResolveCore`/`Player`/`Stream`/`Lod`/`Weather`/`Hydrology`/`Topology`/`Block`/`Flora`/`Evolution`/`EcologyStorage`/`Tail`，或 `<Domain>Resolve`）。加 `strcmp(name, "域.字段") == 0` 分支并返回 `GameDebugDslBool`/`Number`/`String`/`Vec3`。

- resolver 顺序是历史顺序，**新增字段不要插到别的域前面去抢名字**。
- 字段必须在游戏状态无效时有确定值（返回 `false` 表示不存在，或返回带默认含义的值），不要返回未初始化内存。
- 命名用 `域.字段`，域前缀必须已在文档命名空间表里。
- 多相机状态下，交互目标使用 interaction rig 的朝向；不要把 render rig 当作唯一的相机来源。
- Fixed-step 模式下，scripted movement 按渲染帧 staging、在 simulation tick 消费；look/jump/floating 边沿不能在 catch-up tick 中重复执行。

投影只在刷新帧提交。要检查地形和遗迹同时参与远景投影，把 `render.coverage.landscape_shadows > 0` 与 `render.coverage.landscape_monuments > 0` 写进同一个 `wait until`。下一条语句可能已经进入缓存帧。

## 截图报告字段

`src/app/screenshot.c` 的 `REPORT_LINE(...)`。加字段就升 `format.version`——读取方（`voxelcraft_run`、各个 e2e）可能按版本判断。报告是 `key=value` 文本，布尔写 `true`/`false`，向量写 `x,y,z`。

## 文档

`docs/debug-dsl.md` 同步更新，别只改代码：

- 命令加进 `## Command catalog` 下对应小节，写清参数范围、合法游戏状态、回复格式。
- 运行时字段加进 `## Runtime namespaces` 的表。
- 生命周期/退出语义变了就改 `## Process and stdin lifetime`。
- 新增错误码写进 `## Troubleshooting`。

先 grep 找到对应小节再改，不要通读整个文件。

## 测试四层，按改动选

```sh
make test-debug-cli            # 参数/启动错误，不开窗口
make test-debug-stdin-protocol # stdin block 顺序/错误，不开窗口
make build/normal/tests/test_debug_control && ./build/normal/tests/test_debug_control
make test-architecture         # 边界与归属
```

| 改动 | 必跑 |
| --- | --- |
| 解析器（新命令、新参数范围） | `tests/test_debug_control.c` 加用例 + `make test-debug-cli` |
| 执行/dispatch | `voxelcraft_run` 跑一个真实场景，或用 stdin 发一条命令 |
| DSL 语法/语句 | `tests/test_debug_dsl.c` |
| stdin 协议 | `tests/test_debug_stdin_protocol.sh` |
| 截图报告 | 对应 e2e（如 `make test-cga-previews-e2e`） |
| 新增/删除命令组，或改 ready 行 | `make docs-probe` + 更新 `docs/debug-dsl.md` 的 ready 行 |
| 新增运行时字段 | `make docs-probe`（文档里的字段名就是探针输入） |

解析器的负例要覆盖：缺参数、多参数、越界、错误大小写、只差一个后缀。`%u` 的负数回绕是真实踩过的坑。

## ready 行只有一个来源

`DEBUG_CONTROL ready ... commands=...` 的清单由 `DebugControlCommandGroups()` 从 `src/core/debug_control.c` 的 `debugControlCommandGroups[]` 生成，`src/app/game.c` 不再自带字符串。

- 加命令 = 在表里加一行 `{ "组名", "一条真能被解析的探针命令" }`。
- `tests/test_debug_control.c` 的 `TestCommandGroups` 断言每个探针都解析成真命令，所以组名写错的代价是测试失败，不是线上骗人。
- `quit` 故意不在表里：DSL 拒绝它，要求用 `exit`。
- `make docs-probe` 把文档里那段 ready 行和二进制实际打印的逐字比较，漂了立刻报。

## 运行时字段也由探针验证

`docs/debug-dsl.md` 的 `## Runtime namespaces` 表格是探针的输入：`make docs-probe` 把每个字段当成 `let probe_x = <字段>` 喂给真实进程，解析不到就报 `docs/debug-dsl.md:<行> <name> does not resolve at runtime`。

所以新增运行时字段时不必额外写测试，但**必须在文档里出现**，且名字要和 dispatch 真正接受的名字完全一致。前缀写错（文档写 `weather.x`、代码只认 `atmos.x`）探针会抓到。

## 别做的事

- 用 `hyprctl` 或外部截图工具代替 DSL。
- 只改代码不改 `docs/debug-dsl.md`。
- 在 `game_debug.c` 里继续堆到超过 2100 行再想怎么拆。 <!-- volatile-counts:allow -->
- 改 `DEBUG_CONTROL`/`DEBUG_SCRIPT` 的既有回复格式而不检查 `scripts/run-scene.sh` 和 `voxelcraft_run` 是否在解析它——`run-scene.sh` 依赖 `^DEBUG_CONTROL capture ok ` 和 `^DEBUG_SCRIPT error` 两个前缀，`voxelcraft_run` 依赖 `manifest.txt` 的字段。

For a regional survey, open `map` before `map zoom LEVEL` (1–10). The
screen coordinates of `ui click X Y` depend on the replay resolution.
Use `marker list` to verify targeting before and after a globe pick. The
1280×720 example is `docs/visual/planet-map.dsl`.

Homeworld starts directly on cube-grid. `surface debug home` returns from
a planet or space using the installed policy. `stream.cube.*` remains an explicit backend diagnostic namespace. It
may read cube coverage internals for debugging, but ordinary gameplay and
presentation code must use `SurfaceContract` capabilities instead of branching
on the topology kind.

M3 adds the `cell` command group plus `undo`/`redo` statements. `cell inspect
X Y Z` resolves through the active `SurfaceContract` and exposes block, water
volume, submerged state and plant flood tolerance; update `docs/debug-dsl.md`
and run `make docs-probe` when changing these names.

Cube hit diagnostics expose both local display coordinates and the authoritative
`target.address.*` / `render.pick.address.*` cell fields. Keep those address
fields in the runtime namespace when testing block destruction, because local
map integers are not a one-to-one representation of every cube cell.

For Homeworld streaming replays use `render lod delay 45` in `final` mode.
Wait for `render.coverage.live_held == 1` before capturing a delayed upload.
Wait for zero to capture recovery. `render lod delay 0` ends the hold early.

Use `render far 2048 2` to restore default remote coverage and detail after
changing them independently of `view distance`. In `final` mode check
`render.coverage.far_faces` as a bit mask and `render.coverage.far_draws`
for actual submissions. Wait for `render.coverage.far_pending == 0` after
the new range has taken effect. Report version 17 includes `render.coverage.live_pending` for the exact window. Wait for both pending counts to reach zero. The range is 16–32768 chunks and detail is 1–3.
