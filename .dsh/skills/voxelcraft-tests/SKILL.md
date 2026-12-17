---
name: voxelcraft-tests
description: >-
  给 Voxelcraft 新增或修改测试时，必须先写清这份测试验什么、覆盖到哪、防住哪个风险、出自哪条需求或 bug。
  凡是新增测试文件、新增 Test 函数、改断言、评审测试、给测试改名，或发现测试名与断言不符时使用。
  Use when adding or editing a test, reviewing a test, renaming one, or when a test's name does not match its assertions.
metadata:
  version: "1"
---

# 写测试前先说清它在测什么

例如，`test_surface_contract` 在后台地形任务提交后修改高处方块，检查发布时是否保留新编辑。`tests/test_live_lod_e2e.py` 另用实际飞行检查精细列的交接。

**核心规则：没有声明的测试不许进入 `make test`。** 测试的价值不在于它通过，而在于别人读得懂它守的是什么。

这条规则有一部分已经是机械检查：`tests/test_declarations.sh`（挂在 `make test` 的 `test-declarations`）要求每个 `tests/test_*.c` 在第一个 `#include` 之前有实质说明（≥ 8 词），并检查登记清单是否与实际欠账一致。它**不能**判断说明是否属实——那仍是评审问题，见 §4。

`test_terrain_cube` 覆盖母星湖盆交界、河谷汇合、裸地步行路线和雪线。改动地形后，用 `make -s benchmark-chunks` 核对各区段的中心高度，确认网格输入再比较几何计数。

用 `make test-one TEST=test_terrain_cube` 测量裂谷、海崖、冰川和湖泊的球面剖面。水平距离由 `SurfaceCellCenter` 给出的球心坐标换算为参考球面弧长。用 `docs/visual/planet-provinces.dsl` 对照冰壁、河堤和远海岛链的近远景。

`make test-one TEST=test_moving_frame` 检查嵌套参考系。核对旋转甲板的速度时，用同一点在相邻时刻的位置做差分。只测坐标往返可能漏掉角速度引起的切向速度。

`make test-one TEST=test_photo_camera` 检查独立镜头的方向、速度与视角范围。`make test-one TEST=test_game_photo` 检查退出后恢复原视角与模拟。用 `docs/visual/planet-photo.dsl` 验证相机远离玩家后的地形加载。

`tests/test_camera_motion_e2e.sh` 比较第一和第三人称的瞄准。`docs/visual/planet-autopilot.dsl` 验证自动巡航和接管。游泳与攀爬分别用 `planet-swim.dsl` 和 `planet-climb.dsl` 回放。

`make test-one TEST=test_survey_scope` 核对信号方向，`make test-one TEST=test_field_log` 核对地层记录。地图缩放和日志的回放检查分别在 `tests/test_planet_map_zoom_e2e.py` 和 `tests/test_planet_field_log_e2e.py`。

用 `python3 tests/test_planet_transfer_e2e.py RUN_DIR` 检查晴空交接。积云回放在命令里加 `--cloud`。`python3 tests/test_planet_horizon_flight_e2e.py RUN_DIR` 检查悬岩下加速和巡航的连续帧。

`make test-one TEST=test_player_collision` 检查落点支撑、液体和出口。`make test-one TEST=test_ship_state` 检查降落中断和读档制动。`docs/visual/planet-landassist.dsl` 在悬岛上验证取消、接地和离舱。

`make test-one TEST=test_ship_flight_controller` 核对两种载荷的停车距离。用 `docs/visual/planet-loadout.dsl` 验证实飞制动和返航，用 `docs/visual/planet-landassist-laden.dsl` 验证重载降落。

`make test-one TEST=test_map_geology` 逐格核对天然岩芯和地图布局。用 `docs/visual/planet-map-geology.dsl` 录制 1280×720 回放，再运行 `python3 tests/test_planet_map_geology_e2e.py RUN_DIR` 检查深度游标、硬度曲线和缺失洞层。

`make test-one TEST=test_far_cache` 在临时目录里启动多个进程，用同一槽位检查指纹冲突、记录截断和重新采样。`make test-one TEST=test_terrain_cube` 核对地形模式和行星参数。用 `docs/visual/planet-cavern-bank.dsl` 复查洞顶和湖岸。

`make test-one TEST=test_ship_state` 核对每帧零至三个物理步中的单次驾驶按键。`docs/visual/planet-landassist.dsl` 覆盖降落中的菜单暂停、地图、取消与离舱。

`make test-one TEST=test_map_relief` 核对旋转、山脊遮挡和地层拾取。用 `docs/visual/planet-map-relief.dsl` 在 1280×720 和 640×480 各录一次，再运行 `python3 tests/test_planet_map_relief_e2e.py WIDE_DIR SMALL_DIR` 检查两组投影和等高线。

图形自动化默认隐藏且静音。`test_game_window` 检查启动策略和鼠标调用，实机回放用 `assert render.window_isolated` 核实原生窗口状态。

`make test-one TEST=test_surface_contract` 将样区径向段与生成区段逐格比对，检查水量、树根和高空编辑。用 `docs/visual/pine-bay-lod-sample.dsl` 核对固定机位的参考图和标识图。

`test_windmill` 检查 GLB 轴心、选址和转速。运行 `python3 tests/test_windmill_e2e.py` 核对叶片与地面投影、暂停、强风停机和跨区返回。

`make test-one TEST=test_monument` 对照两份种子和不同地图原点下的遗址位置、支座高程与林地来路。用 `docs/visual/planet-survey.dsl` 复查跨区读档。

同一测试用穿过环心与撞击外壳的射线检查中空结构。用 `make test-one TEST=test_player_collision` 检查在甲板上横过标线、遇柱停止和下坡返回。

用 `test_ship_state` 检查母星调速、制动、碰撞、断油与 V32 飞行存档。`docs/visual/planet-docking.dsl` 覆盖离舱、重新登船与停靠读档，`test_space_properties` 核对离开母星时的速度换算。连续飞行用 `docs/visual/planet-cruise.dsl` 复测。

飞船跨越经线和极点的航向、失去地形数据时停船、机翼擦到单格障碍和穿过最高编辑层由 `test_player_collision` 验证。用 `docs/visual/planet-hull.dsl` 复查甲板和廊柱，`docs/visual/planet-vault.dsl` 检查突出的石灰岩。

运输船的回归用 `python3 tests/test_planet_convoy_e2e.py` 追踪三个移动轮廓，核对环缘是否稳定。构件测试另查建筑遮挡、航线净空和编队间距。

轨道环按天柱定位。构件测试会比较每一对相邻扇段的端点，并在接缝左右两米内向下发射射线检查支撑。港口另查离地 1 至 25 米的横向通行。

`make test-one TEST=test_coastal_rock` 检查海岸支撑、积水、遮挡、选址互斥与细节切换。用 `python3 tests/test_coastal_rock_e2e.py` 核对地形编辑、投影、重载和水线。

`make test-one TEST=test_home_tree_wood` 检查母星六种天然树在面中心、边和角的树干宽度、跨面枝条、命中及切口。运行 `python3 tests/test_home_tree_wood_e2e.py` 核对松湾砍伐、库存、残桩、远景覆盖和读档后的切口。

`make test-one TEST=test_subvoxel` 对比整片和逐格生成的树干、带孔岩石与窗墙，检查接缝、归属、含水格拒写和单步撤销。`make test-one TEST=test_subvoxel_mesh` 检查球面投影、朝向和贴图。运行 `python3 tests/test_subvoxel_e2e.py` 核对三面角和面边的实机画面、孔洞和窗框投影。`make test-one TEST=test_subvoxel_scene` 检查射线、扫掠、撤销和坏档。`python3 tests/test_subvoxel_interaction_e2e.py` 检查真实点击、移动、切换星球和新进程读档。

`test_micro_rock` 和 `test_micro_mesh` 分别验证样品几何和表面提取。运行 `python3 tests/test_micro_rock_e2e.py` 核对同一模拟帧内两条路径的覆盖、深度、法线与裂缝背景。

相机和 world-query 边界应优先用 fake backend 测：`test_camera` 不链接 Player、ship、terrain 或 interaction 实现，避免测试通过只是因为同一条耦合链仍被链接。

迁移 geometry/collision 时同时测试 neutral API 和兼容 facade；例如 `test_player_collision` 直接调用 `WorldActorResolveMotion`，再验证 Player 包装入口。
特殊 Player 状态入口要单独测试 transition helper；app 直接写 pose/velocity 字段应由架构检查拒绝。
Replay checkpoint 覆盖新状态类型时，同时验证完整重放、checkpoint 恢复后的续跑，以及改变输入后的首个 divergence lane。
环境查询迁移要同时覆盖 world sample、Player alias/adapter 和原 E2E 行为，不能只验证新接口可编译。
规则与 frame 基础要分别测试确定性顺序和不支持转换的显式失败，避免把未实现的坐标语义当成 identity。
规则接入环境后，要断言 baseline、匹配 scope、不匹配 scope、rule count 和最终 acceleration，而不只是规则表自身。
规则接入运行时后，还要通过真实 PlayerWorldOps 断言最终速度或位置变化；只验证 environment sample 不能证明游戏行为已经消费规则。
Intent-driven locomotion 要同时测试中立 simulation 和真实 Player 接入：前者覆盖 profile/jump/阻挡，后者证明特殊模式分支、固定步边沿和唯一状态提交没有回归。
Mode pipeline 要分别断言 mode priority、每模式速度语义、common collision 次数和单次 commit；水/太空/漂浮测试不能只检查最终速度而漏掉 mode 选择。
Tornado 加入环境样本后，要断言 chest offset、inactive zero、字段复制和与 water/gravity 的组合；shelter 与速度限制仍属于 gameplay response，不能混进 raw sample。
跨 frame 测试要覆盖 anchor 匹配、camera-relative round trip 和 save-local identity；不支持的 frame pair 必须断言失败。
Save frame 采用要测试 local → save → local、非法数值和被丢弃的版本，并确认 V31 编码不变；raylib world draw 仍使用 local-world 坐标，不能把 camera-relative 点直接提交给已有 camera view。

审计结果（2026-10-25）：126 个 C 测试中只有 6 个写了说明；979 个 `Test*` 函数只有 17 个带注释；`docs/documentation-rules.md` 从未提到测试注释。这个 skill 就是从"没有约定"到"有约定"的那一步。

**存量债务怎么处理**：规则只向前收紧，不追溯全罚。规则生效前就存在的无说明测试登记在 `tests/test_declarations_allowlist.txt` 里，每行是可偿还的债；给某个文件补了说明就把那行删掉，否则 `test_declarations.sh` 会报 stale 并失败。`make test-declarations-backlog` 打印剩余清单和字段缺失情况，用来数欠账，不阻断开发。

场景可达性只认可把场景交给游戏的入口。通过 `scripts/run-scene.sh` 或 `--debug-script` 运行；仅在夹具里创建同名文件不能覆盖这个场景。扫描器只统计顶层命令和可达函数中的场景调用，未调用函数体不算执行路径。

验证编辑表满时的撤销行为，可参考 `test_fluid_cube`：用流体测试开关降低容量，先成功写入一项，再检查下一项被拒绝，同时不需要新槽位的干方块仍可撤销。

## 1. 适用背景：这个项目的测试怎么组织

四层，按成本从低到高：

| 层 | 位置 | 入口 | 说明要求 |
| --- | --- | --- | --- |
| 单元测试 | `tests/test_*.c` | `mk/tests.mk` 的 `define_test` | 文件头 3–8 行 + 关键 `Test*` 函数上一行 |
| 门禁测试 | `tests/test_*.sh`（25 个） | `Makefile` 的 `test-*` 目标 | 文件头说明守什么不变量、违规时提示怎么修 |
| E2E | `tests/test_*_e2e.sh`（19 个）+ `tests/scenes/*.dsl`（52 个） | `test-e2e` / Hyprland CI job | 脚本头说明验证的画面/状态；场景靠 `assert` 自述 |
| Benchmark | `tests/benchmark_chunks.c` | `test-benchmark-invariants` | 输出的每个不变量必须来自测量，并注明来源 |

要点：

- 测试非零地图原点时，安装带偏移的真实地表快照，并在正确地址和未偏移地址分别写入不同方块。
- `define_test` 自动排序源文件，所以**新增测试只需在 `mk/tests.mk` 加一行**，不要在 `Makefile` 里手写编译命令。但每个测试的源码闭包是隔离的：测的函数如果调用了别的模块（比如 `CgaPlanCubeSite` 内部用 `SurfaceAddressIsValid`），必须把那个源文件也加进闭包，否则链接阶段才报 undefined reference。
- `test_planet_landform_strategy` 和 `test_planet_landform_quality` 也会采样母星基线。两者需要 `WORLD_SURFACE_SNAPSHOT_SRC` 提供 `TerrainGenerationVersion`。
- `tests/diagnostics_plugin.c`、`tests/ecology_test_fixture.c` 是夹具，不是测试，不注册。**夹具不要用 `Test` 前缀命名**（见 §5 反例）。
- 断言两种风格都在用：裸 `assert()` 与自定义 `AssertXxx()` 辅助。失败信息要能定位，所以带循环/边界的检查优先用辅助函数（`grep -l 'static void Assert' tests/*.c` 可看现有写法）。
- 测试通过只打印一行 `puts` 成功消息。**这行消息就是该测试对外自称的覆盖范围**，必须与实际断言相符。

## 2. 何时必须触发

出现以下任一情况，本 skill 强制生效：

1. **新增**测试文件、`Test*` 函数、e2e 脚本、`.dsl` 场景、benchmark 不变量。
2. **修改**已有测试的断言、循环范围、输入数据、期望值——即覆盖范围变宽或变窄。
3. **重命名**测试文件、`Test*` 函数、或修改成功消息。
4. **评审**任何包含 `tests/` 改动的 diff。
5. **发现**测试名、文件头、成功消息与断言不一致——修断言或修说明，两者必须同步。

不在范围内：只改测试里的注释错别字、只调格式。

## 3. 每个测试必须显式声明的四件事

按"意图 / 范围 / 边界 / 来源"顺序写在文件头。合起来 3–8 行，超过 8 行说明这个测试该拆了。

```c
/* <意图>：验证什么行为，或防住哪个具体风险。
 * <范围>：覆盖哪些输入、分支、状态；调用哪个生产符号。
 * <不覆盖>：明确写出这次不测什么，以及为什么（不链接、需要 GPU、属于别的测试）。
 * <来源>：需求/记录/bug 的编号或路径；没有就写 "无对应 issue，用于守住 <X> 的不变量"。 */
```

字段含义：

- **意图**必须能回答"这个测试挂了代表什么坏了"。写"测试碰撞"不算；写"脚下的地面格必须已知且实心，未知地形不得当作空气"才算。
- **范围**要具体到可反驳：哪些面、哪些极点、哪些非法输入、多少样本。
- **不覆盖**是最容易漏也最有价值的一条。它让读者知道该去别处找覆盖，而不是误以为这里已经管了。
- **来源**证明这个测试不是凭空写的。项目里合法的来源：`docs/architecture/NN-*.md`、`docs/*-design.md`、`todo/NN-*.md`、用户报的 bug。都套不上时，诚实写"守住 X 的不变量"。

`Test*` 函数级：函数名必须自解释，且名实相符。一个函数只测一件事；测两件就拆开（见 §5 反例）。

**夹具/替身命名**：不用 `Test` 前缀。用 `Fake*`、`Stub*`、`Stub*Provider`，与真正的测试用例区分开。

## 4. 检查清单：这个测试是不是"知其作用、知其范围"

评审时逐条打勾，任一为"否"即不通过。

声明完整性：

- [ ] 文件头有 3–8 行说明，四个字段齐全。
- [ ] 说明里的每个动词都能在断言中找到对应，反之每个断言都能归到说明的某一项。
- [ ] "不覆盖"不是空话：写明了缺的是哪个能力、为什么这次不做。
- [ ] 来源可点击或在仓库内可搜到。

名实一致：

- [ ] 文件名主题词与所链接源文件、断言里的生产符号匹配。
- [ ] `Test*` 函数名与实际断言相符；名字声称 Rejected/Invalid 就必须有否定断言。
- [ ] 成功消息列出的方面不超过实际断言的方面。

范围可信：

- [ ] 边界是枚举出来的（面、极点、非法输入清单），不是"测了一些边界"。
- [ ] 单个 `Test*` 函数没有长到无法定位：一眼扫不完、或一个断言失败无法判断是哪项契约，就拆。
- [ ] 场景/脚本有驱动者：`.dsl` 必须被某个 `tests/*.sh` 或 make 目标执行（`test_scene_reachability.sh` 强制）。门禁按 shell 引号和注释读取多行数组及 for 列表；注释、heredoc 和同名文件创建都不算调用。`make test-scene-reachability` 还会验证孤儿失败和带引号的批量场景通过。太空和下界编辑容量用 `make test-one TEST=test_dimension_edits` 复测，夹具直接载入满表，避免逐条插入的平方开销。
- [ ] 不变量是测量出来的，不是打印出来的（`test_benchmark_invariants.sh` 强制）。面长或地形生成规则变化后，用同一种子和坐标独立运行三次 `make -s benchmark-chunks`，核对顶点数、合并比例、快照字节和同步重建次数。在 `docs/terrain-performance.md` 记录几何输入变化。
- [ ] 唯一权威不重复实现：DSL 命令只能由 `src/core/debug_control.c` 解析（`test_dsl_authority.sh` 强制，命令名直接从该文件的 sscanf 读出来，不会漂移）。第二次解析会凭猜测写字段顺序，它的测试再把这个猜测固化下来。门禁的命令表同时取自 `sscanf` 格式串和 `strcmp/strncmp(line, ...)`——`fly on`、`pause`、`status`、`quit` 这类只走比较的命令否则不会被保护。门禁自身由 `test_dsl_authority_selftest.sh` 用夹具验证检测/通过/拒绝三条路径——前两版门禁都在自己要抓的形态上误报通过，所以夹具里保留了「只用 strcmp 解码的命令」和「跨行格式串」两种真实回归形态。
- [ ] 防护脚本自己也要有测试：拦不住就等于没有。`tests/test_probe_tool.sh` 用变异验证这条——把 `ProbeRequireChunk` 的不匹配判断改成恒假，`make test-probe-tool` 必须失败；防护类测试写完后至少手动变异一次，确认它真的会红。

**不满足时怎么办**（按优先级）：

1. 说明缺失但断言扎实 → **补说明**，不改断言。这是最快也最常见的情形。
2. 名字与断言不符 → **改名**，或在说明中写清为什么保留现名。改比解释便宜。
3. 声称覆盖但没测 → **加断言**；做不到就在"不覆盖"里写明，并链到真正覆盖它的地方。
4. 一个函数测多件事 → **拆分**，各自保留原断言。
5. 完全说不清测什么的测试 → **删掉**。说不清的测试比没有测试更糟：它让 `make test` 通过这件事产生虚假信心。

`make test-one TEST=test_render_horizon` 用模拟绘制检查跨面采样、采样上限与换锚点时的顶点提交。水色和远近遮挡需另看松湾实机截图。

## 5. 正例与反例

### 正例 1：单元测试文件头（现有代码，可直接照抄结构）

`tests/test_world_block_landing.c`

```c
/* Landing clearance in cube space: the ground cell must be known and solid,
 * and every occupied body cell must be known and clear. Unknown terrain is
 * never treated as air. */
```

好在哪：一句话说清行为（落地间隙判定）、覆盖对象（地面格 + 占用格）、以及最关键的边界（未知地形≠空气）。最后半句是真正防住风险的断言方向。

### 正例 2：主动声明不覆盖什么

`tests/test_cube_raycast.c`

```c
/* Cube selection ray: it must find the same cells collision uses, stop at the
 * first solid block, and respect the distance limit. The real cube edit store
 * supplies the solid cells, so this exercises production lookup too. */
/* Focused fixture: no resident chunks, so marking a section dirty is a no-op.
 * The production definition lives in the chunk runtime, which this test does
 * not link. */
```

好在哪：第二段说明为什么这里有桩、桩替换了什么、生产实现不在本测试的链接范围内。评审者不会误以为脏区标记被覆盖了。

### 正例 3：门禁脚本头（说明守什么 + 违规怎么修）

```sh
# Every scene in tests/scenes must be reachable from something.
# ...
# This test fails when no `tests/*.sh` driver and no make target runs a scene.
# The fix is either to wire it up or to delete it ...
```

好在哪：不但说守什么，还说**失败时该做什么**。门禁脚本的说明必须包含修法，否则红灯只带来困惑。

### 反例 1：无说明的测试

```c
#include "presentation/weather_optics.h"
#include <assert.h>
int main(void) { ... }
```

问题：读者无法知道 4 个断言覆盖了彩虹光学的哪一部分、边界在哪、为什么阈值是 `0.00001`。测试通过不代表任何人理解了它。

### 反例 2：用 `Test` 前缀命名夹具

```c
static bool TestBiomeSupportsFauna(int x, int z)   /* test_entity_ecology.c:232 */
{
    PlanetBiome biome = PlanetBiomeAt(x, z);
    return biome != PLANET_BIOME_OCEAN && ...;
}
```

问题：没有断言、返回 `bool`、被别的用例当参数用——它是替身，不是测试。但 `Test` 前缀会让"搜索 Test 函数"的人误以为找到了覆盖点。应命名为 `BiomeSupportsFaunaStub`。

### 反例 3：一个函数测两件不相干的事

```c
static void TestEmptyScriptAndErrorNames(void) {   /* test_debug_dsl.c:326 */
    ...assert(step == DEBUG_DSL_STEP_COMPLETE);          /* 空脚本执行 */
    assert(strcmp(DebugDslErrorCodeName(DEBUG_DSL_ERROR_TIMEOUT), "timeout") == 0);  /* 错误码命名 */
    assert(strcmp(DebugDslErrorCodeName((DebugDslErrorCode)999), "unknown") == 0);
}
```

问题：名字承诺"错误码名称"全表覆盖，实际只测了 1 个真实错误码 + 1 个越界值。应拆成两个测试，并把错误码清单枚举出来。

### 反例 4：成功消息超出实际覆盖

```c
puts("volcano history: deterministic eruptions, cooled deposits, foot, ledgers and bounds passed");
```

而 `test_volcano_history.c` 里只有 `TestMountains` 和 `TestBounds` 两个函数。问题：这行消息是测试对外的自我宣称，声称 5 个方面而实际 2 个函数。要么补齐 5 个方面，要么把消息改成它真正测的东西。

## 6. 提交前

- [ ] 新增/修改的测试满足 §3 的四字段声明（`make test-declarations` 会检查声明是否存在且非空话）。
- [ ] 若给某个存量测试补了说明，同步删掉 `tests/test_declarations_allowlist.txt` 里对应的行。
- [ ] 逐条走过 §4 清单。
- [ ] `make test` 通过，且新增检查在故意破坏时确实会失败（变异验证一次）。
- [ ] 若改的是门禁脚本，失败信息里包含"怎么修"。
- [ ] 若测试覆盖的行为变了，同步 `STATUS.md` 或对应 `docs/architecture/NN-*.md`。

M1 adds a mandatory architecture sweep via
`tests/test_surface_contract_boundaries.sh`. When a test or production change
touches surface consumers, run it with `make test-architecture`; new backend
tokens must use `SurfaceContract`, not extend the exact allowlist casually.

M2 adds `test-cube-vertical-geometry-e2e`: the scene captures the same vertical
wall through legacy and cube under Hyprland, while `test_cube_generation` owns
the exhaustive per-vertex transform and section-bounds invariant.

Cube selection tests must exercise `CubeRaycast` through exact cell boundaries,
not fixed-distance samples. Keep mask, entering-normal and grazing-hit cases in
`tests/test_cube_raycast.c`; its manifest closure includes `surface_geometry.c`
because those exact intersections are part of the production path.

`cube_vertical_geometry_replay.dsl` also checks the interaction identity path:
after `render pick`, it records the cube address, performs `mouse left`, and
requires a second pick to stop seeing that address. Keep this E2E check when
changing hit-result fields or block mutation.

The cube-native tree work keeps two layers separate: `test_cube_generation`
owns deterministic root/taxon/shape, column-section parity, cross-face ownership,
mesh/LOD partition and selective removal; `cube_tree_generation.dsl` owns the
real Hyprland generation/diagnostic/flora-draw path. When changing structure
records or flora diagnostics, update both layers rather than treating one green
test as coverage of the other.

Use `make test-one TEST=<test_name>` during the local edit loop. Run the complete
`make test` only for public contracts, build/test manifests, scheduling,
persistence, shared formats or other cross-component changes. `test-clean-root`
and `test-ci` stay at merge/release boundaries and must not become the default
response to every small fix.

`make test-werror` waits for the vendored raylib headers under the selected
`BUILD_ROOT`. Run it through Make for an isolated or cold build.

Collision changes need two layers: enumerate the relevant block-catalog shapes
in the unit test (including zero-height decorations and a solid control), then
exercise the scripted movement path in the matching Hyprland scene. Do not infer
shape collisions only from a rendered mesh or from one hand-picked block.
