# 插件管理专项验收记录

2026-12-20 · [实施方案](plugin-management.md) · [专项 #146](https://github.com/03PIE-Eve/Loom/issues/146)

本次核对工作台契约 9。Windows 实包测试使用干净的临时档案。所有重启均指退出并重开工作台。未启动模型服务，未执行正式长稳，未操作用户的安装目录。

## Windows 正式包与候选对照

Loom 2.2.4、Ela 2.2.7、Runtime Logs 2.2.0，比较 Workspace Extensions 2.2.0 与候选管理器。使用同一组已核验的归档，分别创建独立档案。每一行均通过管理器和工作台读回，AI UI 的驻留版本另由输出源核对。

| 场景 | 预期与实测 |
| --- | --- |
| AI UI 0.14.2 首装、同包重装、停用与再启用 | 单个实例，无待重启。重复安装不多建实例或重置禁用意图 |
| 0.14.2 已驻留，更新至 0.14.3 | 发布版预览 `pending=0`，提交后已安装 0.14.3，驻留 0.14.2，`pending=1`。候选预览已正确显示需要重启 |
| 损坏包和失效确认 | 错误归档、篡改待生效标记和重复旧确认均拒绝。失败时原版本仍能读回 |
| 重启前恢复到 0.14.2 | 已安装和驻留版本再次相同，待重启标记消失。再升到 0.14.3，退出并重开后实际驻留 0.14.3，标记消失 |
| 普通卸载、移除引用、恢复与清空设置 | 保留设置时缺包引用可见，允许重新安装复用或显式移除。移除后重开不复现。清空工作区设置后没有对应条目 |
| 简体中文 1.0.0 → 1.0.3 | 未选中时安装无需重启。启用后再撤销可消除等待。已选中文时更新真实翻译内容，候选提示重启，重开后 1.0.3 为当前语言 |
| 最终清点 | 移除语言包并重开，管理器只列出内置角色，AI UI 不再驻留 |

[正式角色对照](https://github.com/03PIE-Eve/Loom/actions/runs/50601791581) 和 [候选管理器复验](https://github.com/03PIE-Eve/Loom/actions/runs/50604534239) 各跑通 9 个跨进程阶段和 72 项 SDK 验收。候选取 `2f806e4`，另通过 8 项管理器测试。基线保留原始预告差异，不能计为预告正确。

## 测试夹具和界面

| 层次 | 检查和结果 |
| --- | --- |
| 管理器 · Windows | [修复前 7/8](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50601110020) 在更新前缺少重启预告。[修复后 8/8](https://github.com/03PIE-Eve/Loom-Workspace-Extensions/actions/runs/50601536086)。真实测试 DLL 另覆盖空闲换代影响、旧快照、文件写入失败、其他工作台阻止清理、清理回调失败重试、保留无关配置与未登记工作区 |
| 桌面 · Windows | [245/245](https://github.com/03PIE-Eve/Loom-Desktop-Ela/actions/runs/50607219770) 覆盖目录、文件夹、分组更新、键盘和高分屏。该轮桌面提交为 `1f943a0`。混合组合使用模拟管理器，验证选择、顺序和回执，不推断实际 AI 支持热换 |
| 语言包 | [构建](https://github.com/03PIE-Eve/Loom-Language-zh-CN/actions/runs/50607197713)通过。包内 767/767 个当前桌面英文键均有简体中文翻译且数字占位符一致。另在 Linux 目录中，用 1.0.0 至 1.0.3 四个正式语言包验证 21 个步骤 |
| Linux Core | `core-gcc-debug`，独立构建，511/511。只覆盖可移植路径 |
| Linux Qt 5.15.2 | 原生首页 100%、150%、200% 各 11 项通过。XCB 复验目录、组更新、单项与并行更新、在线来源、详情、功能、变更记录、偏好文件和语言包。使用真实界面与隔离测试清单 |
| 已知差异 | Linux XCB 的输出通道键盘检查在 v2.2.7 与候选均失败。Qt 返回角色 `ComboBox`，控件名称为 `Output Channel`，无障碍名称和值均为 `All Channels`。Windows 对应用例通过。未放宽断言 |
| 网页演练 | 46 项离线交互检查，包括 320 至 1660 像素宽度。混合更新、组合启停、卸载保护和重启使用模拟数据。无模型请求或系统安装操作 |

### 跨仓验收

- [首次组合](https://github.com/03PIE-Eve/Loom/actions/runs/50600010075)在角色要求精确匹配 WorkbenchHost 2.2.0、构建树提供 2.2.4 时失败。未去掉版本检查。
- [指定 SDK 2.2.0 的三角色联调](https://github.com/03PIE-Eve/Loom/actions/runs/50607222273)固定日志 `038ec1f`、管理器 `82ac9f0` 和桌面 `1f943a0`。单独核对宿主换代与角色恢复。
- [Loom 2.2.4 与两个候选角色](https://github.com/03PIE-Eve/Loom/actions/runs/50608113467)固定管理器 `82ac9f0`、桌面 `8eddb38`，包含失败重试后继续校验目录意图的修复。角色使用独立的正式 SDK 2.2.0 构建，宿主使用 2.2.4。结果按运行回执更新。

## 现有可选包

本表是验收时的归档快照。用发布资产摘要核对包，对照 `package.json`、原生包 `module.json`、登记的模块和插件身份。表格链接到当时的具体版本，摘要取整个 `.pluginpkg`。实际发现入口由[桌面登记清单](https://github.com/03PIE-Eve/Loom-Desktop-Ela/blob/8eddb383112ce32fcee0756a51607f4a3cc06bd2/extension-catalog.json)维护。

| 模块 | 发行包 | 声明 | 入口 | SHA-256 |
| --- | --- | --- | --- | --- |
| community.pluginruntime.language.zh-cn | [1.0.3](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.3) | 语言资源 | 在线审阅 | `3e17ae0c4ac76a31b51d92eab9a65345603accdef8683e3383d4176d801b6958` |
| org.loom.ai.agent | [0.26.0](https://github.com/03PIE-Eve/Loom-AI-Agent/releases/tag/v0.26.0) | `restartOnly` | 在线审阅 | `7700dce63b66a867d462a328fc8fa2ce12672770da7b0c3c772ff7523ae0ac21` |
| org.loom.ai.capability.bridge | [0.2.0](https://github.com/03PIE-Eve/Loom-AI-Capability-Bridge/releases/tag/v0.2.0) | `restartOnly` | 在线审阅 | `f6e08e2fd4718fe674bff9f1440df1258df1046e7f46037ab7a633e9132a99aa` |
| org.loom.ai.compaction | [0.6.0](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.0) | `restartOnly` | 在线审阅 | `ed3f0471e13719f806078193f5ad922e2e63cda52a971aa6c30c38c3384cb2b8` |
| org.loom.ai.harness | [0.18.0](https://github.com/03PIE-Eve/Loom-AI-Harness/releases/tag/v0.18.0) | `restartOnly` | 在线审阅 | `670ca73e439e73945c7b806f17957efca3278520b4f1369b1b8292cf542e2210` |
| org.loom.ai.llm | [1.6.0](https://github.com/03PIE-Eve/Loom-AI-LLM/releases/tag/v1.6.0) | `restartOnly` | 在线审阅 | `aa4f6d583aad523fab9383eb3b8708261f6c4f9218f82b7c2a99c670ff6caeb7` |
| org.loom.ai.session | [0.14.0](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.14.0) | `restartOnly` | 在线审阅 | `0ff258b796d7d70771a59c3abaf6b5676139294ef9e9754e58ad9f39f4d7914b` |
| org.loom.ai.tool.files | [0.10.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.0) | `restartOnly` | 在线审阅 | `667786dc4463af24d232a6ab8936adf7b217df37d247d88f271143649c053924` |
| org.loom.ai.tool.materials | [0.5.0](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.5.0) | `restartOnly` | 在线审阅 | `13f9a18e25ed8c942e59760a4085c2ad6d370a9ed509643d79187d8f1e09f875` |
| org.loom.ai.ui | [0.14.3](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.3) | `restartOnly` | 在线审阅 | `752d68b3a23aa6b492ec0d3919cd89f8bb5459c414713b4e3a9ac009eac1bbb1` |
| org.loom.platform.capability | [0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | `recreate` | 本地导入 | `25b4bc9c3f1dffda139e15b4cbc3d5d9b1acb6181e83a18ae6ba84c9db74ea4d` |
| org.loom.platform.observability | [0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | `recreate` | 本地导入 | `6f11090753fb19fb2333909d1af7f012257c31f8dea2078a9439b9112350a530` |
| org.loom.platform.permission | [0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | `recreate` | 本地导入 | `146145d18fbd459ea6980da9f8ed665229ab471d730fa66d684a22936f87d184` |
| org.loom.platform.storage | [0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | `recreate` | 本地导入 | `71df0c7bc9c78339655a43e822259b09a34b8dd0ad21acd8927b9a2e838d89fa` |
| org.loom.platform.task | [0.2.0](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.0) | `recreate` | 本地导入 | `33a2e81b537bdfe39b3732659c6669e80359726d1a19b6a69db7d8398d9428fe` |

9 个 AI 相关原生包为 `restartOnly`，5 个平台服务为 `recreate`。后者允许重建实例。两者在已有不同驻留镜像时都不能仅靠重建完成 DLL 热替换。现有发行样本没有 `replaceWhenIdle` 原生包。此判断来自声明与宿主规划实现，实际换版对照限于表首的正式包与另列的测试插件。

LLM 声明 UI 和 Session 必需、Compaction 可选。Agent 声明 Harness 必需。依赖由原入口按版本范围审阅。可选项、用户整理和已有安装记录不能证明删除权限。平台服务位于同一多包发布中，缺少可供当前在线流程核验的单模块发行描述，保留本地导入。

## 复验入口

1. Windows x64 使用 MSVC、Qt 5.15.2，先准备 `ela-msvc-release` 构建树与安装版 SDK。执行 [tools/test-single-extension.ps1](../tools/test-single-extension.ps1) 可按归档摘要验证发布版。脚本每轮创建新档案，依次执行 `install`、`update`、`keep`、`forget`、`clear`、`language`、`translate`、`remove-language`、`empty`。
2. 在 [SDK 手动工作流](../.github/workflows/sdk-artifact.yml) 选择 `single-extension`。需要候选时提供 `manager-commit` 或 `desktop-commit` 的完整提交，角色以 `msvc-release` 或 `msvc-test-release` 构建并执行 CTest。保留默认的日志角色，不覆盖发布锁。检查 `SINGLE candidate`、`SINGLE preview`、`SINGLE inventory` 和 9 个 `SINGLE PASS`。停用长稳和模型联调输入。
3. Windows 人工验收从首页的设置打开“应用图标与文件夹”。新建文件夹，移入两个插件，分别检查长按、右键、回车、搜索成员、关闭重开、移出和解散。核对每步前后的启用、实例数和安装记录。未安装页检查本地与在线入口。更新审阅默认不选，快捷选择不得勾选忙碌、待重启、需配套或未核验成员。当前清单没有符合条件的项时快捷按钮应禁用。
