<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 GeekerwanLab. See ../../../../LICENSE-MADEIRA.md for the Madeira Converter Exception. -->

# WoW64 绝对地址读取候选

在带有本清单锁的 GLaDiOS 应用检出中显式选择 `--research-fex CHECKOUT --variant wow64-absolute`。应用标记为 `research-wow64-absolute`，七项开关默认关闭。以 [scalar](../scalar/README.md) 为基础，ARM64EC 的整套构建步骤和输入输出摘要保持不变，新增设置只用于 32 位客体。

[series.json](series.json) 单独锁定 11 份增量，清单 SHA-256 为 `fc387b79a4415d5020b205266e367ab2a0d25dc303230b83db009657f09f32d0`。新增逻辑见 [AbsoluteWoW.patch](AbsoluteWoW.patch) 及 [WoW64.patch](WoW64.patch)。

用 `env.GLADIOS_FEX_WOW64_ABSOLUTE_LOADS = 1` 请求复用同一基本块内相邻的绝对读取地址。只复用地址计算，每次访问仍按原先的内存顺序读取数据。要求非零客体窗口、32 位地址宽度、普通读取、至多相距 16 条客体指令且地址差在正负 4095 字节内。分段、索引、可修补地址、特殊加载及不满足编译条件的路径沿用原有实现。

**部分负载会变慢。** 同一程序的单场与多场回放可以呈现相反的速度变化。应分别测量首次转译和运行时间。此版本未加入新的向量掩码开关。恢复默认设置后完整重启 GLaDiOS。

共用的[验证、回退及许可](../README.md)适用于本目录。
