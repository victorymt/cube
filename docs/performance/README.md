# 性能档案

先读[性能比较方法](../performance-comparison.md)，再按窗口模式和机位选择基线。每组保留 3 次独立运行，用 `scripts/perf-compare.sh` 比较中位数和波动。不同窗口模式的数据只用于校准。检查当前验收范围，请看[项目状态](../../STATUS.md)。

## 选择基线

| 复测目标 | 记录 | 使用范围 |
| --- | --- | --- |
| 三面角上传调度 | [12 月 16 日对照](corner-2026-12-16/README.md) | 饱和时的上传、绘制和首次收敛 |
| 后台自动化 | [隐藏窗口硬件基线](hidden-2026-12-13/README.md) | 按机位选取子目录，复测步骤见[采集命令](hidden-2026-12-13/README.md#复测) |
| 前台渲染 | [P4 母星验收](p4-2026-12-13/README.md) | 可见窗口的固定机位与重复路线 |
| 母星覆盖与性能 | [G4 预算](../cube-migration-execution-plan.md#m54-close-coverage-and-performance-evidence)、[V8 验收](motion-2026-12-13/README.md#最终结果) | 核对各机位预算、收敛帧数和资源占用 |
| 区块网格构建 | [地形基准](../terrain-performance.md) | 单独测量网格构建，核对几何输出 |
| 相机旋转 | [平坦世界对照](flat-rotation-baseline.md) | 同一位置静止和转向的逐帧记录 |

## 按场景查找

| 场景 | 实测记录 | 复现材料 |
| --- | --- | --- |
| 风车、接缝与角点 | [风车预算复核](windmill-2026-12-13/README.md)、[角点三版本复测](corner-2026-12-15/README.md) | [回放脚本](../visual/pine-bay-windmill.dsl)、[实机视频](../visual/pine-bay-windmill.mp4) |
| 海岸岩石 | [离线网格与 GPU 遍历](rocks-2026-12-13/README.md)、[自然岩台和性能复测](crag-2026-12-15/README.md) | [自然岩台](../visual/pine-bay-crag.dsl)、[岩石近景](../visual/pine-bay-rock.dsl)、[海岸场景](../visual/pine-bay-rock-coast.dsl) |
| 移动和自然资产 | [V7.5 至 V8](motion-2026-12-13/README.md) | [移动路线](../visual/pine-bay-motion.dsl)、[渲染对照](../visual/homeworld-v8-render-check.dsl) |
| 林线与远景 | [林线复测](forest-2026-12-13/README.md)、[V7.2 空气透视](v7-2026-12-13/README.md) | [林间步行](../visual/pine-bay-walk.dsl)、[晴雨对照](../visual/pine-bay-horizon.jpg) |
| 海水与光照 | [V6 水面开销](v6-2026-12-13/README.md) | [晴天](../visual/pine-bay-side.dsl)、[雨天](../visual/pine-bay-rain.dsl)、[水下](../visual/pine-bay-current.dsl) |
| 接缝与角点绘制 | [绘制耗时分解](homeworld-draw-2026-11-30/README.md)、[边界缓存复测](homeworld-seam-2026-12-01/README.md) | [接缝](homeworld-draw-2026-11-30/seam.dsl)、[角点](homeworld-draw-2026-11-30/corner.dsl) |
| 跨面覆盖 | [M5.3 画面矩阵](cube-surface-matrix-2026-11-10.md) | [用例](../../tests/cube_surface_matrix.cases)、[采集结果](cube-surface-matrix-2026-11-10.tsv) |

## 阶段数据表

- [运行时升级](../../todo/11-runtime-visual-upgrade.md)对应的汇总表包括 [U3 地表](surfaces-2026-12-13/medians.tsv)、[U4 帧内复用](frame-items-2026-12-13/medians.tsv)、[U5 驻留](residency-2026-12-13/medians.tsv)、[U7 大气](atmosphere-2026-12-13/medians.tsv)和 [G4 复测](g4-2026-12-13/medians.tsv)。
- [远景优化](../../todo/12-natural-landscapes.md#v7-前的性能优化)对应 [P0 跟踪数据](p0-2026-12-13/traces.tsv)、[P1 汇总](p1-2026-12-13/medians.tsv)和 [P2 汇总](p2-2026-12-13/medians.tsv)。更早的[母星结构生成基线](homeworld-cga-2026-11-30/medians.tsv)保留于原始采集目录。
