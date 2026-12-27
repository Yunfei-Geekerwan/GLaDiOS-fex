<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 GeekerwanLab. See ../../LICENSE-MADEIRA.md for the Madeira Converter Exception. -->

# GLaDiOS 1023 Windows 转译器实验输入

此目录只服务于 GeekerwanLab 的 GLaDiOS 1023 源码构建。原 FEX 工程、默认编译和第三方通知保持原样。请在 GLaDiOS 配套分支中检查和运行，不向 FEX-Emu 上游提交这套工程增量。

GLaDiOS 的 `Runtime/Base/apply_source.py` 从校验过的 BCD 0.1.1023 归档分别还原 ARM64EC 与 WoW64。两套运行时包含不同的内存分配、异常处理与地址转换代码，不能将其中一套源树直接用于另一个目标。

[series.json](series.json) 按目标记录补丁顺序、补丁和输入输出文件的 SHA-256。构建器只读取本目录，所有补丁在独立临时树中应用。前缀 `FEX/` 相对于各自的还原目录。主仓库验证清单本身及每个文件的内容。

| 目录 | 作用 |
| --- | --- |
| `common/` | 解码、跳转表、返回标签、标志计算、块链接和失效、页扫描、地址映射与缓存隔离，以及由模块开关控制的指令优化 |
| `arm64ec/` | 64 位 Windows 入口开关、32 位目标寄存器的 LEA、条件复制和 SETcc |
| `wow64/` | 仅适用于非零来宾窗口的 32 位 Windows 入口开关，保留 AFP 和 AVX 限制 |
| `tests/` | 在 Apple 芯片 Mac 上对基线和候选同时应用的 x18 保留规则。两个 Windows DLL 构建均排除此目录 |

在配套的 GeekerwanLab/GLaDiOS 工作树根目录下，将环境变量 `FEX_CHECKOUT` 指向含本目录的检出根目录。先按主仓库的 Mac 指南准备依赖。

```sh
python3 -B Tools/Build/device.py --fetch-only --source-fex "$FEX_CHECKOUT"
python3 -B Tests/Runtime/Translation/check.py --source-fex "$FEX_CHECKOUT" \
  --sanitize --wow64 --windows-bc --windows-compression --pairs 41 --link-rounds 1024
```

两目标可设为 0 的开关有 `env.GLADIOS_FEX_SCALAR`、`env.GLADIOS_FEX_SIMD`、`env.GLADIOS_FEX_BITFIELDS`。ARM64EC 还支持 `env.GLADIOS_FEX_LEA`、`env.GLADIOS_FEX_BRANCH_MOVES` 和 `env.GLADIOS_FEX_SETCC`。按游戏修改设置后重启游戏。

[条件选择](arm64ec/Predication.patch)只考虑向前跳过一条纯寄存器复制的路径。若目标的高半刚被清零，且中间只有一次 32 位比较，使用 W 寄存器选择。若前面刚计算条件布尔值，使用 X 寄存器保留跳过复制时的完整旧值。孤立复制保留原分支。两种路径都保留其他跳入原块的入口。SETcc 只在已知同一基本块内目标全零时省略低字节合并。

[页登记](common/PageEntries.patch)在解码器提交的地址集合将触发扩容时，可以合并已验证的整周期重复后缀。随机顺序的重复引用仍可能累积。[跳转表](common/Targets.patch)按来宾地址查找，[返回标签](common/ReturnLabels.patch)使用 IR 块号。单步、重试、多个前驱和跨页回归在配套的应用项目中运行。

完整回退时用同版 GLaDiOS 省略 `--source-fex` 构建。代码缓存的新进程键与 FXCC 修订字段隔离旧的异常地址映射。新旧磁盘缓存可能同时占用空间。

保持 [上游许可证](../../LICENSE) 和 [Madeira 修改许可及例外](../../LICENSE-MADEIRA.md)。本目录没有安装包、预编译二进制、游戏数据或设备信息。
