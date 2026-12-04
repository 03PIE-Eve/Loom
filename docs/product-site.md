# Loom 产品介绍页

产品介绍页位于 `site/`，介绍 Windows 工作台、预装插件和 PluginRuntime SDK。站点使用静态 HTML、CSS 和 JavaScript。文本、下载和锚点导航在脚本关闭时仍可使用，产品动效支持减少动态效果偏好。

## 页面结构与演示素材

首页采用 Loom-Pages 设计稿的版式、品牌图形和动效。工作台导览按工作区、扩展安装、日志和运行能力展开。原设计的桌面与移动端演示图各有一套高亮坐标。更换演示图时需要同步调整两套坐标，否则重播会突出错误控件。

演示区同时提供实拍入口。中文实拍来自 Loom 1.0.0 和 Ela 1.0.1 在 Windows 上的隔离运行。示意画面用于解释操作，实拍用于核对平台实际界面。操作变化时同时核对文案、示意和实拍。

首屏织结脚本负责 SVG 绘制、播放与跳过。柔焦背景引用展示框生成的同一 SVG，使两处共用织带轨迹和播放状态。播放完成或跳过后，背景保留静态标志。滚动演示由页面脚本和 CSS 驱动。两者使用本地资源。支持减少动态效果偏好的浏览器提供静态画面，禁用 JavaScript 时可查看图片、实拍链接和下载入口。

## 本地预览

在仓库根目录启动本地服务器。

```powershell
python -m http.server 8000 --bind 127.0.0.1 --directory site
```

打开 [本地首页](http://127.0.0.1:8000/)。检查首屏播放、跳过和重播，滚动高亮和重播，窄屏图源，减少动态效果，键盘操作及下载入口。结束时按 Ctrl+C。站点资源使用相对路径，以便部署到 GitHub Pages 的项目子路径。

## 部署和更新

1. 确认平台正式 Release 已公开。从 GitHub 返回的公开地址下载并校验完整安装包。
2. 首屏和下载区的按钮都链接到已验证的同一附件。版本说明链接到对应的 Release，工作台文档和 SDK 指南使用各自的正式标签。更新时核对演示素材对应的发行版本。
3. 将站点变更合入 `main`。首次部署时在仓库 **Settings → Pages → Build and deployment** 中选择 **GitHub Actions**。运行 **Actions → Publish Loom product site → Run workflow**，部署提交中的 `site/`。
4. 从 `github-pages` 环境打开实际站点地址，将该地址填入仓库主页。检查资源、两个下载入口、发行说明、源码和 SDK 链接。再次检查两个入口获得同一份正式安装包的 SHA-256。

[Pages 工作流](../.github/workflows/pages.yml) · [GitHub Pages 部署说明](https://docs.github.com/en/pages/getting-started-with-github-pages/using-custom-workflows-with-github-pages)
