<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (c) 2026 GeekerwanLab. See ../../../../LICENSE-MADEIRA.md for the Madeira Converter Exception. -->

# 关闭共享表时回收块链接页

本目录是 GLaDiOS 对 BCD 0.1.1023 的独立研究输入。使用两个目标各自的原始还原树，保留普通版的 Apple M1 排程和五个单元的分支反馈。没有叠加标准版或其他研究清单。此处不修改 FEX 工程，也不参与上游或组织的依赖发布。

[清单](series.json)锁定两个目标的增量字节及每个文件应用前后的摘要。Windows 模块只用 [BlockLinksLifetime.patch](BlockLinksLifetime.patch)。[Darwin.patch](Darwin.patch) 仅供 Mac 主机检查，对照与候选的 x18 保留规则相同。

## 何时归还

块链接表和节点使用同一份单调分配资源。单个节点的释放不会归还资源页。原先共享表的最终所有者没有显式归还这些页。本试验在最后一次销毁 `GuestToHostMap` 时，先让分配器析构当前表，再归还它独占的所有页。每个线程退出时仍允许其他线程继续持有同一代共享表。

之前清空时被覆盖的表对象仍沿用旧流程。释放的是整份资源，当前表的正常析构会遍历其存活节点。现有键值不拥有其他资源。若将来键或回调开始持有资源，需要重新检查这些被覆盖对象的析构。该改动不会降低当前资源在使用过程中的峰值。

## 使用和回退

选择含这一独立入口的 GLaDiOS 应用版本。请先按其 Mac 构建指南准备原始输入。将 `FEX_CHECKOUT` 指向本次检出根目录，在应用项目运行以下命令。

~~~sh
python3 -B Tests/Runtime/Translation/check_compiler.py --fex-link-lifetime "$FEX_CHECKOUT"
python3 -B Tools/Build/device.py --build links01 --fex-link-lifetime "$FEX_CHECKOUT"
~~~

普通构建省略该参数，另用新构建号即可回退。需要 iv 原始模块时使用 `--template-fex`。此试验没有运行时开关。请勿把这份清单放进 `--research-fex` 的其他变体目录。

## 验证边界

在 Darwin 主机上，保留两个持有者时放下一份引用不会提前释放，空表、填充表和关闭上下文时的目标分配在最终销毁后均已归还。空表关闭约多用 0.86 微秒。32,768 个节点时，递增和随机插入分别约多用 92 和 208 微秒。数字来自隔离的表操作，不能推算真实游戏的关闭频率、帧率或节省的常驻内存。

两种 Windows 目标均已在独立目录复建。没有验证 Windows 的实际释放结果、全局析构一定执行、并发换代、信号处理或真机游戏。运行时若没有销毁共享表，就不会触发这里的逻辑。依赖的 `VirtualFree` 封装没有返回失败信息。

保留 [FEX 许可](../../../../LICENSE)、[Madeira 许可及例外](../../../../LICENSE-MADEIRA.md)和 BCD 原始声明。新增的 GLaDiOS 内容沿用 GPL-3.0-or-later 及 Madeira Converter Exception。增量中的 `legal/LICENSE-EXCEPTION.md` 指应用仓库的同名文件。
