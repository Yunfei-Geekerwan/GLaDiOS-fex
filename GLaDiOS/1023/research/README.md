<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 GeekerwanLab. See ../../../LICENSE-MADEIRA.md for the Madeira Converter Exception. -->

# GLaDiOS 1023 转译器研究输入

这些候选供 GLaDiOS 的 Windows 转译器独立审阅。均以 BCD 0.1.1023 的已还原源码为输入，归档 SHA-256 为 `7a91b603eff7871b8a7489ad6649c9c83a8e58c719de99939de9607263fb1f4b`。ARM64EC 和 WoW64 需分别还原到独立目录。原 FEX 工程、GLaDiOS 的模板、标准候选和既有实验清单保持原样。

| 选择 | 功能 | series.json 的 SHA-256 |
| --- | --- | --- |
| [scalar](scalar/README.md) | 跨基本块判断标量结果的高位能否直接清零 | `4bc5ac134dadffa367aea6ee4e9a2a49658d60d45f779041a1d7ef79c4a766a4` |
| [scalar-rip](scalar-rip/README.md) | 在相同标量候选上另加 ARM64EC 相邻读取基址复用 | `1abb4540946f7cd0e2cb1d23e164bce6bab6e29e7c837f2b515ed512c9c87e42` |
| [vector](vector/README.md) | 单独选择四路符号位提取和完整比较掩码复用 | `5a9cf216fc90035a5a1cbe631eaf31dd8a8fb1469d98632aac01930439c9c263` |
| [wow64-absolute](wow64-absolute/README.md) | 仅在 WoW64 复用同一块内邻近的绝对读取地址 | `fc387b79a4415d5020b205266e367ab2a0d25dc303230b83db009657f09f32d0` |
| [scalar-mask](scalar-mask/README.md) | 在标量优化生效时复用低位浮点比较所得掩码 | `6fb84013fa63c60fb30b9da69584d2eb0d4b68ec81199b997ef82ee49139fcad` |
| [integer](integer/README.md) | 分别选择窄比较、窄读取右移、带移位运算和乘加 | `22a136495f9f0237310d967f1ea758ba3c72312dd8747847f77e7156e738bf8f` |

各候选从 scalar 输入独立派生。所有运行时开关默认关闭。请先检查配套应用的 `--help` 列出了目标名称。旧版工具仍可读取原有的标量和 RIP 选择。

## 如何验证

在带有相应清单锁的 GLaDiOS 应用检出中，先按该项目的构建指南准备依赖。将 `RESEARCH_FEX` 设为含有本目录的下游检出根目录，切换至应用检出根目录后执行以下命令。只验证一组时可单独指定对应的 `--variant` 值。

~~~sh
for variant in scalar scalar-rip vector wow64-absolute scalar-mask integer; do
  python3 -B Tools/Build/device.py --fetch-only --offline --research-fex "$RESEARCH_FEX" --variant "$variant"
  python3 -B Tests/Runtime/Translation/check_compiler.py --research-fex "$RESEARCH_FEX" --variant "$variant"
  python3 -B Tests/Runtime/Translation/check.py --research-fex "$RESEARCH_FEX" --variant "$variant" --wow64
done
~~~

第一项检查离线依赖和选定输入。后两项在 Apple 芯片 Mac 上对照原版和候选，分别检查默认配置的解码、生成码及地址映射，以及主机运行、缓存兼容和开启优化后的指令语义。主机核对不能证明设备性能。

每个子目录包含一份独立的 `series.json` 及其中引用的全部文件。应用构建器先按参数核验本份清单及增量摘要，再依照各目标的 `series` 顺序核对变更前后的文件。缺件或摘要不符会停止。两个目标各自的 `darwin` 步骤仅供 Apple 芯片主机测试保留 x18，Windows 模块不用这一步。请勿叠加多份清单或用标准候选的同名文件替代。

研究版各项默认关闭。已有的全局和单游戏设置优先于默认状态。切换前检查已有 `env.GLADIOS_FEX_` 设置，切换后完整重启应用。首次转译和热执行分别比较。要恢复旧实现，改用原标准候选、既有实验输入或模板。

## 单独的共享表回收试验

[块链接页的生命周期](block-links-lifetime/README.md)从两个目标各自的原始 1023 输入出发，使用独立的 `--fex-link-lifetime CHECKOUT`。它不使用上表的增量或运行时开关。清单 SHA-256 为 `9beed3de9e659efcafa42924fae3a44af3fd997575b94d538289ce2da3a910e6`。

## 来源与许可

沿用 GLaDiOS 1023 标准候选清单 `ddba1fbc3fa494ca18cb7cebc5b65e287771d827f1d1805f15901944688b73f6` 的公共增量。各子目录说明列出差异。保留检出根目录的 [FEX 许可](../../../LICENSE)、[Madeira 许可及例外](../../../LICENSE-MADEIRA.md) 和 BCD 原始声明。补丁头的 `legal/LICENSE-EXCEPTION.md` 指 GLaDiOS 应用仓库的同名文件。GLaDiOS 增量使用 GPL-3.0-or-later 和 Madeira Converter Exception。

本目录只供下游审阅。默认依赖的变更仍需维护者完成依赖评审、发布、校验和以及应用锁更新。

新增的两个变体仅在支持其锁定摘要的应用检出中可用。它们在物理寄存器分配后检查实际指令与用途。试用整数候选前，请先阅读[异常恢复的已知差异](integer/README.md#正确性边界)。
