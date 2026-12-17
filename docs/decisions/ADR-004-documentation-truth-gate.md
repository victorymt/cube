# ADR-004: 文档用登记表、tier 与陈旧检测来保证可核查

## 状态
已采纳

## 日期
2026-10-27（记录日期）

## 背景
`make check-docs` 在提交前检查暂存区里的文档。文本检查能发现断链、重复段落和过时的数字，却无法判断程序是否还支持文档中的命令。[早期检查记录](../architecture/23-doc-truth-gate-2026-10-24.md)列出了漏报案例。

## 决策

[登记表](../doc-claims.json)记录每篇文档的用途、依赖文件和验证命令。`tier` 限定允许写入的内容。`contract` 只描述约定，`record` 可以引用提交标识来追溯实测结果。

对启用 `trackCode` 的文档，检查器比较依赖文件和文档的最后提交时间。若 `verifiedAt` 指向更新的提交，检查器采用该提交的时间。依赖文件更新后，若文档未同步，检查器会报告 `stale document` 并列出复核命令。

[文本检查配置](../../docs-check.config.json)中的 `volatileCountIgnore` 只豁免指定历史报告里的数量提示。例如，代码复核报告保留当时检查的文件数和问题数。链接、登记项和文档可达性仍须通过检查。

`make docs-probe` 默认在同一次启动中核对就绪行、逐项解析[运行时字段](../debug-dsl.md#runtime-namespaces)，再按登记顺序检查命令回复。脚本接近 DSL 文件大小上限或调用者指定 `--batch N` 时，字段可以分批，命令放在最后一批。探针记录失败项后重放剩余检查，重试成功也会保留原有错误。提交钩子只在暂存改动涉及 `src/`、`mk/` 或 `Makefile` 时尝试运行探针。

## 备选方案
### 备选 1：给每份文档配一个专用校验脚本
- 优点：每份文档可以检查自己特有的断言，表达力最强。
- 缺点：检查逻辑随文档数量线性增长，规则会在脚本之间漂移；新增文档要同时写文档和写脚本。
- 未采用原因：同一条规则写两遍就会有两种解释，登记表让检查器保持通用，新增文档变成纯粹的登记动作。

### 备选 2：只保留散文门禁，把真值交给人工评审
- 优点：没有维护成本，不需要 git 历史，pre-commit 永远在亚秒级。
- 缺点：`docs/documentation-rules.md` 里那些“没有脚本检查、属于评审”的条目正是失效发生的地方；散文门禁对“文档描述的东西已经不在了”结构上不可见。
- 未采用原因：三个真实缺陷都在散文门禁全绿时存在，说明这一层不足以支撑文档可信度。

### 备选 3：从源码静态分析推导文档里的运行时名字
- 优点：不依赖图形会话，可以在任何 runner 上跑，还能发现文档漏写的名字。
- 缺点：若干命名空间靠前缀匹配分发，正则会把可推导的名字读得远比文档实际声明的宽，`strcmp` 与 `LOD_DSL_NUMBER` 两种写法混在一起时无法区分哪个是字段。
- 未采用原因：推导出的名字集合显著宽于文档声明的集合，比较就失去了判别力；把文档里的名字喂给真实进程只回答一个问题，即这个名字还解析得出来吗，而这正是唯一需要回答的问题。

## 后果
- 加文档是加数据：`scripts/check-docs-truth.mjs` 的 `makeTargets` 会核验 `recipes` 里的 make 目标真实存在，`pins` 的正则会核验被引用的常量还在源码里，`anchors` 路径消失会报 `missing anchor`。
- 孤儿文档会失败：既没有从 `indexes` 链过来、也没有 `entryPoint` 说明谁读它的文档报 `orphan document`。
- 可达性遍历只把链接目标当文档读，目录链接除外：`[记录](performance/)` 是读者能跟的散文，不是可读的文档。遍历原先对目标直接读文件，遇到目录抛 `EISDIR`，整个门禁崩成一段堆栈，既没报文档问题也没给出裁决；现在非普通文件直接跳过。
- [探针说明](../../tools/probe/README.md)与勘探工具所在目录都纳入文档检查。工具改动后，按登记的关联文件核对使用说明。
- 两层扫描范围必须一致：`docs-check.config.json` 的 `include` 与登记表的 `roots` 不同时直接报错，避免一份文档只过一层检查而读起来像通过。
- 代价：`pins` 是字面正则，只能抓常量变化，抓不到语义变化；`verifiedAt` 记录的是“有人跑过 `recipes`”，`make docs-record` 无法验证这句话是否属实，这是为了让门禁可满足而接受的取舍。
- 代价：`docs-probe` 需要真实帧循环，没有 `WAYLAND_DISPLAY` 与 `XDG_RUNTIME_DIR` 时打印 `skipped` 并退出 0，只有 `--require-display` 才把它变成失败；探测范围只覆盖 flat homeworld 游玩时可达的名字，planet 或特定切换后才成立的字段不在断言范围内。
- 代价：CI 的 docs job 必须 `fetch-depth: 0`，因为它要真实提交历史而不是浅克隆。
- 验证方式：`make check-docs`（散文加真值）、`make docs-probe`、`make docs-record`。

## 证据
- `scripts/check-docs.mjs`：`run`、`proseBlocks`、`relativeLinks`、`visibleLines`、`volatileCountPattern`；锚点收集会隐藏行内代码，避免代码样例伪造 `<a id>`
- `scripts/check-docs-truth.mjs`：`TIERS`、`makeTargets`、`dirtyPaths`、`lastCommitTime`、`revisionTime`、`record`
- `scripts/check-docs-truth.mjs`：`stale document`、`orphan document`、`missing anchor`、`stale pin`、`unknown recipe target`
- `scripts/docs-probe.mjs`：`documentedFields`、`sceneFor`、`finish`、`--require-display`
- `docs/doc-claims.json`：`tier`、`trackCode`、`anchors`、`recipes`、`pins`、`verifiedAt`、`entryPoint`
- `docs-check.config.json`：`include`、`statusOwners`、`volatileCountIgnore`、`volatileCounts`
- `scripts/check-docs.mjs`：`DEFAULT_CONFIG.banCommitIds` 为 `tiered` 时把提交标识判定交给真值层
- `tools/git-hooks/pre-commit`：无条件 `make check-docs`，`SKIP_DOCS_PROBE` 与无 Wayland 时显式跳过 `docs-probe`
- `.github/workflows/ci.yml`：`docs` job 的 `fetch-depth: 0` 与失败时的 truth 明细步骤
- `src/core/debug_control.c`：`DebugControlCommandGroups`（ready 行由它生成，探测逐字比较）
- [文档门禁记录](../architecture/23-doc-truth-gate-2026-10-24.md)
- [文档规则](../documentation-rules.md)

Field batches must exit successfully and reach the DSL exit marker. Static checks resolve root-relative links within the repository and ignore headings in code fences. Inline code may show an HTML comment delimiter without hiding subsequent links; a multiline span is confined to its Markdown paragraph or list item, so an unmatched delimiter cannot hide later links in another item or heading. In heading fragments, underscores within identifiers are literal.
