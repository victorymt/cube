# ADR-006: 区块流式在后台线程生成，主线程接管上传

## 状态
已采纳

## 日期
2026-10-27（记录日期）

## 行星尺度下的可见性

母星在海拔数公里时仍处于球面场景。渲染器按离地高度缩减精细窗口，编辑列沿用同一套备份与交接机制。远景距离随几何地平线扩展。太阳系场景的区块高度与母星升空阈值分别配置。

## 背景

表面地形按 16×16 的水平列切块，每个列再按 `SURFACE_SECTION_HEIGHT`（16）切成垂直 section，渲染距离上限 `MAX_RENDER_DISTANCE_CHUNKS` 为 12，槽位池固定 `MAX_ACTIVE_CHUNKS` 个（等于 12×2+1 的平方）。玩家移动一列，焦点附近就有成批的列与 section 需要生成、需要建网格。

生成和建网格都是纯 CPU 计算，但它们必须看到一致的输入。一列被驱逐时，指向它的指针会失效；一个 section 在网格构建期间被编辑过时，用它算出的网格就是旧内容。如果这些工作在渲染帧里做完，帧时间由最坏的那一列决定；如果把它丢给线程却不隔离输入，就会在驱逐与编辑时读到悬空或撕裂的数据。

`src/app/game_session.c` 在主线程调用 `InitWindow`，可见与隐藏窗口均由主线程持有 OpenGL 上下文。worker 线程拿不到可用的上下文，因此不能直接上传网格。

## 决策

母星的 6 个面合计有 1,610,612,736 个区块地址。覆盖枚举用候选哈希去重，备用列和远景四叉树只索引活动范围。地表网格先以双精度减掉区段锚点，再写入单精度顶点。近景的区块池和每帧上传预算独立于行星半径。

[无窗口模拟](../debug-dsl.md#running-the-simulation-without-a-window)在启动工作线程前设置 `ChunksSetSimulationOnly`。区块仍然生成地形、恢复编辑并发布碰撞数据。此模式跳过网格构建和上传，`stream wait` 只检查玩家附近的地形。要验收远景交接、细节等级和遮挡，仍需在真实图形会话中回放。

母星整列发布时保存表层区段编号，包括邻接露壁、水面和装饰。玩家附近的临时区段由主线程在覆盖更新时回收。离开上下各四个区段的保留范围后，调度器取消尚未执行的临时任务，等待执行中的任务释放，再回收方块数组和已解析的空区段。回程时，单区段结果先接管生成器的水量数组，再回放完整的格编辑，最后通知流体系统。

覆盖调度按距离分配每帧预算，先处理脚下的径向碰撞层，再补较远的列。已发布列的最高表层包含树冠和建筑。查询更高的格时先读编辑和运行中的格，之后可以直接判为空气。空域进入局部窗口时仍执行编辑恢复与流体通知，无需排队生成地质。缺列、旧代次和表层以下的未知区段不能套用这个判据。巨构另有独立碰撞查询，适用于编辑高度以外的航线。

当焦点四格以内的当前径向区段或上下相邻区段仍在排队时，`PrioritizeCubeSections` 暂缓更远的列和区段。附近整列和区段保留原排队顺序，预加载仍排在最后。每次覆盖更新重新判断焦点和待办区段，近处需求消失后按原序恢复。执行中的任务不受影响。若附近持续有新需求，外围可能等待更久。

母星飞船扫掠体穿过未知格时，先检查实际格和编辑，再按当前种子查询地形柱。每个最长 8 米的航段中，每个相交的水平格至多补采一次。最高地面或水面向上取整后加 64 米，覆盖建筑和院落。达到这个高度但低于全局树冠界限 2304 米时，按 8×8 格分片，向四边各扩 4 格，使用生成器的树根候选条件，为可能伸入片内的树冠保留 32 米。跨棱按球面地址查邻面，三面角沿用全局树高上界。每线程仅保留 16 个分片，并核对种子、代次和地址。

船体和相机只在达到这两项上界后才把未知地形判为空气，仍须检查巨构。采样失败或缺少可靠上界时按阻挡处理。此检查不发布新列，也不改变普通格查询结果。修改树根高度、树冠范围、建筑足迹或建筑高度时需要一并核对上界。

主线程在性能回放开始前为预热和采样窗口预留 GPU 查询，逐帧按提交顺序非阻塞读取，报告写出前收齐未返回的结果。实时诊断保留小型循环队列。核对性能时同时检查 `gpu_samples`，避免 GPU 落后于 CPU 时漏计高负载帧。

地形生成、网格构建与贪心合并全部在后台 worker 池里做纯 CPU 计算，主线程只做三件事：提交带快照的任务、消费完成结果、在预算内上传网格。

母星装饰由主线程在会话开始时从 `assets/models/homeworld/nature.glb` 读取。校验失败时释放整个模型库并输出加载数量 0。线程池只读已经转换的模型，按种子、面和格坐标取样。在精细网格曲面投影前，异步任务和同步重建都调用 `AppendHomeNature`。模型三角形计入实体网格，随所在区段一起上传、绘制与释放。粗网格不包含这些装饰。

worker 池的实现是 `src/world/chunks_streaming.c` 的 `ChunkGenWorker`，线程数由 `ChunkWorkerCountForCpu` 决定：显式请求为正时截到 `MAX_CHUNK_WORKER_THREADS`（8）；自动模式下在线 CPU 数不超过 2 就只开 1 个，否则取一半、下限 2、上限 8。同一个池既跑生成又跑网格，worker 每次取活时在 `preferMesh` 之间交替，优先级网格任务永远先取。

输入在提交时拷贝成完整快照。`MeshJob` 自带 `blocks`、`waterVolumes` 与 `boundary` 三块数据，主线程在 `SubmitMeshJob` 持有 `genMutex` 时调用 `PrepareMeshJob`，用 `memcpy` 出 section 内容，再用 `CaptureSurfaceBoundary` 或 `CaptureCubeBoundary` 采样一圈 halo。母星按垂直跨度查询上、中、下三个区段，保留已解析空气、未知格和水量的区别。worker 只读取快照，驱逐列不会让任务输入失效。

完成结果要过三道身份检查才允许生效：`chunk->generation`、`section->dirtyStamp` 与 cube 世界代次 `cubeWorldGeneration`。`UploadMeshJob` 逐项比对任务快照与当前槽位，不匹配就丢弃网格并把 section 留在 dirty 状态，等下一次调度。`dirtyStamp` 在每次 `MarkChunkDirty*` 时自增，避免“任务构建期间又被编辑”的丢改动竞态。

立方体整列进入和移除时，`MarkCubeColumnBoundariesChanged` 按相邻面的返回边检查精细网格。已解析为空的区段即使未分配方块数组，载入与移除时仍需要刷新相邻区段的边界。只有两侧边界均为不透明完整方块、相邻网格已就绪且没有顶点触边、两列都没有树木结构、目标网格没有水面和植被时才能保留旧网格。触边顶点可能读取相邻列的环境遮蔽。局部编辑和分段生成继续按原路径递增修订号。

主线程先恢复方块编辑，整列进入索引或分段标记为已解析后，再发出加载通知。母星和行星都依靠这一步回放流体增量。若跳过通知，熔岩旁的水池会在读档时恢复为空气，后续蒸发量也会改变。`test_cube_generation` 验证通知时序，`volcano_water_contact` 对照读档前后的水量、温度和凝固结果。

`RebuildDirtyChunkMeshes` 每帧最多向后台提交 20 个任务，受剩余槽位和 4 ms 提交时间限制。没有 worker 时每帧最多同步重建 4 个区段。`ProcessFinishedMeshJobs(double uploadBudgetMs)` 由 `GameUpdateWorldJobs` 每帧以 2.0 ms 调用，循环里最多处理 `MAX_MESH_REBUILDS_PER_FRAME`（20）个任务。超过预算就记 `uploadBudgetDeferrals`、写诊断原因 `upload_budget_exhausted`，并把任务放回完成队列。普通远景任务按覆盖状态分帧。覆盖未饱和时，本帧累计上传达到 0.065 ms 后延到下一帧。饱和时该阈值为 0.140 ms。首个任务始终可以执行，近景与优先任务沿用总预算。`ReplaceChunkModel` 是表面区块调用 `UploadMesh` 与 `LoadModelFromMesh` 的唯一位置，它有两个调用方：异步路径的 `UploadMeshJob`，和 worker 不可用时的同步回退 `RebuildChunkSectionMeshSync`。

贪心网格按块类型分层处理。`GREEDY_MESH_MAX_SPAN` 等于 `CHUNK_SIZE`（16），球面 grid 用 `GREEDY_MESH_SPHERICAL_MAX_SPAN`（4），cube-grid 传 1，也就是不合并、逐面输出。`BlockUsesGreedyCubeMesh` 把半透明方块、植物、非 cube 渲染形状以及 torch、album、spaceship、slab、door、stairs、fence、glass_pane 排除在合并之外；`GreedyFaceCellEqual` 只在类型、贴图、岸边干湿状态、角 AO 与局部光照都相同时允许合并，因此合并不改变光照结果。合并后的矩形用 `AtlasRepeatedUVs` 重复贴图，`GREEDY_MESH_UV_STRIDE`（32）是图集的 UV 步长。

母星所有细节等级的任务都复制树木结构。半精度和四分之一精度网格在区段内部及边界排除归属于生成树木的方块，保留玩家放置的独立原木。主干按区段内剩余的连续原木裁切，树枝归终点原木所在区段，可跨出区段边界。木材细格以树根为原点投影，再转换到区段坐标并追加到实体网格。中景只在仍有叶片的区段绘制分层树冠。`test_cube_generation` 检查任务快照、树冠高度和相邻列的采样。

母星异步精细网格为地形、水面和植被共用一次树木归属计算。相同水平偏移只跨面寻址一次，各高度分别核对方块。投影后，worker 在 `PackCubeMeshJob` 中保留浮点位置与独立三角形法线，将法线以三个归一化有符号短整数存储，环境遮蔽与局部光照各占一字节，颜色保留四字节。图集四分之一像素坐标或整数重复坐标可无损恢复时，每顶点占 28 字节。无法精确表示的 UV 仍用 32 字节布局。风动树木位置独立上传，两种布局的静态部分分别为 16 和 20 字节。光照越界、无 VAO 或同步重建仍用普通 raylib 布局。诊断按实际上传的布局计量。

远景调度前，主线程读取 `WorldRendererIsReady()`，通过 `FarQueuePatch` 告知后台任务能否使用紧凑图集坐标。地形和水面分别调用 `PackChunkMesh`。只有整张网格的 UV 都能精确表示时，才使用每顶点 28 字节的布局。接缝细分产生无法精确编码的 UV，或着色器尚未就绪时，保留 32 字节的浮点 UV 布局。两种布局都保留相对双精度锚点的浮点位置。

`UploadChunkVertices` 在主线程创建 VAO 和缓冲。精细地形保留调试查询所需的位置和法线，风动植被保留位置和颜色。`RenderResourceSnapshotAddModelWithStride` 按实际布局统计全部顶点属性，CPU 副本、暂存内存和驱动开销另看进程峰值 RSS。取消、替换及关闭线程时释放上传暂存区。`test_cube_generation` 逐顶点验证精度，`test_render_resources` 检查计数。

母星植被网格投影时将根部对应的风场坐标存入实例。`chunks_ecology.c` 在上传后按顶点保存静止位置的水平分量和摆动权重，逐帧从静止位置计算风动，卸载时随区段释放。行星植被保留生长缩放和颜色混合。

精细网格通过同一份边界快照判断岩石和沙砾侧面的湿痕。侧面外侧为空气且下方紧邻水方块时，顶点颜色带冷色湿痕。水面本身由主线程在绘制透明物体前读取不透明场景深度，沿视线估算水层厚度。这个值只用于着色，不影响流体体积、碰撞或存档。

固定相机的 `stream profile` 将帧末流式统计和资源快照单列为 `resource_stats`。原绘制墙钟预算包含这一段，慢帧分项可以直接核对统计本身占用的主线程时间。

## 备选方案

### 备选 1：在主线程同步生成并同步建网格
- 优点：没有共享状态，也没有身份校验；读到的就是当前世界，代码路径最短。
- 缺点：一列的生成与建网格都要算进当帧，移动时帧时间被最坏列决定；大渲染距离下几乎必然掉帧。
- 未采用原因：它作为回退保留而不是主路径。`RebuildDirtyChunkMeshAt` 在 worker 未启动或网格队列饱和时调用 `RebuildChunkSectionMeshSync`，并自增 `syncRebuilds`；`perf.c` 把 `syncRebuilds == 0` 作为报告通过条件，把同步重建当作异常而不是常态。

### 备选 2：主线程分帧摊开做，不用 worker 池
- 优点：只有主线程，不需要互斥与队列；每帧固定做一点，帧时间可控。
- 缺点：摊开的单位是整列或整 section，任务粒度粗，一帧里做一个就到点上；在没有 worker 的机器上，生成吞吐只取决于帧率，暂停或掉帧就直接停摆。
- 未采用原因：预算只解决“每帧做多少”，不解决“每秒算多少”。仓库的做法是把预算放在上传这一端（2.0 ms），把计算放到 worker 端，两者用完成队列解耦，暂停模拟也不影响 worker 继续生成。

### 备选 3：worker 直接上传网格（当时的候选方案）
- 优点：省掉完成队列与主线程上传预算，结果一算完就能画；主线程完全不碰网格数据。
- 缺点：上传要当前 OpenGL 上下文，而上下文由主线程的 `InitWindow` 创建并绑定，worker 里没有可用上下文；即便加上 `glfwMakeContextCurrent` 切换，也会引入 GPU 驱动的线程争用，且与“主线程独占 raylib”的边界冲突。
- 未采用原因：仓库里没有 worker 侧的上传代码，也没有任何上下文切换调用。表面区块的上传链是 `ProcessFinishedMeshJobs` → `UploadMeshJob` → `ReplaceChunkModel` → `UploadChunkVertices` 或 `UploadMesh`，前两个都在 `src/world/chunks_runtime.c`，`ProcessFinishedMeshJobs` 的唯一调用点是主循环里的 `GameUpdateWorldJobs`；同步回退 `RebuildChunkSectionMeshSync` 也只在主线程被调用。Nether 与 Space 区块另有各自的同步上传路径（`src/world/nether.c` 的区块构建与 `RebuildSpaceChunkMesh`），它们同样只在主线程被调用。

### 备选 4：不做贪心合并，逐面输出
- 优点：实现直白，一个方块可见面就是一个四边形，没有合并条件要维护；调试时面数与方块数一一对应。
- 缺点：面数随体积增长，顶点缓冲与绘制开销都大；同样的地形要多传几倍数据。
- 未采用原因：逐面路径保留成对照，主路径改走贪心。`tests/benchmark_chunks.c` 用 `solidRequest.greedyMaxSpan = 0` 再跑一遍旧路径并输出 `legacy_solid_vertices_per_chunk`，让削减比例由测量得出而不是断言；`tests/test_benchmark_invariants.sh` 钉住该比例。

## 后果

- 生成与建网格不在渲染帧内完成，帧时间由上传预算决定而不是最坏列决定。
- 核数少的机器仍能跑：`ChunkWorkerCountForCpu` 在在线 CPU 数不超过 2 时只开 1 个 worker，其余情况取一半核数，上限 8。
- 任务输入是拷贝，驱逐列不会让在途任务读到悬空数据；代价是每个网格任务持有一份 section 快照与 halo，`UpdateQueuePeaksLocked` 用 `pendingMeshSnapshotBytes` 跟踪这份内存，并有峰值字段供诊断。
- 身份校验让陈旧结果自动作废而不是覆盖新内容；代价是可能白算一遍，`streamingStats.meshCanceled` 与 `generationCanceled` 记录这类浪费。
- worker 侧复用线程本地网格缓冲：`ChunkMeshWorkerScratchBegin` 与 `ChunkMeshWorkerScratchEnd` 包住 `BuildMeshJobPayload`，`MESH_SCRATCH_POOL_SLOTS` 个槽在任务之间保留容量，避免每个任务重新 malloc。
- 网格按优先级分道：`MeshQueueLane` 给优先级且 exact LOD 的任务 0 道，普通 exact 走 1 道，LOD 走 2 道，preload 走 3 道。
- LOD 用滞回避免边界抖动：`ChunkLodSelect` 在 `CHUNK_LOD_EXACT_MAX_DISTANCE`（4）与 `CHUNK_LOD_HALF_MAX_DISTANCE`（8）两侧留 `CHUNK_LOD_HYSTERESIS`（1）的余量。
- 性能不变量由脚本钉住，不由文档口述：`make test-benchmark-invariants` 检查网格快照字节、每列实体顶点数、顶点削减比例与 `sync_rebuilds`，其中 `sync_rebuilds` 从 `ChunksGetStreamingStats().syncRebuilds` 读出，脚本还会拒绝改回字面量。基准的时间数字是带日期的主机快照，见 [terrain-performance.md](../terrain-performance.md)。
- 代价是每帧上传上限固定：队列里堆积的任务要跨帧消化，`upload_budget_deferrals` 会随负载上升，远处区块就绪会变慢。
- 仓库仍容忍的一点：基准只跑网格构建，不跑完整移动路线，所以它不能替代流式与调度测试。范围说明见 [perf 记录](../architecture/09-performance-optimization.md)。
- 现状见 [STATUS.md](../../STATUS.md)。
- 验证方式：`make test-benchmark-invariants`、`make benchmark-chunks`、`make test-chunk-diagnostics-e2e`；单测直接跑 `make build/normal/tests/test_chunk_streaming && ./build/normal/tests/test_chunk_streaming`。

## 证据
- `src/core/config.h`：`CHUNK_SIZE`、`SURFACE_SECTION_HEIGHT`、`MAX_RENDER_DISTANCE_CHUNKS`、`MAX_ACTIVE_CHUNKS`、`CHUNK_GEN_SUBMISSIONS_PER_FRAME`、`MAX_CHUNK_GEN_JOBS`、`MAX_CHUNK_MESH_JOBS`、`MAX_CHUNK_WORKER_THREADS`、`MAX_BACKGROUND_WORKER_THREADS`、`MAX_MESH_REBUILDS_PER_FRAME`、`GREEDY_MESH_MAX_SPAN`、`GREEDY_MESH_SPHERICAL_MAX_SPAN`、`GREEDY_MESH_UV_STRIDE`
- `src/world/chunks_streaming.c`：`ChunkGenWorker`、`ChunkWorkerCountForCpu`、`ChunksConfigureWorkerCount`、`ChunksStartGenThread`、`ChunksRestartGenThreads`、`ProcessFinishedChunkJobs`、`DrainChunkGen`、`UpdateChunks`、`SECTION_GEN_SUBMISSIONS_PER_FRAME` 与 `CHUNK_PRELOAD_SUBMISSIONS_PER_FRAME` 的使用点
- `src/world/chunks_runtime.c`：`PrepareMeshJob`、`SubmitMeshJob`、`UploadMeshJob`、`ProcessFinishedMeshJobs`、`MeshQueueLane`、`RebuildDirtyChunkMeshAt`、`UpdateQueuePeaksLocked`、`RebuildDirtyChunkMeshes`
- `src/world/chunks_mesh_job.c`：`BuildMeshJobPayload`（`GREEDY_MESH_SPHERICAL_MAX_SPAN` 与 cube-grid 的 1 之间选择 span）
- `src/world/chunks_greedy_mesh.c`：`GreedyFaceCellAt`、`GreedyFaceCellEqual`、`BlockUsesGreedyCubeMesh`、`EmitGreedyCubeFaces`、`AcquireGreedyMask`、`ChunkGreedyMeshWorkerScratchShutdown`
- `src/world/chunks_mesh.c`：`ChunkMeshBlockPassesFilter`、`EmitChunkBlocksFiltered` 里的 `useGreedy` 分支
- `src/world/chunks_cube_mesh.c`：`CaptureCubeBoundary` 的 halo 注释
- `src/world/chunks_mesh_scratch.c`：`ChunkMeshWorkerScratchBegin`、`ChunkMeshWorkerScratchEnd`、`MESH_SCRATCH_POOL_SLOTS`、`ChunkMeshWorkerScratchAcquireMesh`
- `src/world/chunks_storage.c`：`ReplaceChunkModel`
- `src/world/chunk_types.h`：`ChunkLodLevel`、`ChunkSection` 的 `dirtyStamp` 注释、`ChunkGenJob` 的 `columnResult` 与 section 暂存注释
- `src/world/chunks.h`：`ChunkPipelineStage`、`ChunkDiagnostics`、`ProcessFinishedMeshJobs`、`ChunkLodSelect` 声明
- `src/core/render_resources.h`：`RenderResourceSnapshot` 与 worker 计数字段
- `src/core/perf_metrics.h`：`PerfStreamingStats`（`meshSnapshotBytes`、`syncRebuilds`、`uploadBudgetDeferrals`、`maxUploadCpuMs`）
- `src/core/perf.c`：`syncPass`、`queuePass`、`threadPass`、`uploadPass` 的判定
- `src/app/game.c`：`GameUpdateWorldJobs` 中的 `ProcessFinishedMeshJobs(2.0)`、`ChunksConfigureWorkerCount`、`InitWindow`
- `tests/benchmark_chunks.c`：`MeasureRound`、`snapshotBytes`、`legacySamples`、`sync_rebuilds` 取自 `ChunksGetStreamingStats()`
- `tests/test_benchmark_invariants.sh`：四项语义不变量与“拒绝字面量”检查
- `docs/terrain-performance.md`：带日期的基准样本与度量范围
- `docs/architecture/09-performance-optimization.md`：三个性能提交建立的边界（规范块索引、优先级队列、worker 本地缓冲）
- `docs/cube-contract.md`：容量契约（625 槽位、饱和是合法状态）
M1 keeps mesh chunks on their existing concrete storage path, but the public
contract now returns opaque chunk handles and renamed cube-only coverage values
(`SurfaceCubeCoverageCandidate` / `SurfaceCubeCoverageResult`). Consumers must
not infer admission identity from `SurfaceChunkKey` or `SurfaceCubeChunkKey`;
streaming and draw-distance integration move through the active contract.

The last successful cube observation survives a rejected update. Unloading
the chunk pool invalidates both the observation and its admission list. A
planet or space capture must never inherit the previous Homeworld counters.
The next successful update continues the sequence across the transition.

M2 makes the cube mesh coordinate convention explicit: mesh vertices and
frustum bounds are encoded in the section anchor's tangent frame, then the
renderer transforms that frame into the camera-local reference frame. Legacy
and cube share the same projected geometry path; cube adds exact face
neighbours, not a second vertex convention.

Exact and coarse jobs resolve the same tree ownership snapshot. They remove
owned cells from terrain and water input, then add surviving wood to the
curved solid mesh. Exact leaves use wind animation. Coarse crowns use the
same tier recipe as distant trees. Section generation transfers new structure
metadata into the resident chunk for later jobs.

A stone slab leaves the side of an adjacent full block visible above its top.

The scene profiler records process peak RSS, generation cancellations, and queue-full events after warmup. Its stationary window also records the longest consecutive run of queue-full frames.

The budget verdicts that read streaming counters use that same window: `syncPass`
compares windowed synchronous rebuilds, and `queuePass` fails only on a sustained
queue-full state (consecutive sampling frames at or beyond the stability window).
Queue-full event counters are incremented at a rejected submission, never at a
point that merely observes a saturated queue, so an idle observation cannot
accumulate towards the verdict. Lifetime peaks stay in the report as context;
they are bounded by the fixed job arrays and therefore decide nothing.

### Cube residency and ownership (2026-12-13)

The main thread builds one bounded admission index before eviction. A slot
stores the ordered candidate index plus one. Linear probing compares the
whole key, including body and face. The plan retains both generating and
loaded slots. Only a successful update publishes the index and candidate
list to diagnostics and rendering. The pool still has 625 columns.

Within two chunk widths, collision requests cover the player's radial section
and its two neighbours. Materialized voxels and water remain column-owned
at all distances. Persistent cell edits survive column eviction. Render LOD
uses physical distance with the existing one-column hysteresis. Initial
selection is exact through distance 4, half through 8 and quarter beyond 8.
Half and quarter share one coarse slot per section, including water and tree
proxies. Exact models also own flora animation buffers. The main thread can
hold both sets during a transition. Once every section has the requested
revision, it releases the other set, including after a reversal. Returning
requires new meshes. A stale worker result cannot restore an old set.

### Render ownership during a Homeworld handoff

The varied Homeworld final pass keeps a rolling window independent of resident
LOD targets. Each replacement uses a generated column with replayed edits and
a snapshot of the neighboring cells. Store the revisions of the actual halo
keys accessed during mesh construction. An edit can change a neighbor's
exposed faces even if its own cells are unchanged.

At frame start choose the resident column only when its exact sections, GPU
buffers and neighboring columns are available. Valid empty sections need no
buffers. Shadow, opaque and transparent submission use the same decision.
The old coarse meshes remain available to other views. The diagnostic upload
hold removes one completion for the duration of an upload pass and puts it
back afterwards so other jobs can progress. The normal generation and stamp
checks still apply when the job is released.
