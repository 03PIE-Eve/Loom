# Loom 默认发行图稿

`loom/` 保存 Loom 品牌包 1.0 的黑白母版和已导出的图片，维护者为 03pie。默认发行构建使用本目录的资源。

- `Loom-Mark-Black.svg` · SHA-256 `b8754912c137cf25a59ac3551bc6921886a7875a88f95853ab7e7a269576b202`
- `Loom-Mark-White.svg` · SHA-256 `5fc178d7fc166cde57c7b30d3da89fc061d7845c1a7d8cf21a648870af5a0c3a`

更新默认母版后，在安装了 Pillow 和 resvg-py 的 Python 环境中执行 `python tools/export_loom_art.py`，重新生成工作台、Windows 任务栏和安装向导资源。用 `python tools/check_app_icons.py build/ela-msvc-release/bin/workbench.exe` 逐帧验证 PE 图标。[本机定制](../../../docs/desktop-settings.md#工作台品牌)

发行方可在 CMake 配置时指定 `-DPLUGIN_RUNTIME_BRAND_DIR=<目录>`。以默认目录为模板准备 `brand.json`、安装图标 `app.ico`、工作台图标 `app-icon.png`、明暗图稿 `mark-light.png` 和 `mark-dark.png`，以及安装向导图片 `welcome.png` 和 `welcome-dark.png`。`brand.json` 的 `name` 和 `publisher` 分别用于产品和发行者显示，`studio` 用于关于页，`installerName` 可指定下载文件名的 ASCII 前缀。安装后的运行时品牌资料放在 `system/branding/`。[发行品牌与运行身份](../../../docs/adr/0001-distribution-and-release.md)
