# MIUI V4 真机验收

测试基线为 [50f06d7](https://github.com/reAAAq/android_device_lge_timelm/commit/50f06d7)，
使用 LG V60 ThinQ 和 Android 4.0.4。后续的目录整理未改变手机上的系统镜像。
[构建流程](BUILD.md) 包含 Android 底包、MiCode PatchROM 和 V60 分区封包三个阶段。

## 已验证

| 项目 | 结果 |
| --- | --- |
| 构建 | 默认全量 make、API 对比、Dalvik 类加载、MiCode ics 的 make fullota 均通过 |
| 镜像 | 56 个上游 APK 内容一致。检查了 14 个原生组件的动态依赖和 98 个镜像文件。未包含 data 预装 APK |
| 冷启动 | 虚拟机验证系统进程、桌面时钟备份和 miui.shell。真机重启后再次确认 56 个目标包和 13 个底包应用 |
| 分区 | boot_a 与 system_a 回读一致。recovery_a、dtbo_a、vbmeta_a 哈希保持不变 |
| 显示 | 真机逻辑尺寸 720 × 1640。应用区域 720 × 1544 放大到 1080 × 2316，状态栏由 50 放大到 75，导航栏由 96 放大到 144。初始点屏复制一次，后续 DPU 缩放无报错 |
| 应用 | 设置、时钟、便签、计算器、文件管理、音乐、图库、日历、录音机、指南针、拨号和短信均可打开并返回桌面。文件管理单独复测了前台窗口 |

连接工程版 USB ADB 后，在设备树根目录执行以下只读检查。参数为 `adb devices` 列出的目标地址。

```sh
miui/verify/phone "$SERIAL"
```

## 旧版数据库

早期测试镜像使用 CM9 通讯录提供程序。其 625 版数据库缺少 MIUI 的
`contacts.nickname` 列。首次升级时若出现对应的 SQLite 错误，请先核对库版本和记录数。
[空库归档工具](../miui/upgrade/archive-empty-contacts) 只处理两个均为空的 625 版库，
要求提供程序已停止。工具将旧目录原样改名为 `databases.cm9-625`，下次启动由 MIUI 建库。
这次测试的两份新库均为 639 版，SQLite 快速一致性检查通过。未验证有联系人数据时的迁移。

## 测试范围

应用检查仅覆盖启动、前台窗口和返回主页。未拨号、发短信或登录账号，也未验证在线商店、云同步、旧版 Google 服务和手机系统更新。
机型配置仍包含 `ro.radio.noril=true`。不要用上游更新程序刷写其他机型的固件。
540 和 1080 两个额外档位做了主机像素映射测试，本版真机使用 720 档。
