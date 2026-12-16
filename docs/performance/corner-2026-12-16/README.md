# 母星三面角上传复测

2026 年 12 月 16 日，在同一台主机上交错启动六个独立进程。旧版为 d21d9ae，新版在 19dc3ec 上缩小饱和区域的后台上传批次，并在机位与精细列集合稳定时复用六面远景选择结果。两版均使用[原角点场景](../corner-2026-12-15/current/corner/scene.dsl)，隐藏 Wayland 窗口，1280×720，RTX 5060 Laptop GPU，驱动 620.85.02，CPU 调频策略 powersave。每轮预热 120 帧，采样 600 帧。两版各有三份原始报告。

[比较结果](comparison.txt)列出中位数和极差。上传 p95 从 0.214 ms（极差 0.011）降到 0.160 ms（极差 0.004）。首次稳定从 213 帧（极差 4）推迟到 236 帧（极差 7），比较器判定为回退，三次加载均在 300 帧内稳定。绘制 p95 中位数仍高于 8 ms 预算。首次稳定帧需要与上传一起判断，单个机位无法代表完整的性能矩阵。早期与其他回放或编译重叠的测量不计入本组。

复测使用以下命令。

```sh
root=docs/performance/corner-2026-12-16
scripts/perf-compare.sh "$root/old" "$root/new" --metric upload_p95_ms --metric first_settled_frame --metric cpu_frame_p95_ms --metric cpu_draw_p95_ms --metric gpu_frame_p95_ms --metric cpu_update_p95_ms
```

## 合入异步生成、树叶和洞口后的角点复测

同一场景和环境下另跑了两组，每组从 `d21d9ae` 开始交错执行三轮，每轮独立启动。没有与测试或编译并跑。下表为中位数，括号内是极差。`first_settled_frame` 只反映本地流送稳定时间。远景和备用列的完成情况还要检查截图里的 `far_pending` 和 `live_pending`。本组无法衡量首次进入或传送时的最长停顿。

[第一组](before-culling/comparison.txt)比较 `d21d9ae` 和 `2a61cc3`。CPU 绘制 p95 从 11.348 ms（3.296）上升到 15.099 ms（0.342）。深海地块的水面和海底共用一个包围球，海底越深，水面越难被视锥剔除。第二组把两者分开计算，并在机位固定时复用精细窗口候选列。每组都保留自己的基线，不能将两组的差值归因于某一个改动。

[第二组](final/comparison.txt)的上传耗时有改善，其余五项有回退。三次本地流送仍在 300 帧内稳定。CPU 绘制仍超出 8 ms 预算。

| 指标 | 原版 | 当前版 |
| --- | ---: | ---: |
| 上传 p95（ms） | 0.212（0.006） | 0.145（0.001） |
| 首次稳定（帧） | 214（1） | 221（3） |
| CPU 帧 p95（ms） | 15.414（0.561） | 16.299（0.346） |
| CPU 绘制 p95（ms） | 11.382（0.492） | 12.604（0.537） |
| GPU 帧 p95（ms） | 8.198（0.354） | 8.925（0.252） |
| CPU 更新 p95（ms） | 4.176（0.035） | 4.473（0.092） |

重算时将上面的 `root` 分别改为 `docs/performance/corner-2026-12-16/before-culling` 和 `docs/performance/corner-2026-12-16/final`。
