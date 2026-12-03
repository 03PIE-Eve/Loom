# 桌面布局扩展模板

使用与 PluginRuntime 安装版匹配的 Qt、MSVC、CRT 和构建配置，将 SDK 安装前缀传给 CMake 的 `CMAKE_PREFIX_PATH`，运行 `cmake --build build --target external_desktop_package`。在插件管理中安装 `build/external_desktop.pluginpkg`，为当前工作区创建一个布局扩展实例。当前桌面需要提供 `LayoutServiceV1`。

`Workshop` 创建顶层窗口、工具栏、命令和布局。桌面 SDK 将平台工作区放入空布局，业务实例的页面、输出、通知和配置仍使用当前工作区的同一套服务。桌面导航可以通过 `LayoutServiceV1::invoke` 访问扩展、设置、输出、命令和通知。

布局扩展在应用线程通过本次激活的 Context 调用 `attach`。交付的窗口须保持隐藏、没有父对象并关闭 `WA_DeleteOnClose`。接收布局的桌面负责显示和销毁该窗口。
