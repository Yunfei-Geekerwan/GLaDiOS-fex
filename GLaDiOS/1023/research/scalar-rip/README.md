<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 GeekerwanLab. See ../../../../LICENSE-MADEIRA.md for the Madeira Converter Exception. -->

# 跨基本块标量运算和相邻读取基址复用候选

在配套 GLaDiOS 应用构建器中选择 `--research-fex CHECKOUT --variant scalar-rip`。本目录的 [series.json](series.json) 单独锁定 11 份增量。清单 SHA-256 为 `1abb4540946f7cd0e2cb1d23e164bce6bab6e29e7c837f2b515ed512c9c87e42`。[验证、回退及许可](../README.md)适用于两种研究构建。

本目录完整包含[标量候选](../scalar/README.md)的标量实现。相对该候选，仅 [ARM64EC.patch](ARM64EC.patch) 新增独立能力位及启用条件，另加 [RIPLoads.patch](RIPLoads.patch) 供 64 位模块复用基址。其余九份增量、WoW64 的整个输入输出清单、两种架构的主机附加步骤均保持一致。

`env.GLADIOS_FEX_RIP_LOADS = 1` 单独请求开启地址复用。满足条件时，同一基本块中距首次建立基址不超过 16 条来宾指令的浮点和向量读取可以共用基址。每次读取仍以原宽度、顺序和故障位置执行。内存中的值可以在读取之间改变。遇到分段、地址长度覆盖、可修补位移、重定位、向量 TSO、调试或完整自修改检查时保留原路径。

应用标记为 `research-scalar-rip`，七项优化均默认关闭。原标量设置仍会沿用，寻址优化和 LEA、标量优化分别控制。寄存器压力和代码布局可能导致回退，建议在相同标量配置下单独切换本项验证。
