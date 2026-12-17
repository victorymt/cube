# 架构总览

这份文档讲清楚三件事：代码分成哪几块、块与块之间允许怎么依赖、一个游戏帧里各块按什么顺序跑。它写的是必须保持的边界，不判断今天什么能用，后者只看 [STATUS.md](../STATUS.md)。

决策背后的取舍记在 [ADR 集](decisions/README.md)，阶段实现与验证证据记在 [架构记录索引](architecture/README.md)。三者冲突时，边界以本文与 ADR 为准，当前状态以 `STATUS.md` 为准。

`app` 在 `GameRuntimeInit` 选择窗口模式，`GameOpenSession` 在创建图形上下文前应用。鼠标捕获与指针移动统一经过 `game_window.h`，隐藏会话保留渲染循环并跳过音频设备初始化。

`app` 在启动区块线程前读取母星 GLB，在线程退出后释放。`world` 只读模型三角形，用任务中的种子和地形快照合并到精细网格，再做曲面投影。装饰沿用实体网格的上传、阴影与回收流程，不增加碰撞体或存档记录。

新世界由 `app/game_world_transition.c` 在遗迹目录记录的林地中查找落脚点。先按球面切线方向检查地形列与树根，再由 `world/terrain_cube_chunk.c` 按最终生成的方块验证十米步道和林缘净空。搜索失败时按环带寻找干地。

母星山脊由 `world/terrain_mountains.c` 按世界种子和球面方向生成。`world/terrain.c` 先将山脊并入内陆基础高度，再交给水系计算分水岭和河道。`world/landform_relief.c` 沿汇水主干查找鞍部，粗图和剖面随不可变地形上下文释放。远景与近处区块共用同一套地形列采样。构建时根据[采样源码及其头文件](../mk/modules.mk)生成指纹，远景读取[磁盘缓存](../src/world/surface_far_cache.c)时逐条核对，避免跨分支复用旧地形。

`world/terrain_province.c` 在汇流前把裂谷、火山、冰川、孤峰和海崖叠入基础地貌。每个采样点只查看相邻八个候选位置，地形列记录下切后的冰层厚度。精细区段和远景读取同一份厚度，在雪盖下保留冰壁与基岩的边界。

[大型地层](../src/world/terrain_layers.h)在地面高度之外记录洞厅、地下水位与分离岩体。精细区段、远景网格和地表查询共享有序区间，远景还保留浅层细洞掩码。飞船和相机在未加载的高空列中先核对编辑，再检查地面净空和独立岩体。详见[地层边界](cube-contract.md)。

[冰川](../src/world/terrain_glacier.c)先切出宽谷，按纬度和谷底高度计算残冰，再将地表交给水系。河道在交汇处沿主支流的流向弯曲，弯道内岸形成浅滩。[海蚀洞](../src/world/terrain_littoral.c)在汇流后沿海岬开口，避开已有水道和洞层。采样间距达到 32 米时省略海蚀洞。

[选址查询](../src/world/terrain_site.h)返回母星自然地面及下方八米的方块。坡度采用四邻格中最大的高差与球面格距之比，长期湿度结合岩土、坡度和汇水量估算。地表植被与 `site.*` 读取同一份选址规则。

母星精细窗口和远景各有独立的后台队列。精细窗口随离地高度缩小，远景以六面稀疏四叉树覆盖地平线。每个远景网格记录双精度锚点，绘制时先减去相机的球心坐标。`SurfaceDrawView` 再将水平绘制原点移到距相机每轴不超过 32 米的整数位置。地形、远景、巨构、透明面与投影使用同一帧的局部相机。地图寻址保留整数偏移，水波用偏移还原相位。地形、水面和云层在 512 米外共用对数深度。`world` 持有地形快照并构建网格，主线程回放编辑、采集边界、上传模型并在切换世界时取消旧任务。

首次进入母星或远距离跳转后，[远景选择](../src/presentation/render_horizon.c)先构建一套低密度网格，保留相机脚下的精细采样。完整一批交给绘制端后，加载提示消失。下一批细网格仍可在后台生成。`farPublished` 统计已交接的瓦片，包含离开视野和被精细列接替的部分。

每片远景采用 16×16 个采样点，按球面投影后的格距细分。相邻边的分辨率随本批请求冻结，旧网格一直保留到替换批次全部就绪。新旧批次共享形状和边界都没变的网格。精细列只接替同一范围的一米采样网格。飞船巡航时精细窗口按速度收缩，远景沿实际位移预取最多 64 米，额外保留背后的视距。

母星陆地、水面和遗迹共用跨度 40.96 公里的日照投影。中高画质在需要时分配第二张阴影图。远景地形沿用主画面的新旧网格交接，投影按光源方向裁剪，镜头背后的山脉也能向前方投影。移动时把当前切平面变换回上次投影的参考系。光照方向或位置变化较大时立即重绘，普通移动和网格更新分批处理。近景 128 米投影继续处理方块和植物。

风车的两个刚性部件只在图集就绪后上传一次。`world/home_windmill.c` 在母星地表检查地基、落差和旋转净空。`presentation/windmill.c` 按区块槽位缓存选址，槽位代次、种子或区段内容变化时重新判断。主视图与阴影在各自的裁剪范围内共用当帧姿态，塔身和叶轮分别计入实体绘制和三角形计数。退出时在释放图集前释放模型。

`world/subvoxel.h` 提供独立的局部细分体素接口。调用方提供普通格快照，`world` 负责裁切形状、记录材质与归属、撤销编辑，并通过回调返回外露面。`presentation/subvoxel_mesh.c` 根据这些面生成球面网格，每个普通方块宽度铺一张材质贴图。`world/subvoxel_scene.c` 持有母星展台和删除记录，接入普通方块撤销栈和 V32 存档。`world/subvoxel_query.c` 让选取、扫掠和渲染共享投影顶点。`presentation/subvoxel_gallery.c` 按修订号重建主画面和阴影共用的模型。普通区块卸载时展台仍由世界持有。

`world/coastal_rock.c` 和风车共用区块哈希，分别占用不同区块。裂岩只读取海平面所在区段的水量、支撑和净空。`presentation/coastal_landmark.c` 缓存选址和当帧姿态，按需上传两档共享网格。自然裂岩和 `render rock lod final` 预览都参与地形光照、阴影和水体深度计算。共享模型在渲染器关闭时释放。

`render debug clay` 使用正常画面的地平线、实时细节层级、深度范围和阴影。地形、巨构和水面采用灰色几何光照，保留镂空轮廓，跳过天空、云、实体、特效和后期处理。`hud visible off` 隐藏交互提示与界面，便于同机位复拍。

`render debug lod-reference` 单独绘制一帧。`world/surface_lod.c` 借用当前世界的生成上下文，在主线程逐区块生成、回放编辑、提取径向段并释放临时区段。`presentation/render_lod.c` 按固定球面地址生成网格，切换回常规绘制或退出时释放样区。

`render rock` 仅用于调试。`core` 解析参数，`app` 分发命令，`presentation` 在主线程持有网格或三维纹理。样品在不透明地形之后、水体复制深度之前写入命中深度。切换样品时只释放诊断专用资源。

## 目录与组件

生产代码全部位于 `src/` 下的七个目录，每个目录就是一个构建组件，由 `mk/components.mk` 的 `COMPONENT_NAMES` 枚举，各生成一个独立静态归档 `build/<variant>/modules/<name>.a`。

| 组件 | 职责 | 不负责 |
| --- | --- | --- |
| `core` | 中性基础设施：配置常量、模拟时钟、原子写与事务读、性能计数器、调试通道、插件宿主、中性效果与状态提示、渲染资源计量 | 任何领域知识（方块、区块、行星、生物） |
| `world` | 体素世界：方块分类与编辑存储、区块生成与网格、流式加载、拓扑与表面几何、actor motion/collision、environment query、规则注册/应用、surface/body/system/render/save frame 转换、地形与岩层、天气、水文、辐射、火山与岩浆、流体、下界 | 渲染与音频，玩家操作 |
| `space` | 行星系统：恒星目录、轨道、行星剖面与光照、空间区块、着陆与起飞目标选择 | 世界生成细节，渲染 |
| `ecology` | 生态：养分与种群、演化目录、实体行为与姿态、区域历史 | 实体渲染，区块存储 |
| `gameplay` | 玩家与操作：统一 Player ground/water/space/floating motion pipeline、Player 状态 commit/hash、相机 rig、交互、背包、飞船飞行、相册数据、地图标记、角色与结构物理 | UI 绘制 |
| `presentation` | 表现层：渲染、云与天空、粒子与音频、环境表现合成、各类 HUD 与面板 | 模拟状态的所有权 |
| `app` | 组合根：`GameRun`、帧循环、fixed-step 调度与输入 staging、世界切换、存档编排、调试 DSL 与截图、性能路线 | 领域策略 |

Cube CGA planning unfolds the target column onto nearby anchor faces and clips grammar operations to the requested column or radial section.

Cube column content follows `base terrain and water -> shoreline and ground cover -> cube-native Home trees -> CGA`.
母星的树根使用 `SurfaceAddress`。近景和中景从区段快照取得木材与叶片的归属。`world/home_tree_wood.c` 根据剩余原木生成根部、树干和树枝，`world/chunks_tree_wood.c` 把外露面追加到已投影的实体网格。近景树叶单独参与风动。`world/home_tree_query.c` 按同一配方处理选取和碰撞，`app` 提供库存回调，`world` 在采集、撤销和重做时同步更新原木与库存。

`src/app/main.c` 只有一行函数体，转调 `GameRun`；`make test-architecture` 会拒绝它变长。

## 依赖方向

规则可以从代码里直接读出来，也可以跑 `sh tests/test_architecture.sh` 验证。核心约束有四条：

1. 只允许单向。`core` 不 include 任何上层组件的头；只有 `app` 可以 include `app/` 头；`gameplay` 不 include `presentation/`；`presentation` 不 include `app/`。
2. 局部 include 必须带模块前缀。`#include "world/chunks.h"` 合格，`#include "chunks.h"` 会被拒绝，`raylib.h`、`raymath.h`、`rlgl.h` 除外。
3. 跨域只走窄接口。`world` 读表面状态走 `world/world_surface_snapshot.h`，不直接调 `space` 的高层 getter；`space` 需要 `ecology`、`gameplay` 时只能经过 `space/space_dependencies.h` 这个显式汇聚点；`world` 消费生态运行时只能经过 `world/ecology_hooks.h` 的回调。`world/chunk_types.h`、`world/world_environment.h`、`world/world_extension.h`、`world/world_persistence.h`、`world/chunks.h`、`world/nether.h`、`world/weather_model.h`、`world/weather_impact.h` 不得 include `space/` 或 `ecology/`；`world/chunks.h`、`world/nether.h`、`space/space.h` 不得 include `presentation/`。`world/terrain.h` 内嵌 `PlanetSurfaceSample`，是这条规则的已知例外，也是 `world ↔ space` 值类型循环的来源。
4. 表面消费者只走 `world/surface_contract.h`。identity 用 `SurfaceAddress`，值用 `WorldCell`，连续状态用 `SurfacePose`，chunk/section 用 opaque handle；不得在 ecology、gameplay、presentation 或普通 app 逻辑中按 `SURFACE_TOPOLOGY_CUBE_GRID` 分支或直接调用 legacy map/cube chunk API。`tests/test_surface_contract_boundaries.sh` 校验精确文件 allowlist。
5. 公共头不暴露可变全局。`src/**/*.h`（`*_internal.h` 除外）中禁止出现可写的 `extern` 变量声明。

实测依赖矩阵与头文件扇入用下面的命令查，不要记数字：

```sh
python3 scripts/coupling-report.py
```

截至 2026-10-27，这份矩阵里还有三对互相 include 的组件：`world ↔ space`、`gameplay ↔ space`、`ecology ↔ space`。它们都是值类型循环，不是行为循环：`world/terrain.h` 按值内嵌 `PlanetSurfaceSample`，而 `space/planet_surface.h` 按值内嵌 `VolcanoTerrainSample`；后两对的逆向边只经过 `space_dependencies.h`。判断与代价见 [耦合度复查](architecture/21-coupling-review-2026-10-24.md)。

`world` 是全仓库的共享内核：`world/terrain.h`、`world/world_environment.h`、`world/chunks.h`、`world/world_state.h` 被六个组件读取，`world/surface_topology.h` 被五个组件读取。这让 `world` 的改动重建面很大，也解释了为什么 `world` 的类型层被拆成一个个叶子头：[world 类型解耦记录](architecture/24-world-type-decoupling-2026-10-25.md)。

## 构建结构

Make 是唯一的构建系统。`mk/modules.mk` 按目录通配出源文件列表，`mk/components.mk` 把它们映射成七个归档，`mk/tests.mk` 用 `define_test` 声明每个测试自己的源码闭包，`mk/plugins.mk` 展开 `plugins/manifest.mk` 里的插件条目，`mk/raylib.mk` 负责内置的 raylib，`mk/deps.mk` 是系统依赖的唯一声明处。

母星地表契约拥有[文明遗址目录](../src/world/monument_atlas.c)，在安装地表前根据地形快照选址，卸载时随契约释放。访问方通过 `SurfaceContractMonuments` 借用目录。每个遗址有独立的球心切线系、米制尺寸和地基剖面。[选址测试](../tests/test_monument.c) 使用生产地形采样器复查不同种子和地图原点。

[构件生成](../src/world/monument_shape.c) 按遗址分组输出有向盒。角色扫掠、相机遮挡和选取射线查询完整的实体。[遗迹渲染](../src/presentation/render_monument.c) 按距离叠加主体、框架、步行细节，主视图与阴影共用网格。世界切换时清理旧代资源，碰撞查询不依赖网格是否已上传。地表区块仍只负责地形与方块。

[轨道环](../src/world/monument_orbit.c) 取天柱的径向和横向为轨道平面。128 个扇段分别使用球心坐标的局部切线系，端点在角平分线处相接。短程碰撞只检查最近的扇段和两侧邻段。天柱和所有扇段共用一个目录项。

构建要点：

- 每个 `.c` 编译成一个对象和一个 `.d` 依赖文件，头部改动按真实依赖传播。
- 母星地图采样按地形版本选择山脊算法。独立地貌测试通过 `WORLD_SURFACE_SNAPSHOT_SRC` 链接版本查询，立方体区块线程直接使用方向采样。
- 测试专用开关按目标设置。例如流体用例通过 `VOXELCRAFT_FLUID_TESTING` 限制编辑表容量，正式构建不提供这个入口。
- 每个测试只链接自己声明的源码闭包，不是整个 `world` 归档。测试直接调用的函数若依赖别的模块（如地址校验在 `surface_topology.c`），要显式加进该测试的闭包，缺了只会在链接期报错。
- 可执行文件由七个归档经 `-Wl,--start-group ... --end-group` 链接而成，跨组件调用不需要暴露私有头。
- `BUILD_ROOT` 决定产物根目录，`BUILD_VARIANT`（`normal`/`sanitize`/`coverage`/`ci`）区分标志集，变体之间不共享对象。
- `build/<variant>/.build-config` 记录有效编译配置的指纹，命令行覆盖了 `CFLAGS` 之类的变量才会触发全量重建。
- raylib 是内置的固定版本加校验和，与宿主机装了哪个版本无关，原因见 [ADR-001](decisions/ADR-001-vendored-raylib.md)。
- 水文插件读取活动模拟区域内的采样格，采样点由宿主选择。可选扩展编译成独立 `.so`，运行时用 `--plugin-dir DIRECTORY` 加载，见 [ADR-002](decisions/ADR-002-plugin-abi-and-services.md)。

## 一个帧的执行顺序

`GameOpenSession` 在 `src/app/game_session.c` 中管理窗口创建和插件、跟踪的失败清理。`GameStart` 在会话成功后依次启动工作线程、模拟与呈现。退出时先停止生态线程并完成必要的存档，再关闭区块线程和释放 GPU 资源。完整顺序见 [ADR-003](decisions/ADR-003-save-format-and-transactions.md)。

`GameRun` 的主循环在 `src/app/game.c`。每次迭代先取帧时长与调试命令（`GameDispatchDebugCommand`），再调用 `GameUpdateFrame`。顺序本身就是契约：模拟不能看到本帧还没准备好的区块，渲染不能看到半上传的网格。

[无窗口回放](debug-dsl.md#running-the-simulation-without-a-window)沿用同一游戏循环。`--debug-simulate` 跳过窗口、音频和绘制，用脚本输入驱动每次 1/60 秒的更新。两种模式在地表出生时都要等碰撞数据就绪，性能基准沿用原来的起步方式。无窗口回放在移动中缺少本地碰撞数据时也会等待。`debug.frame` 统计更新帧，`debug.simulation_tick` 只累计已完成的模拟步。追踪中的 `simulation.pause_reason` 区分玩家暂停、地形加载和生态补算。无窗口回放按当前界面筛选 `ui key`，开局、暂停和恢复沿用游戏的键盘事件分发。着陆时按 `Esc` 会完成进场，游戏保持运行。只有鼠标点击需要窗口尺寸来判断命中位置。若生态补算在当前帧完成，首个步行模拟步会重新检查输入限制。限制解除后，从当前帧读取仍按住的键，已松开的键不会补发，跳跃等按键事件只消费一次。

常驻调试可在隐藏的 `--debug-stdin` 会话中启用 `--debug-on-demand`。没有脚本和待完成的调试操作时，`GameDebugAwaitWork` 在递增帧号前读完缓冲输入，再阻塞等待指令。工作线程仍可完成已有任务。恢复后每步仍按 1/60 秒推进，空闲期间不补帧。

调度中的 Debug View 另启用 `--debug-idle-png`。`GameCaptureScreenshot` 在截图帧回读像素并序列化报告，最多暂存一张图。`GameDebugAwaitWork` 确认后续帧和延迟操作已完成后发出 `capture cpu`，由客户端释放 GPU 锁。游戏主线程随后编码并写盘。会话内的下一批仍须等待当前批次校验和发布完成。

[Debug View](development.md#debug-view) 分开记录会话内等待、跨进程 GPU 排队与实机采集时间。引擎从当前输入块开始计量场景准备时间，在 `GameRenderFrame` 前后测量截图帧的绘制时间，随后分别计量像素回读、PNG 编码和文件写入。同镜对照只申请一次 GPU，释放后再核对两张报告和发布照片。

母星首次进入和读档时，`GameTerrainArrivalPending` 在第一帧绘制之前就阻止模拟前进。远距离跳转则要等绘制端发现原有网格已失效。等待期间地形任务继续，步行和飞船的输入时窗保留剩余帧数。第一套网格交付后恢复，模拟时钟不追赶加载用时。

1. `InputSourceCaptureFrame` 采集本帧输入。区域地图的点击和拖动使用这份 `InputFrame`，调试回放和鼠标操作共用图钉拾取与缩放路径。随后应用待生效的 worker 重配置，性能路线按帧号驱动玩家。
2. 更新世界流式：提交生成与网格任务，消费已完成的生成结果，在预算内上传网格。
3. 推进固定步模拟：`GameAdvanceSimulationFrame` 经 `SimulationClock` 消费固定步；`GameWorldSimulationUserPaused` 覆盖的暂停、相册、图片导入、背包、地图、着陆过渡与生物图鉴都不消费模拟步。
4. 处理交互与方块编辑，重建脏网格。
5. 合成环境表现、采样天文与光照、更新生态视觉。
6. 插件 `on_update`，随后渲染整帧，插件 `on_render`，最后截图与调试追踪落盘。

模拟时间只从 `core/simulation_clock.h` 的固定步里来，不从 `GetFrameTime()` 直接积分；单帧最多追赶有限步，超出部分丢弃，避免死亡螺旋。约定与限制见 [统一模拟时钟](architecture/00-simulation-clock.md)。

母星的多样地形在最终视图使用球面远景。`game_environment.c` 在 `distantTerrain` 有效时把海平面半径和消光系数交给渲染器。天空、地形、水面和巨构共用 [球面空气路径](../src/presentation/aerial_perspective.h)。先绘制天空、星空和日月，再绘制有深度的场景。天体移到山后就会被山体遮挡。

`PreparePlanetClouds` 在世界绘制前保存当帧的云层高度、覆盖率、风场位移和相机切平面方向。地表、水面、巨构沿日照方向计算 [云影](../src/presentation/cloud_field.h)。体积云使用同一份状态，通过场景深度截断穿过球壳的视线。世界代次变化时清空云属过渡和风场位移。

[遗迹运输船](../src/world/monument_traffic.c) 使用遗址的局部米制坐标。勘测时检查三条航线与地面的高差。渲染时从模拟时间和遗址种子求位置、朝向与侧倾，三艘船共用一个模型，深度和雾效沿用巨构。静态碰撞查询只读取遗址建筑。

[母星飞行](../src/world/flight_motion.c) 沿大圆移动并平行移动航向和速度。在每个切平面上，把船体扫过的范围投到所有可能相交的立方体面。方块用径向与水平投影的接触时间求交，巨构、树木和细分物体沿用角色的连续碰撞。超出编辑高度后跳过地形，保留轨道环与天柱。碰到未解析的地形先停船。

[母星驾驶](../src/gameplay/ship_planetary.c) 以米和秒计算推力、速度限制和刹车距离，里程只累计船体扫掠实际通过的路段。切换至星系时先把速度换算为星系单位，再叠加母星公转速度。切换参考系会清除巡航和制动状态。母星地表保持绘制到 400 公里的交接帧。星系的地球按半径比换算起始距离，天体物理参数沿用星系模型。返航在原经纬 396 公里处清零相对速度并交回驾驶权，下降时复用船体扫掠和燃料计算。其他天体继续使用辅助着陆。

[移动参考系](../src/world/moving_frame.h)描述同一模拟时刻的刚体树。父级保存局部原点和三条正交轴、原点线速度与角速度，单位为米、米每秒和弧度每秒。先将地表姿态转换到所属天体的坐标系，再把空间站、停靠的船和乘员依次挂在父级下。切换参考系时只走到最近共同祖先，船内位置不会叠加天文尺度的公共偏移。旋转带来的线速度用角速度与相对位置的叉积求得。参考系索引仅在这一帧有效，调用方负责时间、实体生命周期与持久化。[往返测试](../tests/test_moving_frame.c)覆盖旋转、嵌套、极区运动与毫米级相对位置。

[航点导航](../src/gameplay/map_markers.c)用飞行员的球面位置和标记计算大圆距离。接近速度取速度在目标方向的分量，按当前高度换算为地表速度。[飞行仪表](../src/app/game_hud.c)和[调试查询](../src/app/game_debug_ship.c)共用同一次序的计算。飞到目标正上方或对跖点附近时不显示转向。

[摄影模式](../src/app/game_photo.c)保存玩家的视角和界面状态，将相机作为流式加载中心。摄影期间冻结模拟和输入，退出时先让流式加载中心回到玩家，再等待原地地形可用。摄影机可以穿过方块。

[自动巡航](../src/gameplay/ship_autopilot.c)按大圆航向采样地表和悬岩上界。飞行时仍以实体扫掠判断接触。手动转向、航点丢失和读档的处理由同一控制器完成。相机将步行动作叠加在手动瞄准方向上。

[地图](../src/presentation/homeworld_map.c)按视图和所选地层更新栅格。等高线由相邻采样插值得到。日志复用地图标记的存档。进近仪表以船体副本向下及沿速度方向扫掠，最大探测距离 64 米。

[轨道视图](../src/presentation/home_orbit.c)以母星返航点为基准，把星系相机转换到地表的米制坐标。母星与星系连续切换且种子相同时，[地平线](../src/presentation/render_horizon.c)可以复用已完成且未经编辑的整球网格，每面 16 片。旧的生成任务不会带到新世界。[云层](../src/presentation/render_clouds.c)保留风移和过渡状态。直接从太空读档时按种子和返航点重建地表、水面和巨构，云场从晴空开始。

[垂直降落](../src/gameplay/ship_autopilot.c)与航点飞行共用控制器，同一时刻只能启用一种模式。[进近扫描](../src/gameplay/ship_approach.c)在预计接地点检查整个船底和离舱位置。每个物理步都复核地面高度、液体、净空与刹停距离，最终接触由船体扫掠判定。

[地表飞行](../src/gameplay/ship_planetary.c)按本次驾驶的载荷选择推进参数。制动提示、航点前视距离和自动降落共用该配置的停车距离。调试用重载保留原船体和主推力，侧向推力上限降至主推力的 40%。[存档](../src/gameplay/ship_save.c)保留制动请求，重载读档后使用标准配置并退出巡航。

[地质侧栏](../src/presentation/map_geology.c)按种子、生成上下文代次和勘测点的天体、面及格坐标缓存四层岩芯。选点改变时，从天然地面、悬岩顶面或洞底承重格开始，每米读取一个方块。切层和拖动深度游标复用缓存。地表湿度与坡度取自选址查询，材料参数取自方块表。

[驾驶输入](../src/app/game_flight_input.c)在每个渲染帧处理一次按键边沿与鼠标位移。[飞船](../src/gameplay/ship.c)按固定物理步更新持续推力。打开暂停菜单或地表地图时保留飞船速度。关闭界面的当帧不把鼠标位移交给飞控。

[区域地图](../src/presentation/homeworld_map.c)为平面图和三维图共用 64×64 列天然地形采样。旋转时只更新投影，切层时从原有列中选择地表、悬岩或洞底。[三维地势图](../src/presentation/map_relief.c)按三角形绘制颜色、深度和表面类型，用同一深度反算点击位置。勘测点保留世界坐标，地质侧栏另查该位置的天然方块。

## 线程模型

主线程独占窗口、OpenGL 上下文与所有 GPU 资源。模拟与网格构建在线程里完成纯数据计算，主线程只做上传。

| 线程 | 数量 | 职责 | 边界 |
| --- | --- | --- | --- |
| 主线程 | 1 | 输入、交互、固定步模拟、环境、渲染、上传 | 唯一可以碰 raylib 的地方 |
| 区块 worker 池 | 上限 `MAX_CHUNK_WORKER_THREADS`（8）；默认取 CPU 数的一半，至少 2 | 地形生成与网格构建共用同一个池，网格与生成交替优先 | 只读任务快照，不回写世界状态 |
| 生态种群 worker | 1 | 区域种群演算 | 结果交回主线程提交，可被取消 |

上传有预算：主线程每帧用于网格上传的时间上限由 `ProcessFinishedMeshJobs` 的 `uploadBudgetMs`（当前调用点为 2.0 ms）控制，超预算的任务退回队列并记 `upload_budget_exhausted`。生成上下文是引用计数的不变快照，worker 拿到后不得再读当前世界。设计记录见 [ADR-006](decisions/ADR-006-chunk-streaming-and-mesh-pipeline.md)。

## 状态所有权

几条容易越界的边界，各自有唯一所有者：

- 表面身份与拓扑策略由 `app` 在排空区块 worker 后安装成不可变快照（`WorldInstallSurfaceSnapshot`），`world` 只读。
- 方块编辑的持久化内容由 `world` 提供编解码，`app` 负责调用顺序与事务（`SaveIoWriteAtomic`、`SaveIoReadTransactional`）。跨模块的保存与恢复只允许 `app` 协调；暂停菜单收到保存成功的返回值后才退出。
- 音频、粒子、提示这类表现副作用由领域层发布中性事件（`core/game_effects.h`、`core/game_notice.h`），`app` 在两个帧边界 `EffectDispatchPending` 分发给表现层。领域层直接调 `AudioPlay*` 或 `ParticlesEmit*` 会被边界测试拒绝。
- 渲染资源计量（`core/render_resources.h`）与物理光照值（`world/world_lighting.h`）属于中性数据，`world`、`space` 可以发布，合成与回退在 `presentation`。
- 天气只以物理采样值过界（`WeatherFieldSample`），视觉推导在 `presentation/weather_presentation.c`。
- 运行时 `WorldRuleSet` 由 `app/GameRuntime` 拥有并初始化；`PlayerWorldOps` 只绑定它的稳定指针，通过组合 environment sample 读取 active body 的水/重力结果，不写规则表或世界状态。真实规则消费由链接 `player_world.c` 的 Player 集成测试验证。
- Player save/load 在 app 边界通过 `WorldFrameSaveId()` 和 `WorldFrameTransformPoint()` 标记并验证 local ↔ save-local；renderer 使用 camera 与 topology-native local-world transform，只有真实 camera-frame 数值消费者才使用 camera-relative API。
- Tornado 力场作为 `WorldEnvironmentSample.tornado` 在 chest offset 处采样；app external-force response 只消费该样本和组合 water state，不再单独查询 tornado/Player water。遮蔽、介质阻力和速度限制仍归 gameplay。
- 物理输入只有一个采集边界：`app/input_source` 调用 raylib 输入 API 并把结果封成当帧不可变的 `InputFrame`；`core/input_event` 定义事件类型、帧快照与独立的消费状态。注入点击以移动、按下、抬起三个事件一起入队；空间不足时整次点击失败。上层只读事件并标记消费，不各自轮询同一份原始输入。

## 观测与调试边界

调试不是边角料，它是这个仓库的主要验证手段，因此有一条横切的路径：

- `core/debug_control.*` 定义命令面与 `DEBUG_CONTROL ready` 行，命令组由 `DebugControlCommandGroups()` 生成，文档与运行时靠它对齐。
- 启动页的确定性点击探针由 `ui click X Y` 经 `app` 注入；指针、命中与绘制诊断通过 DSL 运行时字段读取，不依赖桌面级点击工具。
- `core/debug_dsl.*` 是解析器与执行器，不含游戏知识；`app` 通过 `DebugDslCallbacks` 注入变量解析与命令执行。语法、命令目录与运行时字段见 [Debug DSL](debug-dsl.md)。 命令名只允许 `core/debug_control` 解码：`test-dsl-authority` 从该文件的 `sscanf` 里取出命令名，任何别的文件在 `scanf` 格式串里再写一次就失败；它自己由 `test_dsl_authority_selftest.sh` 用夹具验证。
- 截图与同名键值报告由 `app` 写盘（`F10` 或 DSL `screenshot`），性能路线由 `--perf` 驱动并对照基线判定回归，见 [地形性能](terrain-performance.md)。
- 固定相机的 `stream profile` 由主循环标记背景、世界准备、阴影、主场景、其余绘制、交换及帧末统计的边界。`core/perf` 在同一批慢帧上分别汇总墙钟和主线程 CPU 耗时。字段口径见 [调试 DSL](debug-dsl.md)。
- 两次测量是否真的不同，由 `scripts/perf-compare.sh` 判定：差值不超过基线自身波动就不算结论，预算只剩噪声带宽内的余量也不算达标。规则与命令见 [性能比较](performance-comparison.md)。
- 文档门禁把文档当代码验收：登记表、tier、陈旧检测与运行时名字探针，见 [ADR-004](decisions/ADR-004-documentation-truth-gate.md) 与 [文档规则](documentation-rules.md)。

场景脚本在隔离目录里跑，避免覆盖玩家存档与设置，入口是 `scripts/run-scene.sh`。临时 C 探针统一走 `tools/probe/probe.sh`：它沿用项目的编译链接参数，并从场景 DSL 取 `surface address` 由引擎解析后打印，探针自行推导的位置若与场景不符会被拦下，避免拿错位置的采样当成结论。主世界的河流、湖泊、干河道与阶地由 `make test-landform-home-e2e` 在图形会话中验证。太空与下界共用的写入约束由 `test_dimension_edits` 验证：持久化容量耗尽时，内存区块也不得接受新位置。

## 演化中的已知张力

以下三点是当前结构真实存在的成本，改架构时先读它们，不要当作已经解决：

1. `world` 承担共享内核角色。任何共享值类型放错位置，都会变成全仓重建。判断方法是 `python3 scripts/coupling-report.py` 加真实重建半径测量。
2. `GameRuntime` 是 `app` 内部的耦合中心，几乎所有 `app` 功能都要改它。它不泄漏到 `app/` 之外，但让 `app` 的提交面偏宽。
3. 母星使用 cube-grid/2，行星默认使用 legacy-map/1。新世界、读档和调试切换都通过地表策略和 `SurfaceContract` 选择实现。详见 [ADR-005](decisions/ADR-005-cube-grid-gated-topology.md) 和 [地表契约](cube-contract.md)。

Cube 世界的方块选择以 cell 边界遍历为准：射线通过 `SurfaceCellTriangles` 的精确交点和拓扑邻居逐格前进，不再用固定距离采样猜 cell；命中 mask 区分固体与液体，命中法线来自实际进入三角形。命中结果携带权威 `WorldBlockAddress`，破坏、拾取和相邻放置不再依赖可能一对多或有损的地图整数坐标。`test_cube_raycast` 覆盖跨面、擦边、mask 和法线契约，Hyprland cube replay 覆盖地址保持与左键破坏。

## 怎么核查本文

```sh
sh tests/test_architecture.sh   # 边界规则；失败信息会指出具体文件与规则
make test-one TEST=test_cube_raycast   # 验证立方体射线、含水植物和非零原点的方块读取
make test-headers               # 每个公共头独立编译
make test-modules               # 七个组件归档都能单独构建
python3 scripts/coupling-report.py
make check-docs                 # 本文自身的链接、锚点与散文规则
make test-cube-vertical-geometry-e2e  # Hyprland 下 legacy/cube 同一竖墙回放
make test-cube-v30-reload-e2e       # fresh process 从 V32 恢复 cube backend
make test-v30-cell-reload-e2e       # 植物供水单元与 undo/redo 跨进程恢复
make test-cube-decorative-collision-e2e # 方块碰撞高度与真实行走输入一致
```

规则清单本身在 `tests/test_architecture.sh`，本文只解释它为什么这样划；两者不一致时以脚本为准，并修本文。
