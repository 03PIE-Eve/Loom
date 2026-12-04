# Loom 产品介绍页

产品介绍页位于 `site/`，介绍 Windows 工作台、预装插件和 PluginRuntime SDK。站点使用静态 HTML、CSS 和 JavaScript。文本、下载和锚点导航在脚本关闭时仍可使用，产品动效支持减少动态效果偏好。

## 页面结构与演示素材

首屏优先展示 Loom 的实际工作台，页面沿工作区、扩展管理和运行输出展开，再介绍平台架构与 SDK。设计包提供布局、色彩和品牌方向。本版中文截图来自 Loom 1.0.0 与 Ela 1.0.1 在 Windows 上的隔离运行。页面文字、按钮名称及工作区和用户级安装的边界以运行版本为准。保留截图中的正常操作状态，避免收录个人账号、本机目录和生产数据。

工作台导览采用静态内容渐进增强。浏览器支持脚本时，可以用标签页查看同一块区域的三个画面。脚本关闭时，三段内容按顺序显示。首屏使用实拍图方便访客直接查看界面。工作台或预装扩展的操作变化后，需要重新采集相应截图并核对说明。

## 本地预览

在仓库根目录启动本地服务器。

```powershell
python -m http.server 8000 --bind 127.0.0.1 --directory site
```

打开 [本地首页](http://127.0.0.1:8000/)。检查窄屏、键盘操作、语言、下载入口和相对资源链接。结束时按 Ctrl+C。站点资源使用相对路径，以便部署到 GitHub Pages 的项目子路径。

## 部署和更新

1. 确认平台正式 Release 已公开。从 GitHub 返回的公开地址下载并校验完整安装包。
2. 首屏和下载区的按钮都链接到已验证的同一附件。版本说明链接到对应的 Release，源码和 SDK 指南链接到正式标签。更新使用当前发行的演示素材。
3. 将站点变更合入 `main`。首次部署时在仓库 **Settings → Pages → Build and deployment** 中选择 **GitHub Actions**。运行 **Actions → Publish Loom product site → Run workflow**，部署提交中的 `site/`。
4. 从 `github-pages` 环境打开实际站点地址，将该地址填入仓库主页。检查资源、两个下载入口、发行说明、源码和 SDK 链接。再次检查两个入口获得同一份正式安装包的 SHA-256。

[Pages 工作流](../.github/workflows/pages.yml) · [GitHub Pages 部署说明](https://docs.github.com/en/pages/getting-started-with-github-pages/using-custom-workflows-with-github-pages)
