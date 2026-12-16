# Loom 产品介绍页

产品站点位于 `site/`。首页使用静态 HTML、CSS 和 JavaScript。顶部「下载」定位到同一页的 `#get`，发布时在下载区提供 Windows 安装器、版本说明、SHA-256 校验文件和工作台安装指南。SDK 的下载链接位于[仓库首页](../README.md)。

## 页面结构与演示素材

首页通过 `wl-story-workbench-index.html` 展示 v83 工作台原型。场景中的项目资料、任务进度、临时插件和验收结果都是演示内容。默认插件及独立宿主的验收范围见[通用宿主说明](independent-host.md)。旧版的工作台截图和独立演示页不作为当前安装与验收记录。

## 本地预览

在仓库根目录启动本地服务器。

```powershell
python -m http.server 8000 --bind 127.0.0.1 --directory site
```

打开[本地首页](http://127.0.0.1:8000/)。检查首屏、场景滚动、窄屏布局、减少动态效果、键盘导航和下载。关闭脚本后下载链接也应可用。结束时按 Ctrl+C。站点资源使用相对路径，以便部署到 GitHub Pages 的项目子路径。

## 部署和更新

1. 确认平台正式 Release 已公开。按公开地址下载完整安装器，对照发行附件和清单校验 SHA-256。
2. 核对首页的版本号、安装器、版本说明及校验文件。核对 Windows 安装指南与 README 中的安装器和 SDK 标签。
3. 将站点变更合入 `main`。首次部署时在仓库 **Settings → Pages → Build and deployment** 中选择 **GitHub Actions**。运行 **Actions → Publish Loom product site → Run workflow**，部署该提交中的 `site/`。
4. 从 `github-pages` 环境打开实际站点地址，检查资源和下载区。确认公开首页的安装器地址与已验证的发行附件一致。

[Pages 工作流](../.github/workflows/pages.yml) · [GitHub Pages 部署说明](https://docs.github.com/en/pages/getting-started-with-github-pages/using-custom-workflows-with-github-pages)
