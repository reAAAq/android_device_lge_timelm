# LG V60 ThinQ · MIUI V4

LG V60 ThinQ（`timelm`）的 Android 4.0.4 设备树。使用 CM9.1 的 32 位用户空间和
[现有 ARM64 内核](https://github.com/reAAAq/android_kernel_lge_sm8250/tree/android-4.0.4)，
通过小米 MiCode PatchROM 的 `ics` 分支生成 MIUI V4。

[设备树目录](docs/ARCHITECTURE.md) · [编译与封包](docs/BUILD.md) · [真机验证与已知限制](docs/MIUI-V4.md) · [CM9 历史记录](docs/cm9/README.md)

## 当前版本

- 原版 MIUI 桌面、系统界面、设置、主题和系统服务。官方清单中的 56 个系统 APK 全部装入，保留 13 个底包组件。跳过 5 个可选的数据分区预装应用。
- 默认以 720 × 1640、320 dpi 渲染。高通 DPU 将应用、状态栏和导航栏等比放大到 1080 × 2460。另有 540 和 1080 两档编译配置。
- 通过虚拟机启动和 V60 真机测试。系统处于工程调试阶段，未验证蜂窝通话、短信收发和云服务。请勿使用真实账号。

[GPU 合成、缓冲区与测试方法](docs/GRAPHICS.md) 记录了设备树中的图形接口适配。

## 从哪里改

| 工作 | 入口 |
| --- | --- |
| 设备和产品配置 | [BoardConfig.mk](BoardConfig.mk)、[device.mk](device.mk)、[cm.mk](cm.mk) |
| 固定上游版本、准备源码 | [miui/sources.lock](miui/sources.lock)、[miui/prepare](miui/prepare) |
| CM9 框架合并与编译 | [miui/base/](miui/base)、[miui/make](miui/make) |
| 官方 MIUI 产品和出包钩子 | [miui/patchrom/Makefile](miui/patchrom/Makefile)、[miui/fullota](miui/fullota) |
| V60 镜像和分区安装 | [miui/split-images](miui/split-images)、[tools/](tools)、[recovery/](recovery) |
| 启动、显示与硬件 | [rootdir/](rootdir)、[services/](services)、[hardware/display/](hardware/display)、[gpu/](gpu) |
| 构建检查、真机检查 | [miui/check.py](miui/check.py)、[miui/check_port.py](miui/check_port.py)、[miui/verify/](miui/verify)、[tests/](tests) |
| 旧版升级工具 | [miui/upgrade/](miui/upgrade) |

**刷写提示**　官方 `fullota.zip` 只用作构建产物。V60 必须使用从签名目标文件转换的专用包，
并确认源分区哈希匹配。安装器只更新 `system_a` 和 `boot_a`。设备专用二进制、上游 APK、签名材料和打包产物不入库。
