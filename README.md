# EngDict v1.0.0 — CASIO fx-CG50 英汉词典 (`.g3a`)

专为 **CASIO fx-CG50**（兼容 fx-CG10 / CG20 Prizm）开发的原生 C Add-in 英汉 / 拼音 / 词组词典。
采用 **Ant Design v5 浅色设计规范** + **2-bit（4 级灰阶）抗锯齿平滑字库** + **LZ4-lite 分块压缩**，国际版和国行版 fx-CG50 均无需刷中文系统即可清晰显示中文、音标与词组。

## 核心特性

- **Ant Design v5 界面与清晰字库**：
  - 统一浅色中性底（`#F5F5F5`）与纯白卡片（`#FFFFFF`），Daybreak Blue 主色（`#1677FF`），Polar Green 拼音/原形标签（`#389E0D`），Golden Purple 词组标签（`#722ED1`），Calendula Gold 收藏星标（`#FAAD14`）。
  - 22px 粗体词头 + 14px 比例英文 + 14×14 微软雅黑抗锯齿中文与 8px 宽格 IPA，彻底告别像素颗粒。
  - 无重复文字的 4× 超采样主菜单图标（为系统自带标题留出底部安全区）。
- **顶部状态栏兼容性修复**：
  - 启动及按键后自动 `DefineStatusAreaFlags(DSA_CLEAR, 0, 0, 0)` + `EnableStatusArea(3)` 并配合 `FrameColor(1, 0xFFFF)` 与 `DIRTY_HEADER` 自愈，防止 fx-CG50 系统在 `SHIFT`/`ALPHA`/待机唤醒时覆盖 `y=0..23` 顶部栏；退出时通过 `SetQuitHandler` 完整恢复系统状态栏与边框。
- **极速输入与局部刷新**：
  - ROM 优先字库查询、4,305 码点表常驻 RAM、64 槽热字模缓存、二级稀疏索引、`O(1)` 块内偏移表与可见页行缓存。
  - 打字即时回显输入框 + `Bdisp_PutDisp_DD_stripe` 局部脏区刷新 + 4 级 RGB565 LUT 抗锯齿混合。
- **词形还原 / 变形检索**：
  - 427 条不规则变形 ROM 表（`went→go`、`better→good`、`children→child`、`mice→mouse` 等）+ 规则词干还原（`-s/-es/-ies/-ves`、`-ed/-ied`、`-ing/-ying`、`-er/-est`、`-ly/-ily`、常见派生词缀），搜索顶部自动显示 `原形` 建议条。
- **自动词组识别与检索**：
  - 内置 1,400 条高频英语词组 / 习语（0 RAM / 0 Flash I/O）；**输入空格自动切至词组模式**（如 `look up`、`in fact`），详情页自动展示 `常见词组`。
- **拼音反查**：
  - 内置 8,701 条 / 外置 50,094 条拼音反查索引（如 `pingguo` → `苹果 → apple`）。

## 按键说明

| 按键 | 搜索页 | 详情页 |
|---|---|---|
| 字母 / 空格 | 直接输入（输入空格自动切至词组模式） | — |
| `F1` | 切换 **英汉 / 拼音** | 上一词 |
| `F2` | 切换 **词组** 模式 | 下一词 |
| `F3` | A–Z 字母跳转 | 收藏 / 取消收藏 |
| `F4` | 我的收藏（MCS 持久化） | 查看该词相关词组 |
| `F5` | 历史记录 | 切换 `EXT` / `CORE` 词库 |
| `F6` | 清空输入 | 返回 |
| `AC` / `DEL` | 清空 / 退格 | 返回（`AC` / `EXIT`） |
| `OPTN` | 切换 `EXT` / `CORE` 词库 | — |

## 安装

将 `ENGDICT.g3a`（`~701 KB`，内置 4,621 核心词，开箱即用）以及可选的 `DICT.DAT`（`4.16 MB`，30,000 词中英双解 + 50,094 条拼音索引）复制到 CASIO fx-CG50 的 USB 磁盘**根目录**即可。

词典数据来源：[skywind3000/ECDICT](https://github.com/skywind3000/ECDICT)（MIT License）。
