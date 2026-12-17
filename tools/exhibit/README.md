# 重拍《母星纪行》

用游戏的 [调试 DSL](../../docs/debug-dsl.md) 拍摄六处地点，导出单个可离线打开的 HTML 文件。网页包含 34 张照片、3 张短片封面和 6 段无声短片。短片共 712 帧，按各段的放映帧率播放 35.3 秒。

## 从仓库根目录运行

准备 Python 3.11 或更高版本、NumPy、支持 WebP 的 Pillow，以及带 `zscale` 和 `libvpx-vp9` 的 FFmpeg 和 ffprobe。拍摄需要运行中的 Hyprland / Wayland 会话，游戏必须支持 `--debug-hidden` 和 3840×2160 帧缓冲。默认使用 `make` 构建的 `build/normal/voxelcraft`。

```sh
make
python3 tools/exhibit/exhibit.py list
python3 tools/exhibit/exhibit.py capture
python3 tools/exhibit/exhibit.py pack
python3 tools/exhibit/exhibit.py verify
```

在浏览器打开 `build/exhibit/voxelcraft-motherworld-aa.html`。`verify` 用已有素材重新封装并核对 HTML 的 SHA-256，可离线运行。重封时应使用同一版 Pillow 和 WebP 编码库。重拍时硬件、异步加载和天气时钟都可能影响画面。

`capture` 逐组调用 [实机场景脚本](../../scripts/run-scene.sh)。成功后保留媒体和每组的 `take.json`，释放这组的原始截图。最长一组有 138 张 4K 图，请给临时文件和地形缓存预留数 GB。失败时会打印现场目录，里面保留日志及已拍截图。重新运行 `capture` 会检查并复用完成的组。

请直接运行 `capture`，避免外层套用 `./dev gpu run`、`./dev cpu run` 或同一把 `flock`。每组实拍单独加入[共享 GPU 队列](../../docs/development.md#gpu-scheduling)，按 4K 独占任务检查空闲显存。可用 `./dev jobs` 查看 `exhibit-stills-*` 和 `exhibit-films-*` 的排队状态。实机场景脚本退出后立即释放锁，再检查截图和覆盖情况、缩放图像、编码 WebP 或 VP9。游戏内的 PNG 编码和写盘仍在实拍阶段完成。复用已完成的组、封装和校验无需申请 GPU。

每组 `take.json` 用毫秒记录 `gpu_wait_ms`（排队）、`run_ms`（整个实机场景脚本）与 `postprocess_ms`（释放锁后的输入校验、媒体处理与散列计算，截止到写检查点之前）。`vram_free_mib` 是放行时的空闲显存，无法确认时为 `null`。每帧 `records` 保留引擎报告提供的 `capture.render_ms`、`capture.readback_ms`、`capture.encode_ms` 和 `capture.write_ms`，对应截图帧绘制、像素回读、PNG 编码和写盘。这些耗时已包含在 `run_ms` 中。绘制时间包含主线程等待。旧报告未提供的计时字段会省略。

用 `--work` 为不同版本分别指定工作目录。`capture` 支持 `--binary`，封装时会检查所有组使用同一份游戏二进制。每组记录程序、DSL、源图和编码文件的 SHA-256，以及实机相机位置、视野和天气。重新构建游戏后请换用新的工作目录。

每组 `take.json` 的 `records` 按帧保留七项 `render.coverage.*` 计数。拍摄、复用和封装时，近景、远景与巨构缺失数、近景重复数、主画面及阴影中可见的目标细节缺失数都须为零。全局 `target_missing_sections` 还包含视野外正在加载的区段，单独记录，允许非零。缺少这些计数的旧拍摄记录需要用 `--retake` 重拍对应组。

可单独补拍某一组。以下命令在同一目录补齐裂谷静态图与短片，随后只替换静态图。重录完成并通过校验后才会替换已有素材。

```sh
python3 tools/exhibit/exhibit.py capture stills/canyon films/canyon
python3 tools/exhibit/exhibit.py capture stills/canyon --retake
python3 tools/exhibit/exhibit.py pack
```

## 机位与过滤

所有机位都在种子 `1448040515` 的母星上。`stills/` 使用 [林地至轨道往返](../../docs/visual/planet-grand-expedition.dsl)、[穿云](../../docs/visual/planet-cloud-flight.dsl)、[浮岛](../../docs/visual/planet-archipelago.dsl)、[裂谷](../../docs/visual/planet-rift-flight.dsl)、[洞湖](../../docs/visual/planet-cavern-bank.dsl) 和 [环柱内部](../../docs/visual/planet-modules.dsl) 的机位。为便于独立重录，部分镜头通过 `teleport` 或 `surface` 定位。连续飞行与碰撞验收请运行原航线。`sites.json` 的照片编号对应 `screenshot` 前的注释，海拔按玩家的径向高度标注。

`films/` 每段单独运行。裂谷短片由飞船巡航拍摄，其余五段使用自由摄影。封面取巨环第 14 帧、浮岛第 63 帧和洞湖第 1 帧。短片用 Spline36 缩到 1280×720，输出 BT.709 VP9。

照片和封面在线性光空间用 Lanczos 从 4K 原图分别缩到 1920×1080 与 1280×720。1280 档直接编码为质量 97 的 WebP，避免细密的地形纹理经过两次有损压缩。其余七档从 1920 档缩放。网页按设备像素比和实际显示尺寸从九档中选图。

照片拍摄完成后会同时保存两档 WebP。旧照片组缺少 `@1280.webp` 时需用 `--retake` 重拍对应组。短片组已保留封面原图，封装时会从原图生成这两档。

## 离线自检

```sh
./dev dsl check tools/exhibit
python3 tools/exhibit/test_exhibit.py
```

测试用合成图案检查缩放与编码，模拟重录中断与穿模，验证旧素材、错误版本和损坏短片的处理。测试使用临时锁和模拟显存读数，检查实拍独占、后期释放及旧报告兼容，无需启动游戏。
