<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 GeekerwanLab. See ../../../LICENSE-MADEIRA.md for the Madeira Converter Exception. -->

# GLaDiOS 1023 标准转译器候选输入

这份归档供 GLaDiOS 的 Windows 转译器提案独立审阅。九个文件及 [series.json](series.json) 按原字节取自 GLaDiOS 应用审阅提交 `6290717d578a92a6e47ba9841330c3a92f5a0fa1` 的 `Runtime/Translation/`。清单的 SHA-256 为 `ddba1fbc3fa494ca18cb7cebc5b65e287771d827f1d1805f15901944688b73f6`。

本目录只包含 GLaDiOS 对已锁定 BCD 0.1.1023 源码的专用构建输入。原 FEX 源码、默认编译和[既有实验方案](../README.md)保持原样。本目录不表示组织已批准合入依赖、发布产物或调整主应用默认构建，也不向 FEX 上游提出合并请求。

## 输入和行为

- 对应的 GLaDiOS 应用接入提案以 `--standard-fex CHECKOUT` 明确选取本目录。CHECKOUT 指检出根目录。构建器逐项核验清单、补丁及两套 FEX 还原树的输入和输出摘要。原有 `--source-fex CHECKOUT` 仍读取上一级的实验清单。
- `IRPasses`、`AddressTables`、`Branches`、`ZeroScrub` 和 `Emission` 处理编译、入口、清零检查、取指和内存 JIT 重试的位置记录。原版文件区间查询、磁盘缓存和预编译缓存格式保留。
- `Instructions`、`ARM64EC` 与 `WoW64` 提供按架构和能力检查的指令优化。默认关闭全部六项。ARM64EC 独有 LEA、条件复制和 SETcc。标量优化还要求 AFP 关闭。
- `Darwin` 仅在 Apple 芯片主机测试中为系统保留 x18。两个 Windows 目标均不应用该文件。

## 来源与许可

保留 [FEX 的 MIT 许可](../../../LICENSE)、[Madeira 许可及例外](../../../LICENSE-MADEIRA.md) 和 BCD 归档中的原始声明。补丁头中 `legal/LICENSE-EXCEPTION.md` 指 GLaDiOS 应用项目的同名文件。GLaDiOS 的新增部分使用 GPL-3.0-or-later 及 Madeira Converter Exception。这里没有安装包、预编译模块、第三方专有库、游戏素材或测试设备数据。
