# 母星三面角上传复测

2026 年 12 月 16 日，在同一台主机上交错启动六个独立进程。旧版为 d21d9ae，新版在 19dc3ec 上缩小饱和区域的后台上传批次，并在机位与精细列集合稳定时复用六面远景选择结果。两版均使用[原角点场景](../corner-2026-12-15/current/corner/scene.dsl)，隐藏 Wayland 窗口，1280×720，RTX 5060 Laptop GPU，驱动 620.85.02，CPU 调频策略 powersave。每轮预热 120 帧，采样 600 帧。两版各有三份原始报告。

[比较结果](comparison.txt)列出中位数和极差。上传 p95 从 0.214 ms（极差 0.011）降到 0.160 ms（极差 0.004）。首次稳定从 213 帧（极差 4）推迟到 236 帧（极差 7），比较器判定为回退，三次加载均在 300 帧内稳定。绘制 p95 中位数仍高于 8 ms 预算。首次稳定帧需要与上传一起判断，单个机位无法代表完整的性能矩阵。早期与其他回放或编译重叠的测量不计入本组。

复测使用以下命令。

```sh
root=docs/performance/corner-2026-12-16
scripts/perf-compare.sh "$root/old" "$root/new" --metric upload_p95_ms --metric first_settled_frame --metric cpu_frame_p95_ms --metric cpu_draw_p95_ms --metric gpu_frame_p95_ms --metric cpu_update_p95_ms
```
