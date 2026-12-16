# Loom

Loom 是一套可组合的原生应用运行平台。用 Windows 工作台按需装配界面、命令、服务与运行日志，各工作区保存自己的插件实例和配置。平台使用 C++17，Core 可独立构建。Windows 发行附带 Ela 桌面、Run Logs 和 Workspace Extensions。[架构概览](docs/architecture.md)

本分支面向 [2.0 通用宿主候选](docs/independent-host.md)。源码使用 PluginRuntime 0.5.0 和工作台契约 8。下方下载链接及 AI 安装说明适用于已发布的 1.1.0。

## 安装与使用

1. 下载 [Loom 1.1.0 Windows x64 安装器](https://github.com/03PIE-Eve/Loom/releases/download/v1.1.0/Loom-1.1.0-windows-x64-setup.exe)。校验文件随[正式发行说明](https://github.com/03PIE-Eve/Loom/releases/tag/v1.1.0)提供。
2. 运行安装器，在开始菜单打开 **Loom**。首次启动会创建一个空工作区。也可指定目录，重开工作台时按该目录的配置恢复插件实例。
3. 在扩展视图选择所需的 `.pluginpkg`。可从本地安装，也可从 GitHub 查询可用扩展。简体中文作为可选语言扩展安装。
4. 要在「开始」页使用会话，按[八个 AI 插件的安装说明](docs/ai-1.1.0.md)添加 LLM，确认必需的 UI、Session 和可选的 Compaction。基本问答无需 Agent 或工作区文件夹。

[Windows 安装与更新](docs/windows-installer.md) · [扩展与工作区](docs/extensions.md) · [桌面和语言设置](docs/desktop-settings.md) · [简体中文语言包](https://github.com/03PIE-Eve/Loom-Language-zh-CN/releases)

## 开发插件

Loom 1.1.0 提供 PluginRuntime SDK 0.4.0 和工作台契约 7。旧契约原生包需要重建。业务插件可使用 Native C ABI，或通过 C++ 与 Qt SDK 贡献页面、命令及运行输出。安装与目标工作台匹配的 SDK，再从模板开始构建和打包。

[下载 Windows x64 SDK](https://github.com/03PIE-Eve/Loom/releases/download/sdk-v1.1.0/Workbench-SDK-1.1.0-windows-x64.zip) · [SDK 发行说明](https://github.com/03PIE-Eve/Loom/releases/tag/sdk-v1.1.0) · [Qt SDK 指南](docs/sdk-consumer.md) · [Native C ABI](docs/abi-v1.md)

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
