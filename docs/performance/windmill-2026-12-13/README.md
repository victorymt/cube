# 母星风车实测，2026 年 12 月 13 日

[松湾近景](../../visual/pine-bay-windmill.jpg)、接缝、重复路线通过本轮逐场景预算检查。**角点连续两组未通过 CPU 帧 p95 增幅 5% 的限制。** 两次差值均小于基线自身极差，无法归因于风车。本轮只复核四个场景，完整十组 G4 以往的通过记录只适用于对应版本。

## 实测与判定

基线为风车接入前的 [V9.0 程序](../rocks-2026-12-13/binary.sha256)，候选为 `752cd57`。每行使用各三个独立进程，分别预热 120 帧、采样 600 帧。共 30 个进程，18,000 个 GPU 帧样本。表中为 p95 的中位数（极差），单位毫秒。各项数据见[首轮](medians.tsv)与[角点复测](recheck/medians.tsv)。

| 场景与视距 | CPU 基线 | CPU 风车 | GPU 基线 | GPU 风车 |
| --- | ---: | ---: | ---: | ---: |
| [松湾近景 8](candidate/shore/comparison.txt) | 2.862 (0.143) | 2.890 (1.684) | 2.679 (0.089) | 2.652 (0.170) |
| [接缝 12](candidate/seam/comparison.txt) | 5.768 (1.847) | 5.758 (3.874) | 1.697 (1.160) | 1.751 (2.496) |
| [重复路线 3](candidate/repeat/comparison.txt) | 2.694 (3.841) | 2.599 (0.262) | 1.317 (0.077) | 1.358 (0.056) |
| [角点 12](candidate/corner/comparison.txt) | 6.200 (11.151) | 6.701 (1.906) | 2.040 (6.201) | 3.326 (1.187) |
| [角点复测 12](recheck/candidate/corner/comparison.txt) | 6.945 (14.815) | 7.879 (3.010) | 2.277 (4.831) | 2.754 (0.481) |

[末帧报告](captures.tsv)显示近景有两座风车，主视图实体绘制从 226 增至 230，实体三角形从 79,650 增至 85,602。两版都绘制 278 个区段，水体 5,164、植被 58,514 个三角形。接缝收敛中位数从 288（3）帧到 286（1）帧，低于 300 帧上限。两组角点的 1,101 个绘制区段、926 次实体绘制、406,946 个实体三角形和 41,306 个水体三角形一致。[复测](recheck/captures.tsv)也没有风车进入角点主视图或阴影。所有固定机位的已接纳列均就绪，目标细节缺口为零。接缝和角点分别请求 942 和 1,342 列，均达到 625 列上限。

两版使用 Ryzen 9 7845HX、powersave、RTX 5060 Laptop、驱动 620.85.02，隐藏 Wayland 窗口，1280×720，中画质。显卡未锁频。[首轮采样](gpu.csv)为 P0/P2/P4，795–2505 MHz，12.94–50.15 W。[角点复测](recheck/gpu.csv)为 P2/P4，727–2452 MHz，12.02–38.80 W。频率和功耗每秒采集一次，无法单独解释帧级波动。保留[首轮进程顺序](runs.txt)与[复测顺序](recheck/runs.txt)。扩大投放前优先查角点 CPU 绘制耗时和基线波动。

## 复核

按[隐藏采集流程](../hidden-2026-12-13/README.md#复测)使用各场景目录中的 `scene.dsl` 和 `--perf` 路线。两版摘要保存在 [binary.sha256](binary.sha256)。逐场景调用原有 `check_site`，内部执行 `scripts/perf-compare.sh` 并独立检查固定预算。以下命令从仓库根目录运行，角点两次均应报告超限。

```sh
python3 - <<'PY'
from pathlib import Path
from runpy import run_path
check = run_path('scripts/check-homeworld-g4.py')['check_site']
root = Path('docs/performance/windmill-2026-12-13')
for path, sites in [(root, ['shore','seam','corner','repeat']), (root/'recheck', ['corner'])]:
    for site in sites:
        print(site, check(path/'baseline', path/'candidate', site))
PY
```
