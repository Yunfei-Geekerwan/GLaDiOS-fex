<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 GeekerwanLab. See ../../../../LICENSE-MADEIRA.md for the Madeira Converter Exception. -->

# 复用低位标量比较掩码

在支持本清单的 GLaDiOS 源码检出中选择 `--research-fex CHECKOUT --variant scalar-mask`。应用标记为 `research-scalar-mask`。本候选以 [scalar](../scalar/README.md) 为基础，保留原来的六项设置，只新增一个选项，全部默认关闭。

[series.json](series.json) 固定 13 份增量，SHA-256 为 `6fb84013fa63c60fb30b9da69584d2eb0d4b68ec81199b997ef82ee49139fcad`。两种架构共用 [ScalarMask.patch](ScalarMask.patch)，分别使用 [ScalarMaskEC.patch](ScalarMaskEC.patch) 和 [ScalarMaskWoW.patch](ScalarMaskWoW.patch) 提供目标限制及位号。

## 使用

先在 AFP 关闭的环境验证标量开关已经生效。对照和试验均保留第一行，仅在第二行切换 0 与 1。每次完整退出应用后重新启动。

~~~ini
env.GLADIOS_FEX_SCALAR = 1
env.GLADIOS_FEX_SCALAR_MASK = 1
~~~

单独设置第二行不会启用标量运算。在模块实际生效的设置中，出现允许使用标量掩码只说明满足了启动条件。只有在本块内看到受支持的比较、完整低位掩码及已知为零的高 96 位时，才可能改变最终机器码。

## 适用范围

只接受使用隐含 XMM0 的传统 128 位 BLENDVPS，以及符合要求的 EQ、LT、LE 标量比较。物理寄存器分配前记录来源和使用条件，保留原有中间操作。发射时再次核实两条操作相邻、同一掩码的最后读取、寄存器别名及可直接覆盖的目的。条件满足才用 BIT 或 BIF，省去重复的符号扩展。部分覆盖、跨块重定义、伪掩码及 VEX 形式保留原来的路径。

调试、单步、完整自修改代码检查、热改写页、重定位和持久缓存等情形有独立的回退条件。两架构都保留相应目标限制。生成代码即使命中也未必提速。先比较首次翻译与预热后的耗时，出现问题时只关闭新增项。要完全撤回，请重新选择原有 `scalar` 清单。
