# UEFI-sheng

[English](README.md) | 中文

> [!CAUTION]
> **分发声明：请勿将本项目及其发布文件发布或转载至酷安，严禁使用任何中国的网盘进行分发。**

小米平板 6S Pro 12.4（`sheng` / SM8550）的 Mu-Silicium UEFI 固件、Sharky Boot Menu 与 ACPI 表。

## 主要功能

- 单槽位多系统 Sharky Boot Menu（支持 Windows 11、HyperOS、Linux、Fastboot）
- UFS 4.0、PCIe0 ECAM、USB-C 与双 DSI 面板初始化
- SM8550 / `sheng` ACPI 表（`SSDT_Sheng`）

作为子模块集成于 [SharkyWoA-sheng](https://github.com/SharkyWoA/SharkyWoA-sheng)。

## 许可证

本项目采用 **GNU Affero General Public License v3.0 或更高版本（`AGPL-3.0-or-later`）** 开源，详见 [LICENSE](LICENSE)。

基于 Mu-Silicium / EDK2（BSD-2-Clause-Patent）。
