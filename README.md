# EngDict — CASIO fx-CG50 英汉词典 (`.g3a`)

专为 **CASIO fx-CG50**（兼容 fx-CG10 / CG20 Prizm）开发的原生 C Add-in 英汉词典，内置 **12×12 中文点阵字库 + IPA 音标字库**，**无需刷中文系统，国际版和国行版 fx-CG50 均可清晰显示中文释义与音标**。

## 功能特性

- **开箱即用**：`ENGDICT.g3a` 内置 **4,621 个核心词条**（完整覆盖 A–Z 的 Oxford 3000、中考、高考词汇），无需额外文件即可直接查词。
- **可扩展大词库**：支持在计算器根目录放置 `DICT.DAT`（**30,000 词条**，涵盖 Oxford / 中考 / 高考 / CET-4 / CET-6 / 考研 / TOEFL / IELTS / GRE / Collins + 高频词，附英文释义和 4,305 个内嵌 12×12 中文字模，约 `4.51 MB`），启动时自动优先加载，按 `OPTN` 可随时在 `EXT` 与 `CORE` 间切换。
- **极速前缀搜索**：默认开启小写字母锁定（`a-z`），每个字母只需按一次按键即可实时增量检索（二分查找）。
- **清晰卡片界面**：
  - 2 倍放大词头、IPA 音标、考纲标签（`ox` / `zk` / `gk` / `cet4` / `cet6` 等）
  - 词性前缀（`n.` / `v.` / `adj.` / `adv.`）高亮配色
  - 自动换行、长释义支持上下滚动 + 右侧滚动条
- **实用学习功能**：
  - `F2` **A–Z 快速跳转**
  - `F3` **我的收藏**（持久化保存于计算器主内存 MCS `@ENGDICT/MARKS`，断电/换电池不丢失）
  - `F4` **查询历史**
  - `F5` **浅色 / 深色主题切换**
  - `F6` **随机测试 / 收藏卡片背词模式**

## 按键说明

### 搜索页
| 按键 | 功能 |
|---|---|
| 字母键 | 直接输入字母实时检索（按 `SHIFT` 切换 `a-z` 锁定） |
| `DEL` / `AC` (`F1`) | 退格 / 清空输入 |
| `↑` / `↓` / `←` / `→` | 上下移动 / 翻页 |
| `EXE` | 打开选中单词详情页 |
| `F2` | A–Z 首字母跳转 |
| `F3` | 我的收藏 |
| `F4` | 历史记录 |
| `F5` | 切换浅色 / 深色主题 |
| `F6` | 随机背词测试 |
| `OPTN` | 在外置 `DICT.DAT` 与内置词库间切换 |

### 单词详情页
| 按键 | 功能 |
|---|---|
| `↑` / `↓` | 上下滚动长释义 |
| `←` (`F1`) / `→` (`F2`) | 上一个 / 下一个单词 |
| `F3` | 收藏 / 取消收藏 |
| `F4` | 随机查看一个单词 |
| `F5` | 切换主题 |
| `F6` / `EXIT` | 返回上一页 |

## 安装方法

1. 从 GitHub Actions 产物或 Release 下载 `ENGDICT.g3a`（以及可选的 `dict/DICT.DAT`）。
2. 将 fx-CG50 通过 USB 连接到电脑，选择 **USB Flash** 模式。
3. 将 `ENGDICT.g3a`（和可选的 `DICT.DAT`）复制到计算器磁盘**根目录**。
4. 安全弹出并断开 USB，在主菜单中找到 **EngDict** 图标即可运行。

## 本地 / CI 构建

本仓库使用 **GitHub Actions**（`windows-latest` + `PrizmSDK v0.6`）自动编译 `ENGDICT.g3a` 并上传为 CI Artifact；推送 `v*` tag 时会自动创建 Release 并附上 `ENGDICT.g3a` 与 `DICT.DAT`。

词典数据来源：[skywind3000/ECDICT](https://github.com/skywind3000/ECDICT)（MIT License）。
如需重新生成内置词库/字库或 `DICT.DAT`：

```bash
python tools/build_dict.py --csv /path/to/ecdict.csv
python tools/make_icons.py
python tools/preview_ui.py
```
