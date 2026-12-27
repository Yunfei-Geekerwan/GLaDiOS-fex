<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 GeekerwanLab. See ../../../../LICENSE-MADEIRA.md for the Madeira Converter Exception. -->

# 128 位向量掩码候选

在带有本清单锁的 GLaDiOS 应用检出中显式选择 `--research-fex CHECKOUT --variant vector`。应用标记为 `research-vector`，八项开关默认关闭。这一版基于 [scalar](../scalar/README.md)，未加入 RIP 相对加载或 WoW64 绝对地址复用。

[series.json](series.json) 单独锁定 13 份增量，清单 SHA-256 为 `5a9cf216fc90035a5a1cbe631eaf31dd8a8fb1469d98632aac01930439c9c263`。两种目标共用 [Vector.patch](Vector.patch)，并分别应用 [VectorEC.patch](VectorEC.patch) 和 [VectorWoW.patch](VectorWoW.patch)。初始化仍由各自的 Windows 模块检查。

| 独立设置 | 作用 |
| --- | --- |
| `env.GLADIOS_FEX_MOVMSKPS = 1` | 对 128 位 MOVMSKPS 提取四个符号，按 1、2、4、8 的权重求和。比较结果已逐元素全零或全一时可直接加权。原有命名常量、线程帧大小及先前字段偏移保持不变。 |
| `env.GLADIOS_FEX_BLEND_MASK = 1` | 对完整比较产生的掩码，省略 BLENDV 选择前的符号扩展。比较元素必须至少与选择元素一样宽。未知来源保留原指令。 |

两项均可用于 64 位及 32 位客体，各自独立于原有标量及 SIMD 开关。只改写合格的 128 位路径。256 位 VMOVMSKPD 沿用原算法。完整自修改代码检查、热页、调试、单步和需要可重定位常量的路径等不使用新增改写。显式开启不保证命中，某些程序会增加转译开销。请分别比较首次编译和实际运行，修改后完整重启 GLaDiOS。

共用的[验证、回退及许可](../README.md)适用于本目录。
