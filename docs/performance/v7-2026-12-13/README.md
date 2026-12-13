# V7.2 远景与空气透视的后台复测

晴雨海湾的 CPU 绘制和 GPU 帧 p95 均高于[后台基准](../hidden-2026-12-13/README.md)，中心和角点耗时差异在基准极差内。四个机位的中位数都在时间预算内。本轮只测了四个机位，完整 G4 留给 V8。

## 测量条件

2026-12-13，Hyprland、Wayland `wayland-1`、Ryzen 9 7845HX、`powersave`、boost 开启，`renderD128` 和 `renderD129` 可见。每个进程记录了隐藏窗口、1280×720、NVIDIA GeForce RTX 5060 Laptop GPU、驱动 620.85.02。中等画质，视距使用各机位原设置，关闭追踪。每轮独立进程预热 120 帧、采样 600 帧，GPU 有效查询均为 600 帧。显卡每两秒采样一次，未锁频。

| 构建 | P-state | 图形频率 MHz | 功耗 W |
| --- | --- | ---: | ---: |
| [同期旧版](control/gpu.csv) | P0/P2/P4 | 405–2437 | 10.89–46.21 |
| [远景全网格提交](unculled/gpu.csv) | P0/P2/P4/P5 | 382–2445 | 10.44–42.91 |
| [视野裁剪后](final/gpu.csv) | P0/P2/P4/P5 | 517–2332 | 10.56–45.91 |
| [晴天复核](recheck/gpu.csv) | P0/P2/P4/P5 | 375–2287 | 10.40–45.05 |

## 分机位比较

[逐轮记录](samples.tsv)保留原始三次运行，表中为三轮中位数和极差，耗时单位为毫秒。链接指向 `scripts/perf-compare.sh` 的输出。海湾在地形就绪后开始采样，中心和角点包含加载过程。

| 机位与实际视距 | CPU 帧 p95 | 更新 p95 | 绘制 p95 | 上传 p95 | GPU 帧 p95 | 首次收敛帧 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [晴天海湾 10](final/side/comparison.txt) | 6.633 (0.081) | 2.650 (0.017) | 4.003 (0.088) | 0 (0) | 4.359 (0.175) | 已就绪 |
| [大雨海湾 10](final/rain/comparison.txt) | 6.676 (0.016) | 2.640 (0.024) | 4.074 (0.019) | 0 (0) | 4.175 (0.036) | 已就绪 |
| [中心 12](final/center/comparison.txt) | 6.437 (0.034) | 3.973 (0.070) | 2.992 (0.033) | 0.069 (0.001) | 2.563 (0.084) | 203 (6) |
| [角点 12](final/corner/comparison.txt) | 13.595 (0.052) | 6.913 (0.082) | 7.800 (0.046) | 0.199 (0.004) | 7.125 (0.147) | 227 (1) |

[初版晴天](unculled/side/comparison.txt)绘制 p95 达到 7.522 (3.626)，前两轮连更新耗时也升高。已核对渲染设备、驱动、显卡频率和功耗。[同期旧版晴天](control/side/comparison.txt)与[雨天](control/rain/comparison.txt)绘制 p95 分别为 3.571 (0.079)、3.612 (0.029)。首组波动较大，无法把差值全部归给远景。初版角点为 8.433 (0.805)，超过 8 毫秒绘制预算。最终版只剔除四角都在同一裁剪平面外的网格，保留穿过画面边缘的三角形。

远景批次计入 `instrumented_draw_calls` 和 `solid_draws`。`render.coverage.main_*` 只描述流送区段，远景不占地形网格槽位。中心的绘制调用和峰值 RSS 增幅超过基准波动。所有最终版回放的 `coverage.cube.local_terrain_ready` 都为真，目标细节缺失均为零。

[晴天首轮](final/side/run1.keyvalue)有 591 个可见区段，实际绘制 459 个，实体、水和植被三角形分别为 183968、31168、2534。其余两次和归档基准绘制 460 个区段，分别为 196140、32140、2554 个三角形。首轮累计取消网格 72 次，其余两轮各 16 次。缺少逐区段证据，无法从该差异确定原因。

另外用同一二进制做了[晴天独立复核](recheck/side/comparison.txt)。三次区段数和三类三角形数都与基准一致。CPU 帧、更新、绘制和 GPU 帧 p95 分别为 6.633 (0.137)、2.656 (0.028)、4.001 (0.104)、4.365 (0.102) 毫秒，上传为 0 (0)。对照同模式基准，绘制和 GPU 帧分别增加 0.440 和 0.432 毫秒。首次异常样本原样保留，两组分别统计。

## 复测

在仓库根目录构建后，按机位选用 `side`、`rain`、`center` 或 `corner`，每组使用独立目录。晴雨和内陆的[画面对照](../../visual/pine-bay-horizon.jpg)使用单独的截图 DSL。

```sh
site=side
base=docs/performance/hidden-2026-12-13/$site
out=$(mktemp -d)
for i in 1 2 3; do
    scripts/run-scene.sh --binary build/normal/voxelcraft --no-trace --timeout 240 \
        --scene-file "$base/scene.dsl" --run-dir "$out/run$i"
done
scripts/perf-compare.sh "$base" "$out"
```
