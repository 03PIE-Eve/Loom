# Loom 2.2.8 空闲热更新与发行验收

2026-12-21 · Windows x64 · 工作台契约 9 · PluginRuntime SDK 1.0.0 · [路线图](roadmap.md) · [升级与回退](windows-installer.md#从-227-升级)

[完整安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.8/Loom-2.2.8-windows-x64-setup.exe) · [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.8/Loom-2.2.8-windows-x64-setup.exe.sha256) · [简体中文 1.0.4](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/download/v1.0.4/community.pluginruntime.language.zh-cn-1.0.4.pluginpkg) · [三个独立插件与摘要](idle-service-updates.md#正式插件附件)

[工作台 2.2.8](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.8) 支持多端口订阅、转发工具与可选观察者在换版后重新连接。安装器仍包含 Ela 桌面 2.2.9、工作区扩展管理器 2.2.2、运行日志 2.2.0。安装器未做 Authenticode 签名，请核对下方摘要。

## 安装后手验

1. 备份工作区、设置、插件数据、旧插件包和 2.2.7 安装器。从托盘完全退出，覆盖安装到原目录。在 **帮助 → 关于 Loom** 确认 2.2.8，核对三个预装角色、工作区、启用状态和数据。
2. 在原工作区按需安装 [Tool Files 0.10.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/download/v0.10.1/loom_ai_tool_files.pluginpkg)、[Compaction 0.6.1](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/download/v0.6.1/loom_ai_compaction.pluginpkg)、[Observability 0.2.1](https://github.com/03PIE-Eve/Loom-Platform/releases/download/v0.2.1/loom_platform_observability.pluginpkg)。前两项可用详情页检查更新。第三项点 **＋** 选择本地文件。无需重装其余四项通用服务。
3. 如果旧插件仍在运行，先核对更新提示，安装完成后可统一退出并重开一次。从宿主诊断窗口核对实际运行版本，与扩展详情中的已安装版本比对。检查文件面板和只读检索。未连接模型网关时，压缩服务可以等待。追踪服务的历史只存在于本进程。
4. 下次有兼容更新时，在文件夹菜单打开 **审阅整组更新**。核对每项的生效方式。可只选空闲的成员。取消等待后旧服务应仍可用。空闲时确认更新，工作台进程和未选插件保持原状。此次只发布三个首个支持版本，后继版本与故障包限隔离测试。
5. 安装损坏时先退出并运行同一安装器修复。如需退回，另存新数据，选择保留配置卸载，安装旧工作台并恢复对应备份与插件。直接覆盖降级会被阻止。

## 主线与交付

[宿主 #154](https://github.com/03PIE-Eve/Loom/pull/154) 合并后用同一提交发布 SDK 和工作台。[主线回归](https://github.com/03PIE-Eve/Loom/actions/runs/50708263536)中 GCC、MSVC 各通过 513 项。内存检查中 467 例正常退出，46 例故障注入与预期保留基线一致。Windows 与 Linux 对 100 组各 1,000 步的生命周期输入分别回放两遍，结果相符，意外保留为零。短回放不折算正式长稳时长。

| 发行 | 主线提交 | 验收构建 | 上传 |
| --- | --- | --- | --- |
| [Workbench SDK 2.2.8](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.8) | [3c7d30b4e19f0c2378ae169b1646095c59d06e2c20f414a0053aa7139afcc47f](https://github.com/03PIE-Eve/Loom/commit/3c7d30b4e19f0c2378ae169b1646095c59d06e2c20f414a0053aa7139afcc47f) | [50708297244](https://github.com/03PIE-Eve/Loom/actions/runs/50708297244) | [50709261706](https://github.com/03PIE-Eve/Loom/actions/runs/50709261706) |
| [Loom 2.2.8](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.8) | [3c7d30b4e19f0c2378ae169b1646095c59d06e2c20f414a0053aa7139afcc47f](https://github.com/03PIE-Eve/Loom/commit/3c7d30b4e19f0c2378ae169b1646095c59d06e2c20f414a0053aa7139afcc47f) | [50709574387](https://github.com/03PIE-Eve/Loom/actions/runs/50709574387) | [50713756546](https://github.com/03PIE-Eve/Loom/actions/runs/50713756546) |

[安装器验收](https://github.com/03PIE-Eve/Loom/actions/runs/50709574387)在 Windows 临时普通账户通过 27/27。全新安装 6/6，包含打开、拒绝损坏版本、修复、保留配置卸载、重装重开和最终卸载。从 [2.2.7](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.7) 托管升级 9/9，另查备份、保留升级、阻止直接降级和回退重开。读回版本、配置及实际装入的模块。

## 扩展与角色联调

[单包首次运行](https://github.com/03PIE-Eve/Loom/actions/runs/50708320732)与[三角色首次运行](https://github.com/03PIE-Eve/Loom/actions/runs/50708308731)把宿主 2.2.8 SDK 传给精确锁定 2.2.7 的角色，CMake 拒绝配置。[联调修正 #155](https://github.com/03PIE-Eve/Loom/pull/155) 使用[角色 SDK 锁](../tools/extension-sdks.json)。以下两项在 [验证提交 a3d5a38073](https://github.com/03PIE-Eve/Loom/commit/a3d5a38073aaba7427a78b2373b5351632452babb0db8611f381a01cd21b8db0) 复跑。[与发行提交的差异](https://github.com/03PIE-Eve/Loom/compare/3c7d30b4e19f0c2378ae169b1646095c59d06e2c20f414a0053aa7139afcc47f...a3d5a38073aaba7427a78b2373b5351632452babb0db8611f381a01cd21b8db0)仅涉及验证脚本、测试、工作流和开发记录。应用、内核、SDK 及打包源码相同。

- [单包和组合管理](https://github.com/03PIE-Eve/Loom/actions/runs/50710708932) 共 19 次 Windows 进程验证，包括安装、更新、禁用旧版、卸载、重装、清理失效引用、语言切换、历史资料迁移和组合管理。管理器 8/8，桌面 249/249，四项设置测试各重复十次，保留六张确认与完成截图。
- [私有源码联装](https://github.com/03PIE-Eve/Loom/actions/runs/50710699429) 四仓 296/296。日志使用 SDK 2.2.0，管理器和桌面使用 SDK 2.2.7，宿主使用 SDK 2.2.8。同轮安装、升级恢复和短冒烟通过。演练使用的工作台 2.2.9 仅供隔离验证。
- [Materials 复验](materials-hot-update.md#在-loom-228-上复验)与[三个插件的独立及混装验证](idle-service-updates.md#主线验收)均通过。[本机 vLLM 和业务联装](ai9-2.2.8-results.md)已完成。[正式长稳](runtime-soak-plan.md)和[设备体验](windows-manual-checks.md)分别跟踪。

## 正式附件

发布后从公开下载地址逐件读回，与验收产物按字节比较。

| 正式文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| [Loom-2.2.8-windows-x64-setup.exe](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.8/Loom-2.2.8-windows-x64-setup.exe) | 14,863,775 | `6e7cc1d86f36897ad04d2919a51f02e1ef26091bf3b0b8d60a3e168e2d380a4f` |
| [Loom-2.2.8-windows-x64-setup.exe.sha256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.8/Loom-2.2.8-windows-x64-setup.exe.sha256) | 100 | `abe25a059063a4efcb945ce07ea9c2da3edfde7d77f2eeacb14c51a065eb7207` |
| [platform-release.json](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.8/platform-release.json) | 271 | `805da47c73fcc6ad2d784baeac254c3fd9e614a1a076fc4f99344209ac35bf30` |
| [Workbench-SDK-2.2.8-windows-x64.zip](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.8/Workbench-SDK-2.2.8-windows-x64.zip) | 9,333,568 | `00c5b8ee5ade81ae495ad42e70cf98dfb32547324bab1571eed00e6eb542d9fe` |
