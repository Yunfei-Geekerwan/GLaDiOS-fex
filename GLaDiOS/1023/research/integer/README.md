<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 GeekerwanLab. See ../../../../LICENSE-MADEIRA.md for the Madeira Converter Exception. -->

# 物理寄存器分配后的整数指令选择

在支持本清单的 GLaDiOS 源码检出中选择 `--research-fex CHECKOUT --variant integer`。应用标记为 `research-integer`。本候选以 [scalar](../scalar/README.md) 为基础。四项新增设置在两种架构上各自独立，均默认关闭。

[series.json](series.json) 固定 13 份增量，SHA-256 为 `22a136495f9f0237310d967f1ea758ba3c72312dd8747847f77e7156e738bf8f`。两种架构共用 [Integer.patch](Integer.patch)，并分别使用 [IntegerEC.patch](IntegerEC.patch) 和 [IntegerWoW.patch](IntegerWoW.patch)。

## 适用范围

| 仅在指定为 1 时请求 | 操作与限制 |
| --- | --- |
| `env.GLADIOS_FEX_NARROW_COMPARE` | 只在相邻比较是常量寄存器最后一次读取、位宽和立即数满足条件时，使用 CMP 或 CMN。保留奇偶、辅助进位等标志需要的计算。 |
| `env.GLADIOS_FEX_MOVZX_SHR` | 已证明两端高位为零时，用低 32 位复制替换零扩展读取及右移后的提取或插入。保留实际移位和标志计算。部分程序只是换成等长指令。 |
| `env.GLADIOS_FEX_SHIFT_ALU` | 在同宽、同目的且中间值只被下一条有效运算使用时，允许加法、与、或、异或使用带移位的操作数。 |
| `env.GLADIOS_FEX_PRODUCT_ALU` | 在同等条件下把相邻整数低位乘积和加法合为 MADD。保留原有减法和需要写标志的路径。 |

建议每次试用一项。关闭的显式值为 0。每次切换完整退出应用后重新启动。程序和原有设置会影响实际收益。即使机器指令变少也可能变慢。要整体撤回，重新选择原有 `scalar` 清单。

## 正确性边界

启用设置仍需通过翻译单元和发射阶段的资格检查。调试、单步、完整自修改代码检查、热改写页、代码映射、磁盘缓存或重定位等情形可能令本次译码放弃这些改写。中间表示仍保留原操作，未通过最终检查时走原有发射路径。

**记录一项未处理的原有差异。** 在本地 Darwin 主机的受控程序中，普通整数读取未完成而触发异常，随后读回的部分已定义算术标志与手工计算不符。原 `scalar`、本候选关闭、相关选项单开以及四项全开分别有 64/240 次出现差异，出现差异的输入相同。未观察到候选新增差异。正常完成路径与异常恢复分别核对。独立的精度修正实验没有混入本清单。关闭这四项不能解决原有的异常差异。
