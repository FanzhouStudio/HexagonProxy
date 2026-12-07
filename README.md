<p align="center"><img src="assets/app_icon.png" width="96" alt="HexagonProxy"></p>
<h1 align="center">HexagonProxy</h1>
<p align="center">六角恐龙，守护每一次连接 · Windows C++ / Qt Widgets 客户端</p>
<p align="center"><a href="https://hexagon.fanzhoustudio.com/">官方网站</a> · <a href="https://github.com/FanzhouStudio/HexagonProxy/releases/latest">最新版本</a> · <a href="https://github.com/FanzhouStudio/HexagonProxy/issues">问题反馈</a></p>

HexagonProxy 集成 Mihomo 代理、订阅、节点、应用分流、备用节点切换、PowerShell / CMD 终端、Codex / Antigravity 账号管理。

## 下载

便携版适用于 Windows 10/11 x64，下载后直接运行 `HexagonProxy.exe`。

- **GitHub** 提供最新便携版、版本说明和 SHA-256 校验文件。[下载便携版](https://github.com/FanzhouStudio/HexagonProxy/releases/latest/download/HexagonProxy.exe) · [下载 SHA256SUMS.txt](https://github.com/FanzhouStudio/HexagonProxy/releases/latest/download/SHA256SUMS.txt)
- **官网**提供百度网盘分享链接和提取码。Microsoft Store 版公开后，商店安装入口也会在此显示。[官网下载区](https://hexagon.fanzhoustudio.com/#download)

## 使用

便携版内置官方 Mihomo 兼容版。新用户导入配置后点击「一键连接」，客户端会在本地校验并安装内置内核。也可从 **设置 → 内核与启动 → 加载内置内核** 手动安装。已有内核的用户可继续使用当前内核。

1. 在订阅页导入 Mihomo YAML、订阅 URL 或分享链接。
2. 在订阅页直接切换配置。连接中切换或刷新当前订阅时，卡片会显示下载、校验、应用进度和失败后的恢复结果。每个在线订阅也会显示上次成功更新和下次计划更新时间。点击「自动更新」设置间隔分钟数，填 0 关闭。连接后可在节点页选线路、测速和标记备用节点。
3. 在设置中启用系统代理或 TUN；TUN 需要管理员权限。
4. 打开侧栏的「工具」，在左上方选择 **Codex** 或 **Antigravity**，即可管理对应的账号、登录和额度。
5. 在支持的 Windows 系统上，可通过 **设置 → 连接设置 → TCP / BBR2** 启用 BBR2 或恢复 CUBIC。修改需要管理员权限，并会影响使用 Windows Internet TCP 模板的新连接。

原生分享链接解析支持 SS、VMess、VLESS、Trojan、Hysteria2；其他协议和复杂传输配置请使用完整 Mihomo YAML，避免转换丢失字段。代理协议由独立的 Mihomo 内核实现。

主要页面采用分页：总览分为连接与流量、运行记录；设置分为界面、内核、连接、窗口；Antigravity 分为账号、模型额度、网络连接。列表提供上一页/下一页，窗口按屏幕工作区尺寸启动，避免遮挡任务栏。

要升级，在 **设置 → 内核与启动** 点击「检查并下载最新内核」。已连接时通过当前代理下载，校验成功后在下次启动内核时生效，也可点击「重启并应用更新」。未连接时直接安装经过校验的更新。若需回退，可在断开连接后点击「恢复内置内核」并确认。导入在线订阅和连接远端节点仍需要相应的网络访问。

## 数据兼容

新版设置和账号索引默认保存在 `%APPDATA%/FanzhouStudio/HexagonProxy`。首次启动从 `%APPDATA%/Godot/app_userdata/HexagonProxy` 导入设置、订阅、分流、命令预设和账号索引，原文件保留。

旧账号快照、Antigravity 共享项目与登录目录继续引用原位置，不通过复制整个账号目录切号。不要删除旧目录中仍被引用的数据。移除账号只移除列表入口，不删除项目和登录备份。

运行新旧客户端时，代理端口不能同时占用；新版会显示具体冲突原因。

## 界面

提供暖灰、浅色渐变和深色渐变主题，六角恐龙始终使用固定粉色。字号滑条范围 100%～200%，首次默认 150%。窗口无系统标题栏，支持顶部拖动、双击最大化、边缘缩放和托盘驻留。鼠标悬浮只重绘按钮，不重建页面。

在窗口设置中勾选「显示六角恐龙桌面宠物」，小六角会在底边面朝你迈步，沿左右两侧侧身攀爬，到顶边时坐上秋千，两只前爪各握一根绳子，沿着屏幕上方轻轻摆过去。它也会自己玩球、打盹。把它拖到另一块屏幕后松手，它会贴到那块屏幕最近的边。单击可陪玩、叫醒或给饿了的小六角喂食。右键菜单可以主动喂食、哄睡或关闭语音。说话时会显示文字气泡，有可用的 Windows 中文语音时也会朗读。

## 从源码构建

Windows 客户端使用 **C++20 / Qt Widgets**，源码位于 `native/`。旧版 Godot 客户端的源码可从 Git 历史获取。

需要 Windows 10/11 x64、Visual Studio C++ 构建工具（含 Windows SDK、CMake、Ninja）、Node.js 24 和 PowerShell 7。构建脚本准备 Qt、yaml-cpp 和固定版本的官方 Mihomo 兼容版。内核压缩包首次下载后会按 SHA-256 校验，后续构建复用本地缓存；也可先运行 `./tools/prepare_bundled_core.ps1` 单独准备内核。

```powershell
node tools/setup_native_toolchain.mjs
./tools/build_native.ps1
```

开发运行时设置 `HEXAGON_RESOURCE_DIR` 为仓库绝对路径，然后运行 `build/native/HexagonProxy.exe`。可以通过 `HEXAGON_DATA_DIR` 和 `HEXAGON_LEGACY_DIR` 指定隔离测试目录。

构建便携包：

```powershell
./tools/build_windows_release.ps1
```

输出 `dist/HexagonProxy.exe` 和 `dist/SHA256SUMS.txt`。旧包若正在运行，构建脚本将它保留为 build 内的 `.running` 文件后放入新包，不结束用户进程。

Microsoft Store 版复用上一步部署的原生客户端和资源。在 PowerShell 7 中运行：

```powershell
./tools/package_store.ps1
```

将生成的 x64 `.msix` 上传到合作伙伴中心 **HexagonProxy → 开始提交 → 程序包**。发布者为「泛舟工作室」，包系列名称为 `2CD9E933.HexagonProxy_z52p93xgsndjp`。商店在认证通过后签名并分发。[微软程序包上传说明](https://learn.microsoft.com/zh-cn/windows/apps/publish/publish-your-app/msix/upload-app-packages)

## 验证

默认构建运行原生客户端和桌宠的 QtTest。要运行 Mihomo 集成测试，设置 `HEXAGON_LIVE_CORE=1` 后运行 `hexagon_native_tests.exe`。可通过 `HEXAGON_TEST_CORE` 指定用于验证旧版内核迁移的可执行文件。测试使用临时目录。

## 许可

原创源码采用 [AGPL-3.0-only](LICENSE)，商业授权见 [COMMERCIAL-LICENSE.md](COMMERCIAL-LICENSE.md)。Qt 动态库、yaml-cpp、Mihomo 和其他第三方组件各自保留上游许可，见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) 与 [Qt 构建说明](third_party/qt/UPSTREAM.md)。

QQ 群 1102815471
