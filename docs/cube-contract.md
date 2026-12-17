# Cube-grid 地表契约

本文定义母星和行星的拓扑版本、方块身份、状态所有权和容量限制。查验收结果和待复核项，请看[项目状态](../STATUS.md)。迁移过程见[执行记录](cube-migration-execution-plan.md)。

母星新建、调试旅行和 V32 读档都使用 `cube-grid/2`。母星的天体编号为 0。行星默认使用 `legacy-map/1`。调试旅行沿用已安装的策略，详见 [ADR-005](decisions/ADR-005-cube-grid-gated-topology.md)。

## 1. 版本矩阵（V 表）

各版本独立递增。`make check-docs` 按[登记表](doc-claims.json)核对其中的源码常量。

| 序列 | 当前值 | 定义位置 | 语义 | 推进条件 |
|---|---|---|---|---|
| 地形生成 | **11** | [`TERRAIN_GENERATION_CURRENT`](../src/world/terrain_generation.h) | 第 11 版在基底上叠加历史火山地形层 | 算法或默认参数改变即递增 |
| cube 基础生成 | **21** | [`TERRAIN_GENERATION_CUBE`](../src/world/terrain_cube.h) | cube 专用采样原语的版本 | cube 采样语义改变即递增 |
| 世界存档 | **V32** | [`WORLD_SAVE_FORMAT_V32`](../src/world/save_format.h) | 保存 `WorldCell` 编辑、`SurfacePose`、展台差量和飞船状态 | 拓扑或字段布局改变时递增版本 |
| 表面拓扑 | 母星 `cube-grid/2`、行星 `legacy-map/1` | [`WORLD_SURFACE_TOPOLOGY_DEFAULT`](../src/world/surface_topology_version.h) | V32 记录实际策略。读取时拒绝使用旧地图的母星存档 | 行星迁移或母星拓扑版本变化时更新 |
| CGA 语法 | 5 / 2 / 3 / 4 / 7 | [cga_voxel.h](../src/world/cga_voxel.h) | 依次为房屋、矿井、地牢、沙漠神庙和中式庭院 | 单类语法改变只递增该类 |

新母星同时使用地形生成 v11 和 cube 基础生成 v21。每面 262144 格，赤道长 1048576 米。V32 中 `TOPOL002` 的母星版本必须为 2，旧母星存档需要重新建档。行星使用地形生成 v11，默认沿用旧地图。V32 的地形版本字段取值从 2 到 `TERRAIN_GENERATION_CURRENT`。

V32 的 `FLIGHT01` 记录驾驶、巡航、制动与母星飞船停靠姿态。`CUBADDR2` 编辑块按 `WorldBlockAddress` 保存完整的 `WorldCell`。`SUBVOX01` 保存母星展台的配方编号、位置、朝向和已删除的细格序号。地表玩家姿态使用 `SurfacePose`。太空和下界使用局部笛卡尔坐标。文件布局见 [V32 存档契约](surface-cube.md#topology-and-save-contract-v32)。

## 2. 身份契约（I 表）

`WorldBlockAddress` 唯一标识方块。业务模块通过 `SurfaceContract` 查询身份、单元格、姿态、区块、采样、邻接关系、区域和覆盖范围。禁止按 `SurfaceTopologyKind` 自行选择后端。

| 维度 | 身份 | 存储 | 备注 |
|---|---|---|---|
| Home 表面 | `surface{bodyId=0, face, u, v, radial}` | 表面编辑存储 | 永不经 map 坐标往返 |
| 行星表面 | `surface{bodyId=seed, face, u, v, radial}` | 表面编辑存储 | bodyId 非零，跨天体隔离 |
| Space | `cartesian{x, y, z}` | 空间编辑 | 不带 face |
| Nether | `cartesian{x, y, z}` | Nether 编辑 | 不带 face |

**跨面规则**

1. `dimension` 决定联合体的有效成员。哈希和相等比较只读取有效字节。
2. 跨面邻接用整数方向折叠（`SurfaceCubeCellNeighbor`）。浮点投影后取整无法保证一一对应。
3. 角点附近不允许假设 U/V 步进可交换。
4. 同一方块在生成、编辑、碰撞、选取、流体和存档中解析为同一身份。
5. 图距离（邻接球步数）**不等于**物理块距离。

跨面建筑以种子、语法和规范表面格确定身份。共享边和角的候选点归相邻面中编号最小的面所有。每个区块独立枚举候选，只向自己的表面格和目标高度段写入。角点的小型建筑沿一条边展开，大型庭院需要能完整展开的地块。

同一立方体站点的结构共享局部原点，水平投影必然重叠。高度范围分离时，地表建筑与地下结构可以共存。高度范围重叠时，两者互斥。旧地图路径仍按平面重叠判断冲突。

房屋和庭院的占地需要避开水体，埋藏通道可以保留。母星编辑区上界为 16384 米，飞行穿过上界时仍检查身体与最后一层方块的交叠。

结构规划的预算覆盖与立方体面片相交的整个地图矩形。矿井允许沿水平方向的 4 种组合延伸。

## 3. 所有权契约（O 表）

| 状态 | 所有者 | 生命周期 | 消费者不得 |
|---|---|---|---|
| 表面快照 `WorldSurfaceSnapshot` | app 组合根 | 世界切换前排空并安装 | world 直接查 space 高层状态 |
| cube 生成上下文 `TerrainCubeContext` | 活动 `SurfaceContract` | 工作队列独立持有引用，直到任务结束 | 让工作线程持有可变世界指针，或由 app 另建长期上下文 |
| cube 编辑存储 | world（主线程） | 运行时在内存中维护，保存时写入 [V32 编辑块](../src/app/game_save.c) | 在工作线程写入 |
| 区块槽位池 | world | 全局固定 625 槽 | 隐藏饱和或静默驱逐 |
| 存档事务 | app | 每次保存/载入 | 留下半写文件，或分开恢复单元格编辑与玩家姿态 |
| 覆盖策略 | world | 每帧调用一次 | 用局部就绪冒充全视锥就绪 |

安装成功后，地表快照模块持有新的 `SurfaceContract`。安装失败时，调用者继续持有新契约，原契约和快照保持不变。旧地图适配器只保存快照与采样模式。立方体适配器持有该地表唯一的长期 `TerrainCubeContext`。

新世界的林地步道使用同一上下文。[步道检查](../src/world/terrain_cube_chunk.c)只为通过初筛的候选生成区段，每条路径最多暂存八个区块列。查询结束时释放全部临时列，成功与失败都不写入活跃区块或编辑存档。

[TerrainCubeContextCreate](../src/world/terrain_cube.c) 在创建上下文时读取 `TerrainGenerationVersion()`，据此设置 `historyEnabled`。采样期间这个值保持不变。切换地形版本前要排空任务并重建上下文，避免旧任务继续使用原版本的输入。

[远景采样](../src/world/surface_lod.c) 使用面上步长选择格和物理宽度。相邻面片跨边查询时使用对方的步长。近海岩柱的起伏在 8 至 30 米宽的采样范围内逐渐衰减，海床、火山岛与水系仍参与计算。这条渲染路径不改变单格地形、碰撞、地图和存档。

在母星海拔超过 240 米的裂谷和海岬的内陆一侧，近景与远景共用裸露岩壁顶部 320 格的[岩层分界](../src/world/terrain_province_internal.h)。原地表仍完整且没有冰层、历史火山岩或沉积物覆盖时，[远景采样](../src/world/surface_lod.c)记录侵蚀造成的岩层偏移。侧壁按页岩、石灰岩和花岗岩的分界分段，洞室、水面和悬岩仍按各自的边界裁切。

[远景缓存](../src/world/surface_far_cache.c)把每个面片存在同一个有界文件 `voxelcraft-far.bin` 中。`SAMPLE_REVISION` 只标识记录格式。[构建规则](../Makefile)对 [FAR_SAMPLE_SRC](../mk/modules.mk) 中各编译单元的预处理结果计算 SHA-256，自动跟踪间接包含的头文件。新增地形采样模块时把它列入 `TERRAIN_CUBE_SRC` 或其引用的源文件组。时间戳、构建目录和独立的界面改动不影响指纹。

缓存键包含生成器指纹、地形模式、行星参数、火山历史开关、种子、天体、拓扑、面片位置和步长。读取时逐条比对键并检查校验和与地层范围。不同构建可同时访问文件，旧记录、槽位冲突和残缺写入都触发重新采样。独立编译未提供指纹时直接采样。运行 `make test-one TEST=test_far_cache` 可在临时目录中验证相同版本、不同生成器的进程不会复用旧记录。

[大型地层](../src/world/terrain_layers.h)以有符号径向格为单位。`[low, high)` 包含下界，`waterEnd` 为洞内水面上界，等于 `low` 时洞内干燥。洞厅从低到高排列，之后才是分离岩体。相邻区间至少隔一格，最底层保留基岩。地表侵蚀穿顶后从最高的洞厅向下逐层剥离。`elevation` 仍指地面，`SurfaceContractSample.layers` 携带额外空间。地形与装饰的净空高度只对地面有效。飞船与相机读取未发布列时用 `SurfaceContractOpenAir` 排除悬岩，已知编辑优先。

[区块列](../src/world/terrain_cube_chunk.c)取所有格的最高地面或水面，以及最低悬岩底面。只有完全夹在两者之间的区段才进入 `[cubeGapFirst, cubeGapEnd)`。已生成的树木和结构保留原区段。其余区段沿用[露天空气的发布流程](../src/world/chunks_cube.c)，先恢复玩家编辑和水量。地下洞厅、悬岩内部及紧挨边界的半空区段仍按原流程生成。

在母星没有显式地层的部分陡坡，[剖面采样](../src/world/terrain_cube.c)从地面下 32 米开始，每隔 16 米探测干燥洞室。遇到空气与岩石的交界后用二分查找定位边界。通常探到地面下 512 米，未闭合的洞室最多再向下探 512 米。[近景](../src/world/terrain_cube_chunk.c)和[近端远景](../src/world/surface_lod.c)共用这些边界，最多保留三段。16 米以内的薄岩和小隧道可能漏采。碰撞仍按原始方块判断。

近景只预取露出的面、水面、临近空腔的侧壁及其相邻区段。远景保留 32 格浅层掩码，跨越较厚地层时直接走到下一道边界。每列最多三段，远景缓存读取时验证数量、顺序、范围、水位和洞层标志。跨区块交界的两侧分别解析暴露区段，空侧只登记已知空气。岩溶脊内的上下两个洞厅在竖井处合成一段。`lowerMask` 逐位标出下层，`shaftMask` 标出其中与上层相通的竖井。即使湖水退到干岸，标志也不依赖水深。地表侵蚀每移除一段洞顶就清除相应标志。悬岩的岛顶和底面使用同一地点的独立高度，避开地表与河床。

## 4. 容量契约（C 表）

| 预算 | 值 | 来源 | 行为 |
|---|---:|---|---|
| 最大渲染距离 | 12 区块 | `MAX_RENDER_DISTANCE_CHUNKS` | 硬上限 |
| 区块槽位 | **625** = (12×2+1)² | `MAX_ACTIVE_CHUNKS` | 固定池，不动态扩张 |
| 覆盖枚举上限 | 4096 | `SURFACE_COVERAGE_MAX_CANDIDATES` | 枚举容量，非准入容量 |
| 覆盖物理半径 | 208 块 | `SURFACE_COVERAGE_MAX_RADIUS` | 地面覆盖，不含高空视锥承诺 |
| 实测最大请求 | **1560** | `test_surface_coverage` | **超过 625，真实路径会饱和** |
| cube 编辑上限 | 1,048,576 | `WORLD_CUBE_MAX_EDITS` | 超限拒绝，不静默丢弃 |

请求超过容量时，`SurfaceCoverageCollect` 返回 `saturated=true`，保留最近的 625 项。报告和测试须遵守以下规则。 <!-- volatile-counts:allow -->

1. 饱和时要注明覆盖范围受限，并写明保留策略。
2. 诊断分别报告 `requested`、`admitted`、`ready`、`pending`、`missing` 和 `saturated`。
3. `duplicates` 统计当前世界代次的常驻列已满足的请求。`stale` 统计本轮驱逐并等待替换的旧代次常驻列。

### 4.1 旧经纬网格的极点覆盖（2026-10-22 实测）

旧网格的每个纬圈都分成 1024 个区块。越靠近极点，纬圈越短，单个区块越窄。

| 距极点 | 整圈物理长度 | 单区块宽度 | 铺满该半径所需区块 |
|---:|---:|---:|---:|
| 16 块 | 100.5 块 | 0.098 块 | ≥1024（超 625） |
| 32 块 | 201.1 块 | 0.196 块 | ≥2048 |
| 64 块 | 402.1 块 | 0.393 块 | ≥4096 |

2026 年 10 月 22 日，旧经纬网格在渲染距离 12 时，极点覆盖范围只有 0.23 块宽、400 块高。把距离调到 64 后，槽位增至 16,641 个，覆盖范围也只有 1.19 块宽、2064 块高。增加槽位无法消除经线在极点收敛的问题。

立方体网格将极点放在面内。覆盖请求仍可能超过槽位上限，调度器按物理距离优先保留近处的列。覆盖与画面验证见[六面矩阵](performance/cube-surface-matrix-2026-11-10.md)。

## 5. 诊断与验证

完整字段表见[调试脚本参考](debug-dsl.md#runtime-namespaces)。核对一次观测时，先确认 `stream.cube.active` 和 `stream.cube.available`，再比较 `stream.cube.observation_sequence` 与 `render.coverage.observation_sequence`。两者一致时，才能把调度计数和绘制计数放在一起分析。

| 要核对的内容 | 判断依据 |
| --- | --- |
| 地形和碰撞 | `stream.surface_ready` 和 `stream.cube.local_terrain_ready` 只反映局部就绪。`stream.cube.ready` 统计已生成地形的准入列。 |
| 网格细节 | `stream.cube.target_lod_ready` 统计达到目标细节的列。`stream.cube.target_lod_missing_sections` 统计仍有缺口的区段。 |
| 绘制 | `render.coverage.*` 分别记录主视图和阴影的裁剪与提交。两者只能裁剪最近一次观测的准入集合。 |
| 饱和 | 饱和时不能断言 `requested == admitted == ready`。即使所有准入列都就绪，也不能据此推断整个视口已覆盖。 |

`stream.cube.visual_ready` 只描述局部地形和网格就绪情况。新增字段应保留原有字段的名称和含义。跨面、存档与回滚用例见[拓扑回放](../tests/test_surface_topology_e2e.sh)。

## 6. 历史记录

2026 年 10 月 22 日的 G0 检查涵盖版本、身份、所有权、容量和调试字段。原始方案与当时的限制见[早期激活计划](cube-activation-plan.md)和[进展报告](project-progress-2026-10-20.md)。后续阶段的验收条件见[母星迁移计划](cube-migration-execution-plan.md#3-acceptance-gates)。
