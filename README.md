# Loom

[项目总计划（P0–P3）](docs/roadmap.md) · [当前专项与排期](docs/roadmap.md#后续专项) · [Swarm 研究](docs/swarm-implementation.md) · [开发进度与验收](#开发进度与验收)

Loom 是一套可组合的原生应用运行平台。用 Windows 工作台按需装配界面、命令、服务与运行日志，各工作区保存自己的插件实例和配置。平台使用 C++17，Core 可独立构建。Windows 发行附带 Ela 桌面、Run Logs 和 Workspace Extensions。[架构概览](docs/architecture.md)

[Loom 2.2.11](docs/workbench-2.2.11-release.md) 可独立运行。Windows 安装器包含 Ela 桌面 2.2.11、工作区扩展管理器 2.2.3 和运行日志 2.2.0，工作台契约保持 9。旧版在线更新若提示 `12002`，请按[手动升级步骤](docs/windows-installer.md#从-2210-升级)下载安装器。

可单独安装 [Materials 0.6.1](https://github.com/03PIE-Eve/Loom-AI-Tool-Materials/releases/tag/v0.6.1)、[Tool Files 0.10.2](https://github.com/03PIE-Eve/Loom-AI-Tool-Files/releases/tag/v0.10.2)、[Compaction 0.6.2](https://github.com/03PIE-Eve/Loom-AI-Compaction/releases/tag/v0.6.2) 和 [Observability 0.2.2](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.2)。四项均已在 Loom 2.2.10 [用连续两代正式包验证空闲换版](docs/plugin-update-plan.md#2210-四包回归)。从已加载的更早版本首次迁移时，按管理器提示退出并重开一次。

开始页用应用图标展示已安装的扩展。拖到边缘时相邻图标平移腾位，拖到中心可以组合。文件夹浮在网格上。打开详情可查看配套、下载或选择卸载范围。[插件管理指南](docs/plugin-management.md#用户入口) · [GitHub 登录](docs/extensions.md#github-登录)

开始页采用 [v83 概览与会话](docs/start-page-v83-conversation.md)。[Loom AI UI 0.14.6](https://github.com/03PIE-Eve/Loom-AI-UI/releases/tag/v0.14.6) 可展开查看本轮动作和结果。[Session 0.14.2](https://github.com/03PIE-Eve/Loom-AI-Session/releases/tag/v0.14.2) 修复了 Windows 长目录下首次写入失败和卸载漏清历史的问题。先保存未发送的草稿，更新已加载的会话或 UI 插件后退出并重开工作台。[安装步骤](docs/ai-plugin-installation.md#在工作台-2211-安装) · [更新与卸载复验](docs/ai-session-0.14.2-release.md)

## 安装与使用

**升级前请确认扩展兼容性。** 契约 9 下可按需安装[通用服务集 0.2.2](https://github.com/03PIE-Eve/Loom-Platform/releases/tag/v0.2.2)。[八个 AI 插件及可选能力桥](docs/ai-2.2-release.md)已发布契约 9 版本，[本机模型与业务复验](docs/ai9-2.2.8-results.md)在 2.2.8 上完成。若仍依赖契约 8 的原生包，请保留 [Loom 2.1.0](https://github.com/03PIE-Eve/Loom/releases/tag/v2.1.0)。[升级与回退指南](docs/windows-installer.md#从-228-升级)

1. 下载 [Loom 2.2.11 Windows x64 安装器](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.11/Loom-2.2.11-windows-x64-setup.exe)。安装器未做 Authenticode 签名，安装前请核对 [SHA-256](https://github.com/03PIE-Eve/Loom/releases/download/v2.2.11/Loom-2.2.11-windows-x64-setup.exe.sha256)。[发行说明](https://github.com/03PIE-Eve/Loom/releases/tag/v2.2.11)
2. 运行安装器，在开始菜单打开 **Loom**。首次启动会创建一个空工作区。也可指定目录，重开工作台时按该目录的配置恢复插件实例。
3. 在开始页的 **未安装** 中打开扩展详情，核对来源与版本后再下载。也可用加号导入本地 `.pluginpkg`。[简体中文 1.0.6](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases/tag/v1.0.6) 单独安装，启用后从托盘退出并重开。
4. 关闭窗口后，工作区和独立后台任务继续运行。在托盘选择 **Open desktop** 恢复桌面，选择 **Quit** 退出宿主。

[Windows 安装与更新](docs/windows-installer.md) · [扩展与工作区](docs/extensions.md) · [桌面和语言设置](docs/desktop-settings.md) · [简体中文语言包](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases)

## 开发插件

[Workbench SDK 2.2.12](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.12) 包含 **PluginRuntime SDK 1.0.0**，面向工作台契约 9。本版更新开发包，Windows 工作台保留 2.2.11。可从[独立 Core 示例](docs/sdk-consumer.md#先运行不依赖-qt-的组合示例)开始。从契约 8 迁移的原生插件须用配套 SDK 重建。详见[制品校验值和补测范围](docs/runtime-release-review.md#正式-sdk-制品)。

**仍使用 Loom 2.1.0 的开发者**请下载 Workbench SDK 2.1.0，保持 PluginRuntime SDK 0.5.0 和工作台契约 8。业务插件可使用 Native C ABI，或通过 C++ 与 Qt SDK 贡献页面、命令及运行输出。安装与目标工作台匹配的 SDK，再从模板开始构建和打包。

调用通用服务的插件还需引入开发契约。Loom 2.2 系列配套 [Platform Contracts 1.2.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.2.0)，Loom 2.1.0 配套 [1.1.0](https://github.com/03PIE-Eve/Loom-Platform-Contracts/releases/tag/v1.1.0)。

[下载 2.2.12 SDK](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.2.12/Workbench-SDK-2.2.12-windows-x64.zip) · [2.2.11 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.11) · [2.2.10 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.10) · [2.2.9 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.9) · [2.2.8 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.8) · [2.2.7 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.7) · [2.2.6 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.6) · [2.2.5 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.5) · [2.2.4 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.4) · [2.2.3 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.3) · [2.2.2 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.2) · [2.2.1 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.1) · [2.2.0 SDK](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.2.0) · [下载 2.1.0 SDK](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v2.1.0/Workbench-SDK-2.1.0-windows-x64.zip) · [2.1.0 SDK 发行说明](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v2.1.0) · [Qt SDK 指南](docs/sdk-consumer.md) · [Native C ABI](docs/abi-v1.md)

## 开发进度与验收

| 想了解的内容 | 阅读入口 |
| --- | --- |
| 哪些插件可以热更新，发行版验证了什么 | [三项插件热更新](docs/idle-service-updates.md) · [资料工具热更新](docs/materials-hot-update.md) · [2.2.11 发行验收](docs/workbench-2.2.11-release.md) · [宿主能力和验收](docs/independent-host.md) · [MK 专项进度](docs/mk-implementation.md) |
| 如何选择和验证五项通用服务 | [版本与安装顺序](docs/extensions.md#安装与工作区) · [0.2.2 换版](docs/plugin-update-plan.md#229-两代正式包复验) · [0.2.0 逐项验收](docs/platform-0.2-release.md) |
| 谁负责开始页、会话、模型调用和工具授权 | [八个 AI 插件的边界](docs/ai-architecture.md) · [开始页交互](docs/ai07-start-page-ui.md) |
| 如何选择 AI 插件，验收了哪些组合 | [契约 9 逐包记录](docs/ai-2.2-release.md) · [契约 8 实测与制品](docs/ai-p2-acceptance.md) · [能力桥设计](docs/ai-platform-bridge.md) · [模型与组合验收](docs/ai-acceptance.md) · [配套安装](docs/ai-plugin-installation.md) |

## 构建与参与

使用 CMake 3.21 或更高版本、Ninja 和支持 C++17 的 GCC，在仓库根目录构建可移植 Core。

```sh
cmake --preset core-gcc-debug
cmake --build --preset core-gcc-debug
ctest --preset core-gcc-debug
```

Windows x64 工作台与 SDK 使用 Visual Studio 2022 C++ 和 Qt 5.15.2，构建说明包含安装包和插件装配步骤。[开发环境和构建](docs/development.md) · [测试矩阵](docs/testing.md)

Loom 从 `main` 维护。欢迎通过 GitHub Issues 提交可复现的问题和建议。[贡献方式](CONTRIBUTING.md) · [问题反馈](https://github.com/03PIE-Eve/Loom/issues) · [版本记录](CHANGELOG.md)

## 许可

第一方代码和项目文档采用 MIT 许可证。图稿的来源见品牌素材说明，随源码或安装包分发的第三方组件适用各自的许可。[MIT 许可证](LICENSE) · [第三方声明](THIRD_PARTY_NOTICES.md) · [品牌资料](app/shell/resources/README.md)
