# ADR-0001 发行身份与正式发布

## 背景

Loom 是工作台的产品品牌。不同发行方需要独立维护安装、登录和更新渠道。工作区格式、插件协议和 SDK 由 PluginRuntime 维护，版本独立演进。

## 决定

- 发行 UUID、Windows AppId、本地数据目录和公开 OAuth Client ID 由发行配置指定。安装、卸载、设置和凭据按该配置定位。产品显示名称、发布者和图稿由品牌配置提供。贴牌构建改用对应配置。
- `03PIE-Eve/Loom` 发布平台安装器和 Workbench SDK。平台发行清单固定 GitHub 仓库地址与数字 ID。三个预装原生插件和简体中文语言包使用各自独立仓库。装配前核对来源、插件身份和 Workbench 契约。发布锁记录每个预装角色的附件名称、版本及 SHA-256。
- 安装器按发行清单识别，清单记录产品 UUID、平台、版本、附件大小和 SHA-256。发布器校验候选报告与当前远端基线，安装时复核下载文件与已记录的安装身份。文件名用于展示和查找公开制品。
- 新发行 `1.0.0` 使用全新安装验收和独立构建的 `1.0.1` 托管升级演练。不同发行的旧安装器无法检验新 UUID 的安装记录、持久化和更新交接，故去掉旧版装卸路径。报告 v3 在 `installationMode` 中记录 `first-install`，`previousInstaller` 为 `null`，`managedUpgradeRehearsal` 为 `passed`。同发行后续版本选择新仓中同一 UUID 的上一正式版。报告改用 `managed-upgrade` 并记录上一安装器的标签、大小和摘要，`managedUpgradeRehearsal` 为 `null`。远端基线检查失败时暂停发布。
- Loom `1.0.0` 的公开 SDK 为 `PluginRuntime 0.3.0`，私有 Workbench 契约为 `6`，与同批 SDK 构建的默认插件配套。共享 C++ ABI 要求完整 MSVC 版本、Qt、架构、构建配置与动态 CRT 一致。

## 影响

每次发行需要先生成并验证 SDK，再生成默认插件和安装器。不可变发布公开前要核对候选和附件。改动显示图稿可以复用现有发行身份，创建独立发行需分配新的安装和更新来源。升级、恢复和发布验收按同一发行身份执行。[构建与发布](../development.md#github-发布顺序) · [候选验收](../windows-installer.md#正式候选验收)
