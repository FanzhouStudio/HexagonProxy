# HexagonProxy 0.6.0

- 修复翻页卡顿和按钮反馈。账号操作期间仍可翻页，窗口尺寸不变时，切回页面会保留当前页。
- 节点搜索复用已有卡片并保留输入焦点。刷新和测速立即显示进度，结果在对应卡片更新。
- Codex 和 Antigravity 账号操作显示进行状态。额度结果在原卡片更新，Codex 卡片还显示最后查询时间。只读状态查询超时后可重试。
- 在支持的 Windows 系统上，新增 **设置 → 连接设置 → TCP / BBR2**。启用 BBR2 或恢复 CUBIC 需要管理员权限，会影响使用 Windows Internet TCP 模板的新连接。
- Windows 客户端移除了内嵌 HexagonLinux 工作区，发布包也移除了 QEMU 离线运行组件。

下载 `HexagonProxy.exe` 即可运行。可用 `SHA256SUMS.txt` 校验文件。
