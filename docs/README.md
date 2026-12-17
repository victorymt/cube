# Voxelcraft 文档导航

第一次运行游戏，先看[启动说明](../README.md#run)、[按键表](../README.md#controls)和[存档说明](../README.md#saves)。查当前进度、阻塞项和验证范围，请看 [STATUS.md](../STATUS.md)。[路线图](../todo/00-roadmap.md)按阶段列出实施计划和验收条件。

## 开发与排查

| 要做的事 | 从这里开始 |
| --- | --- |
| 编译或打包 | [构建参数和离线依赖](development.md#build-options)、[测试与发布](development.md#choosing-tests) |
| 复现画面问题 | [隔离回放场景](development.md#graphics-and-scene-replay)、[调试脚本示例](debug-dsl.md#complete-example)、[排错](debug-dsl.md#troubleshooting) |
| 编写调试脚本 | [命令表](debug-dsl.md#command-catalog)、[运行时字段](debug-dsl.md#runtime-namespaces)、[回复协议](debug-dsl.md#reply-protocol) |
| 多种子勘探与选景 | [地形采样与机位规划](../tools/survey/README.md)、[实机摄影与图鉴](../tools/survey/README.md#实机摄影选片与出书) |
| 排查区块缺失或性能回退 | [流送诊断](debug-dsl.md#streaming)、[探针用法](../tools/probe/README.md)、[比较方法](performance-comparison.md)、[性能档案](performance/README.md) |
| 修改模型或声音 | [母星模型生成与验证](development.md#homeworld-assets)、[中式大殿模型](../assets/models/chinese_hall/README.md)、[资源许可](../assets/LICENSES.md) |
| 添加插件 | [编译和加载](development.md#components-and-plugins)、[插件接口](../plugins/README.md) |
| 维护文档 | [文档规则](documentation-rules.md)、[登记表](doc-claims.json)、[提交检查](development.md#documentation-and-hooks) |

## 设计与实现

从[架构总览](architecture-overview.md)了解组件边界、帧循环和线程分工。设计取舍见[架构决策](decisions/README.md)。要追溯某个阶段的测试和限制，查[架构记录](architecture/README.md)。

| 主题 | 参考文档 |
| --- | --- |
| 球面坐标、区块身份与存档 | [拓扑契约](cube-contract.md)、[存档事务](decisions/ADR-003-save-format-and-transactions.md)、[母星迁移与验收](cube-migration-execution-plan.md) |
| 地形与生态 | [地貌设计](geographic-landforms-design.md)、[行星地貌](landform-planets.md)、[质量检查](landform-quality.md)、[水体与植物](../todo/10-water-plant-cell-followups.md) |
| 气象与地质 | [大气模型](atmosphere-model.md)、[天气模拟](weather-simulation.md)、[火山活动](volcanic-activity-design.md) |
| 渲染与资源 | [方块渲染流程图](block-render-pipeline.html)、[运行时与画面升级](../todo/11-runtime-visual-upgrade.md)、[自然景观](../todo/12-natural-landscapes.md)、[超远视距方案](../todo/14-distant-voxel-lod.md)、[微体素试验](../todo/13-microvoxels.md)、[通用细分体素](../todo/15-subvoxel-system.md)和[交互剖面](subvoxel.html) |

## 历史资料

以下记录保留了当时的代码范围、问题和判定。查某个问题是否仍然存在，请回到[项目状态](../STATUS.md)。

- 迁移前的设计与评估见 [cube-grid 基础实现](surface-cube.md)、[早期激活计划](cube-activation-plan.md)和[拓扑审计](cube-audit-2026-10-22.md)。
- [验证日志](history/verification-2026-12-13.md)按日期保留测试、失败和复测记录，覆盖 2026 年 10 月 24 日至 12 月 13 日。
- 项目回顾见 [2026 年 10 月进展](project-progress-2026-10-20.md)和[程序化生成分析](procedural-generation-analysis-2026-11-12.md)。
- 问题复核见[方块破坏后网格残留](history/cube-block-break-2026-11-11.md)、[代码审查复核](history/code-review-2026-11-29.md)和[景观改动复核](history/landscape-review-2026-11-30.md)。
