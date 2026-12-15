# report.html 复核结果

针对源码版本 `2a6ff2266b45`。原报告有 2,338 条评论，分布在 578 个带评论的文件中。按 HTML 展示顺序从 1 编号。逐条比对时，2,320 条附有代码片段，均与当前文件对应行一致（忽略行首尾空白）；另 18 条没有可比对的片段。片段匹配只能定位代码，不能证明判断成立。

以下保留 **62 个独立问题**，对应 67 条原评论。其中 27 个有游戏、模块或脚本的实测结果，35 个有可说明触发条件的源码证据。全部 16 条 critical 的判定单列在末尾。其他级别按实际影响筛查，未列出的评论包括未证实项，不能把剩余数量当成误报数。

## 优先处理

| 原评论 | 问题及证据 | 核对方式与位置 |
|---|---|---|
| #5 | **保存失败仍退出。** 在隔离运行目录让存档目标不可写入后，点击「保存并退出」。进程以 0 退出，没有生成存档。GameSaveMap 只发通知，菜单仍置 quitSaveDone，关机清理也就跳过保存。已有存档仍受原子写保护，丢失的是本次进度。 | 游戏实测 · [src/app/game.c:1021](../../src/app/game.c#L1021) |
| #212 | **调整一个暂停设置会覆盖其他设置。** 从默认配置打开暂停菜单，下一帧按一次 =。落盘的主音量为 0.100，环境和音乐音量为 0.000，画质为 0，音乐、天气伤害、地质系统均关闭。每帧重新创建的结果结构从零开始，只有打开菜单那一帧填入了真实设置。 | 游戏实测 · [src/app/game_ui_input.c:91](../../src/app/game_ui_input.c#L91) |
| #247 | **DSL 字符串插值读取已释放内存。** 表达式求值浅拷贝字符串指针。执行器先销毁表达式，随后格式化还会读取该字符串。字符串字面量的内存由表达式析构函数释放；变量引用的所有权不同。 | 源码 · [src/core/debug_dsl_execute.c:549](../../src/core/debug_dsl_execute.c#L549) |
| #208 | **进入下界后，区块流送更新不可达。** 下界的维度判定要求当前为 Home，Home 快照的 active 为真。主循环在地表分支提前返回，唯一的 UpdateNetherChunks 调用却位于返回之后。进入传送门只切换下界标志，所以正常帧走不到下界区块的加载和卸载。 | 源码 · [src/app/game_streaming.c:74](../../src/app/game_streaming.c#L74) |
| #343 | **主世界拒绝地面型可演化动物的自然生成。** Home 的两种地表后端都不给出 planet biome，查询返回 false，而地面型可演化动物必须通过这项检查。Home 默认生态位为 grazer，不能走 crystal grazer 例外。影响限于这条生成路径；基因采样还可选择其他运动类型。 | 源码 · [src/ecology/entity_spawn.c:62](../../src/ecology/entity_spawn.c#L62) |
| #377 | **合法相册路径会破坏存档的读取位置。** 用一个长度为 1023 的有效路径和第二张图片保存相册，载入返回成功，却只恢复一张。第一行的换行占掉第二次 fgets，读完相册后文件指针仍在第二张图的路径上。整档接下来会把路径字节交给太空编辑段。 | 模块实测 · [src/gameplay/album.c:105](../../src/gameplay/album.c#L105) |
| #321 | **生态工作线程读取主线程正在修改的编辑表。** 种群工作线程解锁后执行 SampleStep。采样到当前区域时间边界时会读取普通的 editRevision 和全局编辑数组，主线程修改方块能同时更新版本并在扩容时释放旧数组。作业完成时核对版本无法保护已经发生的并发读取。未做线程压力复现。 | 源码 · [src/ecology/ecology_population_environment.c:166](../../src/ecology/ecology_population_environment.c#L166) |
| #244 | **DSL 词法器在不完整的转义处读过字符串结尾。** 处理字符串末尾的转义时，游标已经越过 NUL。退出循环后，未终止字符串的检查会再次解引用该游标。 | 源码 · [src/core/debug_dsl.c:102](../../src/core/debug_dsl.c#L102) |
| #2333 | **干净构建测试会删除调用者指定的目录。** CLEAN_ROOT 可以覆盖。目标开头直接递归删除该路径，没有验证它是本项目管理的构建目录；指向另一个已有目录便会删除其内容。已核对 Makefile，未执行删除。 | 源码 · [Makefile:244](../../Makefile#L244) |

## 世界、交互、画面与存档

| 原评论 | 问题及证据 | 核对方式与位置 |
|---|---|---|
| #29 | **放水成功后 DSL 报失败。** 已加载的立方体格执行 block set 0 11 8 Water，得到 readback_mismatch，expected=Water、actual=Air。写入用空气格和水量表示水，回读只比较 block 字段。 | 游戏实测 · [src/app/game_debug_block.c:243](../../src/app/game_debug_block.c#L243) |
| #54 | **附近没有植物却报告最近的是 alien_canopy。** 平坦世界的 flora near 1 返回 count=0、returned=0，同一现场的 DSL 断言确认 near_nearest_kind 仍为 alien_canopy。空结果保留了默认种类。 | 游戏实测 · [src/app/game_debug_flora.c:362](../../src/app/game_debug_flora.c#L362) |
| #740 | **宽松碰撞模式放过世界边界。** 真实立方体契约中，同一位于高度上界以外的位置，严格模式判阻挡，allowUnready 模式判可通行。查询失败与地块尚未就绪共用同一返回值。 | 模块实测 · [src/world/actor_motion.c:251](../../src/world/actor_motion.c#L251) |
| #1116 | **碰撞盒漏报覆盖到的格子。** 在真实立方体契约中，以经纬度 (0.1, 0.1) 弧度、高度 40、半边长 (2,2,2) 查询。接口成功返回 112 格且 truncated=false，但盒内 729 个采样点有 26 个落在结果以外的格子。候选队列触顶后，截断标记没有传到结果。尚未在普通玩家尺寸上重现穿墙。 | 模块实测 · [src/world/world_location.c:113](../../src/world/world_location.c#L113) |
| #1089 | **非零地图原点时读取了另一个方块。** 通过快照 API 安装原点为 (256,256) 的立方体地表，在对应格写石头、未加偏移的格写泥土。读取局部 (0,50,0) 得到泥土。普通游戏创建的快照原点为零，影响范围是支持非零原点的接口。 | 模块实测 · [src/world/world.c:877](../../src/world/world.c#L877) |
| #402 | **平面射线可选中实际未相交的半砖。** 非覆盖物路径先按格接受方块。即使射线从半砖上方横穿、与实体包围盒不相交，仍把进入格子的距离作为命中距离返回。 | 源码 · [src/gameplay/interaction.c:618](../../src/gameplay/interaction.c#L618) |
| #852 | **带水植物从固体射线选择中消失。** 在允许含水的芦苇格内发出短射线，SOLID 未命中、LIQUID 命中。当前分类仅按水量二选一。同类问题适用于可含水的植物，石块不能含水。 | 模块实测 · [src/world/cube_raycast.c:16](../../src/world/cube_raycast.c#L16) |
| #845 | **半砖错误遮住相邻整块的整个面。** 网格可见性仅检查邻格是否为空或半透明。Stone Slab 的高度为 0.5 且标为不透明，紧邻它的整块侧面会全部被剔除，上半部也没有面。 | 源码 · [src/world/chunks_greedy_mesh.c:84](../../src/world/chunks_greedy_mesh.c#L84) |
| #828 | **三个方向的矿井被生成器过滤掉。** 循环内的 endX/endZ 遮蔽查询范围的同名变量。只要 dx 或 dz 为负，对应的 scope.min 等于矿井终点，重叠检查必定跳过；四种方向组合只剩正正。 | 源码 · [src/world/cga_voxel.c:1410](../../src/world/cga_voxel.c#L1410) |
| #1021 | **山地凝灰岩和流纹岩的深度范围被遮蔽。** 调用地质选择函数，固定 region=0.9，strata 分别为 0.3 和 0.5。深度 3 分别返回凝灰岩和流纹岩，深度 4 两者均返回花岗岩。山地条件在后续整个标称深度范围内都被更早的分支拦截。 | 模块实测 · [src/world/terrain_geology.c:29](../../src/world/terrain_geology.c#L29) |
| #398 | **探索奖励和领取标记可以分离。** 先给库存发奖，再调用可撤销的 SetBlock 写领取标记并忽略结果。写失败仍报告领取成功；在支持该编辑的路径上撤销标记也不会撤销奖励。 | 源码 · [src/gameplay/discovery.c:290](../../src/gameplay/discovery.c#L290) |
| #701、#933 | **编辑表满后新方块更改不会保存。** 太空和下界各有 65,536 条编辑上限。写新位置时记录函数静默跳过，已加载区块仍被修改。离开重载或重新读档便失去这次修改；已有位置的更新不受此限。 | 源码 · [src/space/space_chunks.c:372](../../src/space/space_chunks.c#L372)、[src/world/nether.c:142](../../src/world/nether.c#L142) |
| #1091 | **流体回放失败可留下半次方块修改。** 已加载区块先写入目标方块并通知变化，之后流体位移回放才可能返回 false。该失败分支跳过 RememberBlockEdit，区块内容与持久化记录可不同步。 | 源码 · [src/world/world.c:997](../../src/world/world.c#L997) |
| #1093 | **撤销失败时把目标方块又写了一次。** UndoSetCell 已经改完方块才恢复水量。恢复失败时所谓回滚仍传相同的 type，因此当前条目的原方块无法恢复，而组回滚只处理先前成功的条目。 | 源码 · [src/world/world.c:756](../../src/world/world.c#L756) |
| #699 | **旧的太空生成任务可能清除新任务的状态。** 离开区域会取消任务并释放区块槽。若旧任务仍在运行，返回同一坐标时新任务可能复用同槽；处理旧任务完成通知时只比较槽和坐标，能把新任务的 generating 清掉，使新结果无法提交。 | 源码 · [src/space/space_chunks.c:348](../../src/space/space_chunks.c#L348) |
| #472 | **相册已有选中图片时无法键盘翻页。** 打开非空相册会选中图片。方向键先翻页并加载缩略图，同一帧末尾又从原 selectedIndex 算出旧页并翻回去。 | 源码 · [src/presentation/album_ui.c:358](../../src/presentation/album_ui.c#L358) |
| #546 | **小窗口里部分线程数按钮会触发画质按钮。** 紧凑程度最高的 System 页里，画质按钮覆盖 y+19 至 y+47，线程按钮从 y+39 开始，重叠 8 像素。命中测试先检查画质并立即返回。 | 源码 · [src/presentation/pause_menu_ui.c:47](../../src/presentation/pause_menu_ui.c#L47) |
| #487 | **生物预览的相机中心偏高。** 非水生预览使用 (top-bottom)/2 作为目标高度。对下缘低于零的模型，它比包围盒中点高出 -bottom。 | 源码 · [src/presentation/biology_ui.c:239](../../src/presentation/biology_ui.c#L239) |
| #509 | **同一阵风在遮蔽处比露天更响。** 同一输入、零海拔、风强 1，只切换 sheltered，输出风声音量从 0.3200 升到 0.7424。公式用 1-shelter 放大了遮蔽处的风声。 | 模块实测 · [src/presentation/environment_presentation.c:134](../../src/presentation/environment_presentation.c#L134) |
| #593 | **导入对话框的空路径显示省略号。** 空路径时 shown 指向空字符串常量。下方通过与路径数组比较指针判断截断，所以空输入也绘制省略号并移动光标。 | 源码 · [src/presentation/render_ui.c:1092](../../src/presentation/render_ui.c#L1092) |
| #613 | **地图球体首次纹理创建失败后不再重试。** 初始化标志在 LoadRenderTexture 前就被设置。暂时的分配失败会使之后每次绘制直接返回失败，直至资源清理重置状态。 | 源码 · [src/presentation/surface_globe.c:121](../../src/presentation/surface_globe.c#L121) |
| #644 | **远处水面的材质采样坐标有误。** 水面 LOD 顶面通过 ChunkLodEmitFace 写入带编码的重复 UV。水面片元着色器却直接用这些值取颜色和材质，没有执行地形着色器的 atlasCoordinates 解码。 | 源码 · [src/presentation/world_renderer.c:239](../../src/presentation/world_renderer.c#L239) |

## 模拟、输入和调试接口

| 原评论 | 问题及证据 | 核对方式与位置 |
|---|---|---|
| #2、#3 | **水文遥测取错区域，失败后沿用旧值。** 插件把区域索引乘 4 当作地图坐标；运行时每个区域跨度为 128。以区域 x=1 为例，采样 x=4 落在区域 0。主程序查询失败时不写输出，插件又忽略返回值，先前的反馈可以残留。 | 源码 · [plugins/telemetry/plugin.c:158](../../plugins/telemetry/plugin.c#L158) |
| #703 | **尚在活动期的恒星遗迹被判无效。** 年龄 245,000.2 年时，半径约 36,324.7，超过验证器的 36,000 上限，接口返回失败。按实际的 0.38 次幂公式，冲突约从 239,184 年开始，早于报告估计。 | 模块实测 · [src/space/space_remnant.c:99](../../src/space/space_remnant.c#L99) |
| #722 | **逆行赤道圆轨道往返变成镜像。** 给轨道转换器一条偏心率为零的逆行赤道轨道。在同一时刻重建，两个函数都返回成功，位置 z 从 +100 变成 −100，速度 x 从 +1 变成 −1。 | 模块实测 · [src/space/space_orbit.c:206](../../src/space/space_orbit.c#L206) |
| #748 | **恒星系统生成器能把行星放在稳定内界以内。** 传入内界 700、外界 650，生成器返回成功并报告一颗行星，轨道为 650，同时报告内界为 700。此结果针对生成 API 的有效有限输入。 | 模块实测 · [src/space/space_system.c:128](../../src/space/space_system.c#L128) |
| #750 | **站在卫星中心的小半径查询也会漏掉该卫星。** 先用大范围查询取得太阳系地球卫星的中心，再以该点查询半径 1，结果为 0。查询先按「半径加 800」过滤恒星系统中心，尚未检查卫星就排除了太阳系。 | 模块实测 · [src/space/space_query.c:407](../../src/space/space_query.c#L407) |
| #1100 | **公开构造器创建的参考系无法互转。** WorldFrameSaveId(7) 与 WorldFrameSystemId(0,0) 被判不可转换。系统参考系构造器留下 bodyId=0，而通用检查在进入系统转换分支前要求两边 bodyId 相等。 | 模块实测 · [src/world/world_frame.c:35](../../src/world/world_frame.c#L35) |
| #220 | **首次注入指针时位移算错。** 上一次物理位置为 (50,60)，注入 (52,65)，事件报告位移 (52,65)，预期为 (2,5)。入队前就设置活动标志，采集器因此跳过用上一位置初始化。 | 模块实测 · [src/app/input_source.c:111](../../src/app/input_source.c#L111) |
| #221 | **注入点击报告失败却留下按下状态。** 队列只剩两个空位时，点击先写入移动、按下，再因无法写入抬起返回 false。消费这一帧后左键仍为按下。 | 模块实测 · [src/app/input_source.c:130](../../src/app/input_source.c#L130) |
| #240、#241 | **天气命令吞掉无效的可选参数。** 灭火和强制龙卷风命令用 sscanf 的成功字段数区分可选参数。可选数值解析失败时匹配数与省略该参数一样，尾部文字被静默接受。 | 源码 · [src/core/debug_control.c:520](../../src/core/debug_control.c#L520) |
| #248 | **长度 256 的字符串变量无法插入尚有空间的命令。** DSL 命令上限为 1024 字节；变量值格式化另用 256 字节缓冲区。单个字符串达到 256 字节时，即使最终命令明显短于上限也会报超长。 | 源码 · [src/core/debug_dsl_execute.c:553](../../src/core/debug_dsl_execute.c#L553) |
| #249 | **插值表达式内的右花括号会截断字符串。** 寻找插值终点时逐字节找到第一个右花括号就停止，未考虑引号。表达式自己的字符串字面量含右花括号时，合法表达式会被传成半截。 | 源码 · [src/core/debug_dsl_execute.c:525](../../src/core/debug_dsl_execute.c#L525) |
| #193 | **命令行的帮助提示指向无效选项。** 对项目二进制执行 --help，退出码为 2，错误消息仍提示使用 --help。 | 命令实测 · [src/app/game_runtime.c:164](../../src/app/game_runtime.c#L164) |
| #271 | **拒绝过小插件描述符时仍读取超出其声明长度的字段。** 主机在 ABI 不符或 struct_size 不足的错误分支里，为拼装错误消息而访问 descriptor->id。对只包含版本和长度字段的描述符，此处无权读取 id。 | 源码 · [src/core/plugin.c:105](../../src/core/plugin.c#L105) |
| #700 | **太空编辑读取器面对截断输入仍返回成功。** 对空流调用 SpaceLoadEdits，返回 true。读取记录数量失败后直接成功退出；整份游戏存档还有后续段检查，不能由此断言整档会通过。 | 模块实测 · [src/space/space_chunks.c:564](../../src/space/space_chunks.c#L564) |

## 构建与验证工具

| 原评论 | 问题及证据 | 核对方式与位置 |
|---|---|---|
| #2025 | **字段探针能把失败批次计为通过。** 在临时夹具中让唯一的字段批次退出 9、无 DSL 错误文本，独立的 ready 检查正常。真实 docs-probe 输出 passed、fields=1、resolved=1，进程退出 0。 | 夹具实测 · [scripts/docs-probe.mjs:196](../../scripts/docs-probe.mjs#L196) |
| #2024 | **非法批大小让文档门禁零验证通过。** 同一夹具传入 --batch abc，输出 passed、fields=1、resolved=0。另一路传 0 或负数时，外层循环不能向前推进。 | 夹具实测 · [scripts/docs-probe.mjs:40](../../scripts/docs-probe.mjs#L40) |
| #2206 | **字段测试的 all 实际只选每个命名空间第一个。** 运行脚本自身的字段提取逻辑，在当前文档的 383 个候选字段中，DEBUG_FIELD_SAMPLE=all 仅选出 23 个。 | 脚本实测 · [tests/test_debug_fields_e2e.sh:64](../../tests/test_debug_fields_e2e.sh#L64) |
| #2265 | **无人执行的场景能通过可达性检查。** 在临时目录中仅保留原检查脚本、空 Makefile 和 landform_replay.dsl，无任何驱动脚本。检查退出 0 并报告全部可达，匹配源是检查脚本自身的注释。 | 夹具实测 · [tests/test_scene_reachability.sh:28](../../tests/test_scene_reachability.sh#L28) |
| #2044 | **文档检查将仓库根链接当成磁盘根链接。** 临时仓库已有 docs/debug-dsl.md，README 中指向 /docs/debug-dsl.md 的链接仍被报为 dead link。 | 夹具实测 · [scripts/check-docs.mjs:246](../../scripts/check-docs.mjs#L246) |
| #2045 | **标题锚点检查既误报又漏报。** 同一文档有两处 Repeat 标题，指向第二个的 #repeat-1 被报错。反之，仅出现在代码围栏里的假标题 #inside 被接受。 | 夹具实测 · [scripts/check-docs.mjs:261](../../scripts/check-docs.mjs#L261) |
| #2046 | **HTML 注释中的链接也被当成正文链接。** 把失效链接放在 Markdown 的 HTML 注释内，检查器仍报 dead link。 | 夹具实测 · [scripts/check-docs.mjs:187](../../scripts/check-docs.mjs#L187) |
| #2035 | **记录文档验证日期时跳过了验证。** --record 分支直接给所有 trackCode 项写入当前提交并以 0 退出，没有运行锚点和验证命令检查。因此失效条目也会被盖上新时间戳。 | 源码 · [scripts/check-docs-truth.mjs:472](../../scripts/check-docs-truth.mjs#L472) |
| #2101 | **文档监视器漏掉 Makefile 的修改。** inotifywait 的目标包含 Makefile，但 include 过滤器只接受带指定扩展名的文件；修改顶层 Makefile 不会触发检查。 | 源码 · [scripts/docs-watch.sh:39](../../scripts/docs-watch.sh#L39) |
| #2245、#2246 | **仅用双斜线注释的测试声明跳过最短字数检查。** 脚本认可 // 为声明，但字数管道只提取块注释，空输出也没有回落到 0。后续整数比较得到空串，短声明能逃过检查。 | 源码 · [tests/test_declarations.sh:71](../../tests/test_declarations.sh#L71) |
| #2096、#2097 | **从其他目录启动清理脚本会删除该目录的构建产物。** 脚本按当前工作目录解析 build 和 dist；build 是无需标记的特例，dist 也被无条件清理。直接从其他项目调用时会清理该项目的同名目录。已按源码核对。 | 源码 · [scripts/clean-build.sh:21](../../scripts/clean-build.sh#L21) |
| #2326 | **提交钩子校验的内容可能与实际提交不同。** 钩子从暂存区取变更文件名，但 make check-docs 和 docs-probe 读取工作区。部分暂存后继续编辑同一文件，未暂存的修正可能掩盖本次提交里的错误。 | 源码 · [tools/git-hooks/pre-commit:29](../../tools/git-hooks/pre-commit#L29) |

## 其他已核实的接口缺陷

| 原评论 | 问题及证据 | 核对方式与位置 |
|---|---|---|
| #646 | **多网格、多材质模型的回退绘制保留了失效索引。** 公开绘制入口接收 Model，多网格时会把材料数组换成长度 1 的局部数组，却保留原 meshMaterial 映射。仓库固定的 raylib 用该映射索引材料。任一网格的材料索引大于 0 即不成立；常规单网格区块走快速路径。 | 源码 · [src/presentation/world_renderer.c:813](../../src/presentation/world_renderer.c#L813) |
| #1098 | **其他天体的点会被转换为当前地表的局部坐标。** BODY_CENTERED 转 LOCAL 只检查源和目标两个 frame 的 bodyId 一致。下游 WorldActorLocalFromPose 使用当前活动地表的原点，不检查它与输入天体一致；同样的防护在相反方向存在。 | 源码 · [src/world/world_frame.c:60](../../src/world/world_frame.c#L60) |
| #776 | **灰烬存档先截窄再验证体积。** 当前格式以 64 位读取单格体积，却只对前五个字段检查能否窄化；体积位于第十个字段。高位可在转换成 unsigned 时丢失，后续容量和总量校验看到的已经是截断值。 | 源码 · [src/world/ash_runtime.c:354](../../src/world/ash_runtime.c#L354) |
| #916 | **自定义行星半径未参与集水面积计算。** LandformBuildWithInput 接受并保存自定义 physics。地形单元面积却一律用固定 SURFACE_RADIUS_BLOCKS 的平方，传播到汇水面积和径流计算；改半径不会产生应有的面积缩放。 | 源码 · [src/world/landform_model.c:62](../../src/world/landform_model.c#L62) |
| #1633 | **公开的天文单位注释仍使用旧比例。** 头文件写 1 AU 等于 20 游戏单位，实际 SpaceUnits 换算用 1000，存档读取也专门拒绝旧比例。按头文件调用会相差 50 倍。 | 源码 · [src/space/space_units.h:9](../../src/space/space_units.h#L9) |

## 原报告 16 条 critical 的去向

| 原评论 | 判定 | 理由或已确认问题 |
|---|---|---|
| #38 | 待证 | 乘法没有显式溢出检查，但入口用于项目自身生成的单个 CGA 特征。未找到正常生成参数能产生报告所需的巨大包围盒。 [src/app/game_debug_cga.c:130](../../src/app/game_debug_cga.c#L130) |
| #208 | 已确认 | 进入下界后，区块流送更新不可达。[src/app/game_streaming.c:74](../../src/app/game_streaming.c#L74) |
| #212 | 已确认 | 调整一个暂停设置会覆盖其他设置。[src/app/game_ui_input.c:91](../../src/app/game_ui_input.c#L91) |
| #275 | 误报 | 项目固定使用的 raylib 6.0 将 Model.skeleton 定义为 ModelSkeleton 值类型，其中有 boneCount 字段。 [src/core/render_resources.c:77](../../src/core/render_resources.c#L77) |
| #343 | 已确认 | 主世界拒绝地面型可演化动物的自然生成。[src/ecology/entity_spawn.c:62](../../src/ecology/entity_spawn.c#L62) |
| #698 | 误报 | renderDist 在循环前受 SPACE_RENDER_DISTANCE_CHUNKS 限制。数组容量正好是最大方形范围的格数。 [src/space/space_chunks.c:456](../../src/space/space_chunks.c#L456) |
| #730 | 条件性缺陷 | 定义构建器部分失败分支确实未写 out，外层却只写 exists 再缓存整份结果。正常的“这里没有恒星”分支有完整初始化。未找到导致那些构建分支失败的正常输入。 [src/space/space_runtime.c:91](../../src/space/space_runtime.c#L91) |
| #739 | 部分成立，触发待证 | 取区块句柄失败确实只增加计数而不填槽，混合失败和成功时后续去重会读未写槽。body.count 自身有限，不支持报告的数组越界结论；没有复现同一次查询出现这种混合结果。 [src/world/actor_motion.c:117](../../src/world/actor_motion.c#L117) |
| #740 | 已确认 | 宽松碰撞模式放过世界边界。[src/world/actor_motion.c:251](../../src/world/actor_motion.c#L251) |
| #905 | 误报 | 按值传递的函数使用 s.volume，使用 s->volume 的冷却函数接收指针。 [src/world/lava_model.c:33](../../src/world/lava_model.c#L33) |
| #1055 | 误报 | 第 93 行已有 (key >> 16) % 101，事件温度范围就是 1425 至 1525 K。 [src/world/volcano_history.c:93](../../src/world/volcano_history.c#L93) |
| #1089 | 已确认 | 非零地图原点时读取了另一个方块。[src/world/world.c:877](../../src/world/world.c#L877) |
| #1221 | 文档建议 | 执行器借用脚本，生命周期可以写得更清楚；报告没有指出实际提前释放的调用路径。 [src/core/debug_dsl.h:101](../../src/core/debug_dsl.h#L101) |
| #2024 | 已确认 | 非法批大小让文档门禁零验证通过。[scripts/docs-probe.mjs:40](../../scripts/docs-probe.mjs#L40) |
| #2044 | 已确认 | 文档检查将仓库根链接当成磁盘根链接。[scripts/check-docs.mjs:246](../../scripts/check-docs.mjs#L246) |
| #2265 | 已确认 | 无人执行的场景能通过可达性检查。[tests/test_scene_reachability.sh:28](../../tests/test_scene_reachability.sh#L28) |

另外排除几条容易导致错误修改的建议。#549、#555、#560、#565 把双重卸载归因于 UnloadModel；本项目固定版本的实现只释放材料的映射数组，不会顺带卸载共享纹理或着色器。#643 所说的阴影近远裁剪面不匹配也不成立，项目内 raylib 的默认值正是 0.05 和 4000。#1051 所说的循环双重自增不会发生，成功时的 break 跳过了 for 的步进表达式。

核对时使用独立的运行和存档目录。游戏实测通过项目 DSL 连接 Hyprland；模块实测调用本项目 C 实现；文档门禁的失败、链接和场景可达性案例在临时夹具中执行。

## 修复与验证对照

下表只追踪上文确认的 62 个独立问题。同一行中的斜线表示多条原评论描述同一个问题。最初的实测和源码证据保留在上文，便于查阅修复前的行为。

| 修复提交 | 独立问题数 | 对应原评论 |
|---|---:|---|
| `619af04` 暂停菜单、保存与相册读取 | 3 | #5、#212、#377 |
| `04a5092` DSL、输入、命令行与插件验证 | 9 | #247、#244、#220、#221、#240/#241、#248、#249、#193、#271 |
| `54c3217` 世界、交互、渲染与模拟 | 27 | #208、#343、#29、#54、#740、#1116、#1089、#402、#852、#845、#828、#1021、#546、#487、#509、#593、#613、#644、#703、#722、#748、#750、#1100、#1098、#776、#916、#1633 |
| `507a718` 构建、文档与测试门禁 | 13 | #2333、#2025、#2024、#2206、#2265、#2044、#2045、#2046、#2035、#2101、#2245/#2246、#2096/#2097、#2326 |
| `f308132` 编辑与撤销、生态线程、遥测与表现 | 10 | #321、#398、#701/#933、#1091、#1093、#699、#472、#2/#3、#700、#646 |

- **干净构建：** `make test-clean-root` 从空子目录构建并跑完 142 个测试，0 失败，架构检查通过。预先放在调用者目录里的文件保留，临时构建子目录已删除。
- **存档与水量：** 在 Hyprland 中，V30 存档跨进程重载后保留 128 单位水，跨立方体面流动场景通过。模块测试让回放回调拒绝，又用真实方块堵住位移目标；两种情况下都检查了原方块、水量、持久化版本、提交通知和重试结果。
- **验证工具：** 383 个文档字段全部解析。四个此前无人执行的地貌或火山场景在 Hyprland 中通过。暂存文件错误而工作区正确、失效验证登记、只有注释提到的场景，均由负例证实会失败。
- **并发与画面：** 用受控的任务完成顺序验证旧太空任务不会覆盖新任务；用独立夹具检查多网格材质映射、相册翻页、领奖失败退回物品和水文查询失败清空反馈。生态采样移到提交工作任务之前，生态测试通过；该数据竞争未做线程压力复现，画面未做像素级对比。

## 修复后的二次复查

在上述修复上又确认并修正了 7 项问题。下表的编号指向相关的原评论；这 7 项不重复计入原报告的 62 项。

| 相关原评论 | 复查发现的问题 | 修复后的验证 |
|---|---|---|
| #402 | 旧地图行星上，射线会越过打开的门、打开的栅栏门和花，选中后面的石头。 | Hyprland 中逐个摆在石头前方，三次均选中前景目标；单测另查半砖上方仍可穿过。 |
| #1091、#1093 | 撤销已放置的水块后再倒水，流体变化可能没有按恢复后的方块记录，重载后水量丢失。 | 封闭水格撤销后为 0，补水后为 255，保存并重新加载后仍为 255。 |
| #1091、#1093 | 流体编辑表已满时，不改变水量的干方块撤销也会申请新记录而失败。 | 限制真实编辑表容量后，新的湿编辑被拒绝，干方块的撤销、重做均成功。 |
| #2、#3 | 跨立方体面的地图区域可能把相邻面的中心点发给插件，插件拿快照的坐标查不到水文反馈。 | 在跨面位置绑定水文；直接调用插件快照和反馈接口，保存前及读档后均能查回，旧中心坐标仍被拒绝。 |
| #2265 | 测试夹具创建同名文件也被当成执行场景，让无人运行的场景通过检查。 | 仅有注释、创建文件或打印命令时，负例被拒；加入实际运行命令才通过。由此发现漏跑的火山山体场景，修正了沉积高度后，正式驱动通过保存、重载和截图。 |
| #2045 | 标题标识符中的下划线被删除，合法的同页链接被报为失效。 | 标题 `hello_world` 和同页链接 `#hello_world` 通过。 |
| #2046 | 行内代码里的 `<!--` 被当成注释起点，后文真实失效链接可以漏检。 | 单反引号和双反引号夹具均通过；代码或真实注释中的示例链接不报错，后续正文里的失效链接照常报错。 |
