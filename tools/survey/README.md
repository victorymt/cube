# 从 CPU 勘探到《宇宙地理图鉴》

在 Linux 项目根目录运行，使用 Python 3.11 或更高版本和标准库。`scan` 从母星的 `varied` 地形采样，`replan` 可离线重做机位与图版。只有 `live` 会启动游戏、预约 GPU。照片经人工逐张评审后才能收入图鉴。

## 先看预算，再采样

```sh
make modules
python3 tools/survey/survey.py scan --out build/atlas --dry-run
./dev cpu status
./dev cpu run --profile survey --label atlas -- \
    env -u DISPLAY -u WAYLAND_DISPLAY -u WAYLAND_SOCKET \
    python3 tools/survey/survey.py scan --out build/atlas
python3 tools/survey/survey.py verify --out build/atlas
```

`--dry-run` 只计算参数与列数上限，无需编译，也不创建目录。默认勘探两个种子、六个面，最多采 26,520 列，复筛 12 站并给出最多 6 个机位。`./dev cpu run --profile survey` 根据 CPU 和内存余量排队，为每份勘探任务分配一个逻辑核。单任务一次处理一个网格。并行作业请分开 `--out`，避免重复提交同一批种子。

| 参数 | 单位、范围与默认值 |
|---|---|
| `--seed` | 可重复，最多 64 个互异的无符号 32 位世界种子。默认 `0` 和 `1234`。`0` 等效于 `1448040515`，两者不可同时给出 |
| `--face` | 可重复，默认六面。`0..5` 依次是 `+X -X +Y -Y +Z -Z` |
| `--coarse-radius`、`--radius` | 从中心到每边的采样间隔数，范围 `1..96`，默认粗扫 `11`，精扫 `20`。每块共 `(2 × radius + 1)²` 列 |
| `--coarse-step`、`--step` | 相邻样点相差的面格数，范围 `1..65535`。粗扫默认取 `min(65535, floor(262144 / (2 × coarse_radius + 1)))`，精扫默认 `128` |
| `--refine`、`--keep` | 精扫站数上限、成功规划的机位数上限，默认 `12`、`6`。满足 `1 ≤ keep ≤ refine ≤ 128` |
| `--max-columns` | 粗扫列数加上所有精扫网格的最大列数。默认 `250000`，上限 `1000000`。不计每条剖面的径向体素数 |

每面以 `(131072, 131072)` 为粗扫中心。`radius × step` 至多为半面 `131072` 格，粗扫须严格小于半面。精扫可以跨面。地表弯曲会使同样的格数对应不同的空间距离。回访请用 CSV 每列的实际 `face,u,v`，距离使用引擎给出的 `x,y,z` 计算。

下面这组参数最多采 106,080 列，含 48 块粗扫网格、48 块精扫网格，目标为 16 站。每次新增或更换采样参数时使用新的输出目录。

```sh
./dev cpu run --profile survey --label atlas-wide -- \
    python3 tools/survey/survey.py scan --out build/atlas-wide \
    --seed 0 --seed 1234 --seed 2718 --seed 31415 \
    --seed 65537 --seed 100003 --seed 104729 --seed 20261217 \
    --coarse-radius 11 --radius 20 --step 128 --refine 48 --keep 16
```

## 读懂排名与图版

1. 每块网格用 [地形探针](../probe/README.md) 读取 `anchor.dsl`，通过引擎解析中心位置并记录区块与生成器版本。粗扫和精扫都使用真实地形列。粗扫跳过径向剖面。
2. 每个种子的每一面按主题保留至多四个粗扫候选。优先尝试未覆盖的主题，再考虑高度、邻域落差、坡度与特征强度。同种子按基面弦距去重，跨面也保持至少 `2 × radius × step` 米的中心间距。不同种子独立。
3. 精扫重新识别山地、冰雪、峡谷、湖盆、海岸、悬岩、洞厅或平原。`relief` 为地形高度极差，包含水底。`visible_relief` 用水面覆盖水底后再求极差，海水与地表水相交时取较高水位。两者都描述整块网格，不能直接当作镜头内的山高。悬岩和洞厅以独立地层统计。各类占比按样点计。
4. `score` 满分 100。覆盖水底后的极差占 40 分，第 10 到 90 百分位的高度差占 20 分，干地网格坡度的第 90 百分位占 12 分，对向谷壁相对另一轴的深度占 8 分，主题特征占 20 分。分项见 `points`。机位优先级 `rank` 另考虑已选主题、种子与行星面，鼓励多样性。
5. 从真实采样点中选择机位与目标，估算球面曲率、水面和悬岩对视线的影响。没有可用视线时记录原因并尝试下一站。候选少、去重或机位受阻时结果可能少于预算。

`ranking.csv` 按精扫分数列出所有复筛结果，`planned` 为已规划，`blocked` 为无可用机位，`reserve` 为后备。`manifest.json` 记录入选站的参数、分数、机位与文件摘要。每个 `sites/<id>/` 内有网格 `terrain.csv`、定位脚本 `anchor.dsl` 和日志 `probe.log`。入选站另有 `camera.dsl`、地形图 `terrain.svg` 和剖面图 `profile.svg`。

地图的 `+du` 向右、`+dv` 向下。A–B 对应 `dv=0` 的采样列，每列径向逐米取材质，横向以 `step` 格为间隔，细洞和薄壁可能落在列间。CPU 采样不包含存档改动、动态生态、建筑和天气。地表机位也未必看得到地下洞厅。应对照实机图检查构图、遮挡、闪烁和地形细节。

## 续跑与离线重排

同目录写入互斥。中断后重跑相同命令，工具会检查 `plan.json` 和探针二进制摘要。已有 `receipt.json` 的块须通过请求参数、文件 SHA-256、位置证明和网格校验，损坏的缓存会报错。未完成的块可以重做。已手动修改的机位和图版会阻止续写，请保留原文件并换新目录。入选站的来源、地址、坡度、地层、剖面、地图和摄影脚本全部通过复核后，才发布 `manifest.json`。

`verify` 只读检查入选站，输出的 `sample_columns` 和 `profile_columns` 仅统计这些站。对已经完成的目录重复原 `scan` 或 `replan` 命令，可进一步检查所有粗扫、后备和受阻站点的缓存，重新核对候选顺序、排名表与汇总数据。该过程不会补采缺失的网格或改写已发布结果。重复 `replan` 时也会比对源目录和目标目录中的原始数据。

需要调整 `--keep`、更新机位算法或重拍时，可从已有采样在另一个目录里重新规划。源与目标不能相同或相互包含。`replan` 沿用原有网格参数，只导入已完成的原始采样，缺块会报错。已有照片与评审保留在源目录。更换地形生成器时应重新 `scan`。

```sh
./dev cpu run --profile survey --label atlas-replan -- \
    python3 tools/survey/survey.py replan --source build/atlas --out build/atlas-next --keep 4
```

## 实机摄影、选片与出书

```sh
make voxelcraft
python3 tools/survey/survey.py live --out build/atlas --resolution 1280x720
```

直接运行 `live`，不要套用外层 CPU 或 GPU 预约。默认拍摄前六站。可重复传入 `--id` 指定清单中的站点，`--binary` 指定可执行文件，`--timeout` 设置每组实拍的超时秒数，默认 `900`。同种子的机位在同一次游戏启动中拍摄。每组独立预约 GPU，宽高分别不超过 `1280`、`720` 时申请 `preview`，更大尺寸申请 `exclusive`。

摄影脚本通过 [调试 DSL](../../docs/debug-dsl.md) 设定世界、机位、视野、天气和时间，等待地表、远景、主视图与阴影就绪后截图。实拍记录核对硬件渲染、种子、地址、相机、地形高度、加载计数、PNG 和报告。相同请求可以复核已完成的组并续拍。`live.json` 发布后如需改变拍摄方案，请先 `replan` 到新目录。

按 `review.json` 的 `photo` 路径查看每张原图。逐项把 `decision` 从 `pending` 改成 `select` 或 `reject`，填入具体观察理由 `reason`，可选填 `title`。保留 `id`、`photo` 和 `photo_sha256`。可调整 `decisions` 数组顺序决定图鉴顺序。

```sh
python3 tools/survey/survey.py review --out build/atlas
python3 tools/survey/survey.py verify --out build/atlas --require-live
python3 tools/survey/survey.py book --out build/atlas
```

`review` 更新 `photographs.json`，全部拒绝时保留空选集。实拍复核与出书要求至少一张通过。默认单文件 `build/atlas/atlas.html`，可用 `--html` 指定新路径。图鉴可按种子和主题筛选，六面展开图的实心点可跳转到入选照片，空心点标示其他已核验站。左右键切换站点，数字键 `1`、`2`、`3` 切换「实景」「地形与剖面」「机位档案」。

### 合刊

多批次均已完成选片时，`book --include` 可重复指定附加目录。主批次排在最前，随后按命令行顺序追加各批次的入选照片。每份档案独立执行实拍复核，保留各自的勘探清单、摄影记录和评语。相同种子在展开图中汇合。请使用互不重复的目录和站点 ID，候选站也须唯一。同批旧机位和重拍版本只取其中一份。

```sh
python3 tools/survey/survey.py book --out build/atlas \
    --include build/atlas-wide --include build/atlas-caves \
    --html build/collected-atlas.html
```

合刊期间主目录独占，附加目录共享只读。其他任务正在写入时命令会报错，可稍后重试。省略 `--html` 时在主目录生成 `atlas.html`，自定义输出不得写入附加目录。

## 无图形上下文回归

```sh
./dev test survey
```

该命令自动执行 `make modules`，移除 `DISPLAY`、`WAYLAND_DISPLAY`、`WAYLAND_SOCKET`，依次测试探针定位守卫、地形预览和 `tests/test_survey*.py`。实拍模块的单元测试模拟调度与截图报告，真实 GPU 与 CPU 的交叉验证由 `live` 完成。
