<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 GeekerwanLab. See ../../../../LICENSE-MADEIRA.md for the Madeira Converter Exception. -->

# 跨基本块标量运算候选

在配套 GLaDiOS 应用构建器中选择 `--research-fex CHECKOUT --variant scalar`。本目录的 [series.json](series.json) 单独锁定 10 份增量。清单 SHA-256 为 `4bc5ac134dadffa367aea6ee4e9a2a49658d60d45f779041a1d7ef79c4a766a4`。[验证、回退及许可](../README.md)适用于两种研究构建。

相对标准候选，[Instructions.patch](Instructions.patch) 去掉旧的同块标量判断，保留 SIMD 和位域处理。[ScalarLanes.patch](ScalarLanes.patch) 使用已保留的节点对齐空间记录 XMM 高 96 位和高 64 位是否全零。其余八份增量与标准候选逐字节一致。Windows 模块继续使用原版磁盘缓存、文件查询和失效路径。

`env.GLADIOS_FEX_SCALAR = 1` 显式请求开启。已有设置会沿用。仅在 AFP 关闭且满足原有主机条件时生效。汇合点要求所有前驱共同证明待保留位为零。外部入口和未处理的回边按未知处理。选定标量运算仍保留计算顺序、操作数、精度、状态标志和指令位置，只在高位已确定时省去结果合并。首次转译可能增加工作量。

应用标记为 `research-scalar`，六项优化均默认关闭。该版本没有额外的 RIP 寻址开关。
