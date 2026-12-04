# Loom 产品介绍页

产品介绍页位于 `site/`，介绍 Windows 工作台、预装插件和 PluginRuntime SDK。站点使用静态 HTML、CSS 和 JavaScript。文本、下载和锚点导航在脚本关闭时仍可使用，产品动效支持减少动态效果偏好。

## 页面结构与演示素材

首页沿用 Loom-Pages 设计稿的版式、品牌和动效。工作台概览、工作区配置、GitHub 扩展安装与运行输出均使用 Loom 1.0.0 和 Ela 1.0.1 在 Windows 上隔离运行的中文截图。配置页实拍隐藏本机路径。窄屏首屏使用软件在较窄窗口运行时的截图，运行输出在页面展示原图的底部区域，并提供完整原图入口。

截图和高亮以同一图像边界定位。替换素材时，按真实控件位置更新高亮坐标和截图尺寸。展示框使用半透明边框和背景模糊形成毛玻璃，截图像素保持清晰。浏览器缺少背景模糊支持时仍可使用渐变边框与截图。

首屏织结脚本负责 SVG 绘制、播放与跳过。柔焦背景引用展示框生成的同一 SVG，使两处共用织带轨迹和播放状态。播放完成或跳过后，背景保留静态标志。滚动演示由页面脚本和 CSS 驱动。两者使用本地资源。支持减少动态效果偏好的浏览器提供静态画面，禁用 JavaScript 时可查看图片、实拍链接和下载入口。

## 本地预览

在仓库根目录启动本地服务器。

```powershell
python -m http.server 8000 --bind 127.0.0.1 --directory site
```

打开 [本地首页](http://127.0.0.1:8000/)。检查首屏播放、跳过和重播，滚动高亮和重播，毛玻璃外框、窄屏图源和原图入口，减少动态效果、键盘操作及下载。结束时按 Ctrl+C。站点资源使用相对路径，以便部署到 GitHub Pages 的项目子路径。

## 部署和更新

1. 确认平台正式 Release 已公开。从 GitHub 返回的公开地址下载并校验完整安装包。
2. 首屏和下载区的按钮都链接到已验证的同一附件。版本说明链接到对应的 Release，工作台文档和 SDK 指南使用各自的正式标签。更新时核对演示素材对应的发行版本。
3. 将站点变更合入 `main`。首次部署时在仓库 **Settings → Pages → Build and deployment** 中选择 **GitHub Actions**。运行 **Actions → Publish Loom product site → Run workflow**，部署提交中的 `site/`。
4. 从 `github-pages` 环境打开实际站点地址，将该地址填入仓库主页。检查资源、两个下载入口、发行说明、源码和 SDK 链接。再次检查两个入口获得同一份正式安装包的 SHA-256。

[Pages 工作流](../.github/workflows/pages.yml) · [GitHub Pages 部署说明](https://docs.github.com/en/pages/getting-started-with-github-pages/using-custom-workflows-with-github-pages)
