# HueLeaf Base 社区固件

**一块六色墨水屏，一个无需常久在线的小型桌面信息终端。**

![ESP32-C5](https://img.shields.io/badge/MCU-ESP32--C5-333333)
![EPD037A02](https://img.shields.io/badge/EPD-480%C3%97720%20%C2%B7%206%20colors-235a91)
![ESP-IDF](https://img.shields.io/badge/ESP--IDF-v5.5.4-333333)
![Version](https://img.shields.io/badge/version-2026.12.14.3-236441)
![Build](https://img.shields.io/badge/build-source%20candidate-c18c24)

[GitHub Release](https://github.com/tankey33/ESP32-C5-display-epd-3.7inch-480x720/releases/tag/v2026.12.14.3) · [English](README.en.md) · [发行说明](RELEASE.md) · [更新记录](CHANGELOG.md) · [构建报告](BUILD-REPORT.md) · [第三方声明](NOTICE.md)

HueLeaf Base 社区固件基于鱼鹰光电（OSPTEK）彩叶 HueLeaf Base 开发板，将原有 3.7 英寸六色电子纸扩展为集电子相册、桌面日历、天气、日签、待办、行程、历史事件和倒计时看板于一体的离线信息终端。

无需额外 App 或云端管理服务，手机与电脑均可通过设备自带的 Web 后台配置。完成数据更新后可关闭 Wi-Fi，让墨水屏在低功耗状态下保留画面；需要传图或修改配置时，再按键开启临时管理网络。

> **当前版本：v2026.12.14.3（候选源码版）。** 已完成主机侧日期、照片、浏览器交互及布局回归测试。当前交付包尚未完成 ESP-IDF 5.5.4 目标芯片编译，不含新版预编译 BIN。请先构建并校验镜像，再进行烧录。详见 [本版专项更新](docs/UPDATE-2026.12.14.3.md) 和 [构建报告](BUILD-REPORT.md)。

## 目录

- [功能与预览](#功能与预览)
- [硬件与兼容性](#硬件与兼容性)
- [安装与刷机](#安装与刷机)
- [首次使用与设备操作](#首次使用与设备操作)
- [倒计时看板](#倒计时看板)
- [照片显示与实屏校色](#照片显示与实屏校色)
- [联网同步与离线使用](#联网同步与离线使用)
- [本地数据与备份](#本地数据与备份)
- [开发与测试](#开发与测试)
- [版本演进](#版本演进)
- [常见问题](#常见问题)
- [贡献与许可证](#贡献与许可证)

## 功能与预览

### 信息页面

| 功能 | 主要能力 |
| --- | --- |
| 文字 | 网页编辑、字号和配色设置、预览、直接上屏；纯色文字与背景，减少杂色墨点。 |
| 电子相册 | 单张上传、批量导入 SD 卡、缩略图选择、删除与轮播；等比裁剪、旋转、彩色与灰度转换。 |
| 桌面日历 | 月历、当前日期、星期和页面刷新时的时间；RTC 离线计时。 |
| 天气时钟 | 实况、未来天气、湿度、风速、空气质量及数据更新时间；地点可选，默认扬州。 |
| 日历日签 | 公历、农历、节气、每日宜忌、带出处的摘句；支持顺序或随机日签、TSV 导入和年度资料生成。 |
| 待办事项 | 最多 5 项，支持勾选、截止时间及标准／大字／特大字显示。 |
| 我的行程 | 最多 12 条火车、高铁或航班记录，支持车次／航班、座位、闸口、备注和目的地天气。 |
| 历史上的今天 | 联网获取同日历史事件，缓存近期资料；断网可查看已有记录。 |
| 倒计时看板 | 自动假期、自然周末、生日、纪念日、发薪日及自定义事件；智能提醒窗口、分类进度条和循环倒计时。 |

### 设备端页面预览

<table>
  <tr>
    <td align="center"><img src="docs/preview/layout/countdown.png" width="210" alt="倒计时看板"><br>倒计时看板</td>
    <td align="center"><img src="docs/preview/layout/weather.png" width="210" alt="天气时钟"><br>天气时钟</td>
    <td align="center"><img src="docs/preview/layout/calendar.png" width="210" alt="桌面日历"><br>桌面日历</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/preview/layout/quote.png" width="210" alt="日历日签"><br>日历日签</td>
    <td align="center"><img src="docs/preview/layout/todo.png" width="210" alt="待办事项"><br>待办事项</td>
    <td align="center"><img src="docs/preview/layout/trip.png" width="210" alt="我的行程"><br>我的行程</td>
  </tr>
</table>

以上为固件绘制函数生成的数字预览，不是实际面板拍摄照片。实屏反射色会受到照明、面板特性和刷新状态的影响。更多布局与边界情况见 [页面预览](docs/preview/layout/) 和 [布局规范](docs/layout-spec.md)。

### 本地 Web 管理

<table>
  <tr>
    <td align="center" valign="top"><img src="docs/preview/web/countdown-1280.png" width="500" alt="桌面端后台"><br>桌面端</td>
    <td align="center" valign="top"><img src="docs/preview/web/countdown-375.png" width="225" alt="移动端后台"><br>移动端</td>
  </tr>
</table>

后台使用随固件内置的 Vue 和本地静态资源，无需访问外部 CDN。倒计时管理页面支持移动端适配、跟随系统深浅色、分类折叠、实时屏幕预览、编辑与保存。以上浏览器截图使用实际页面资源及模拟设备接口生成。

## 硬件与兼容性

| 项目 | 规格 |
| --- | --- |
| 开发板 | OSPTEK HueLeaf Base |
| 主控 | ESP32-C5，4 MiB Flash，无 PSRAM |
| 面板 | EPD037A02，3.7 英寸，480 × 720，JD7601 系列 SPI 接口 |
| 原生墨色 | 黑、白、黄、红、蓝、绿 |
| 显示数据 | 4bpp，单帧 172,800 字节；原生墨色码 0、1、2、3、5、6 |
| 刷新方式 | 原厂 OTP 整屏刷新，通常约 30 秒；耗时取决于实际刷新状态 |
| 电源管理 | AXP2101 |
| 实时时钟 | PCF8563 |
| 存储 | microSD / TF 卡，推荐 FAT32 |
| 管理网络 | 设备临时 Wi-Fi 热点或同一路由器局域网 |
| 开发环境 | ESP-IDF v5.5.4，目标 `esp32c5` |

基于 OSPTEK `examples/3.7einkDvb` 社区二次开发，历史上游基线提交为 `a34b55b168e0e6e12fc6215c6706e7a850e2d6a4`。

硬件及上游资料：[HueLeaf Base 原厂仓库](https://gitee.com/osptek/devkit-hueleaf_base) · [EPD037A02 面板资料](https://gitee.com/osptek/display-epd-3.7inch-480x720/tree/main/versions/EPD037A02) · [ESP-IDF 5.5.4](https://github.com/espressif/esp-idf/tree/v5.5.4)。

**仅面向上述硬件组合。** 其他主控、面板料号或 Flash 容量不可仅凭屏幕尺寸相同直接刷写。当前六色固件不支持已经验证的原生 48／55 色、多色快刷或局部刷新。

## 安装与刷机

### 下载与准备

从 [Releases](https://github.com/tankey33/ESP32-C5-display-epd-3.7inch-480x720/releases) 或已提供的源码包取得对应版本。请确认实际附件的版本和构建状态，不要将旧版本 BIN 当作当前版本刷写。

1. 将 SD 卡资料备份到电脑，必要时另行备份整片 Flash（可能包含 Wi-Fi 密码等本地数据，勿公开）。
2. 使用支持数据传输的 USB-C 线，关闭串口监视器及其他可能占用串口的软件。
3. 确认设备型号、4 MiB Flash 及原分区布局；尽量使用短目录路径解压。
4. 源码版需要 ESP-IDF 5.5.4 工具链。预编译镜像（如后续发布）需与目标版本、芯片及分区完全匹配。

### Windows：推荐使用随包脚本

当前源码包提供：

| 文件 | 用途 |
| --- | --- |
| `Build-Firmware.bat` / `.ps1` | 构建并生成版本、地址、尺寸和 SHA-256 校验信息，不烧录。 |
| `Flash-Firmware.bat` / `.ps1` | 构建、检查镜像、连接 ROM 下载模式、烧录及复位。 |
| `Trace-LAN.bat` | 通过 `tools/lan_trace.py` 采集 LAN 与串口诊断信息。 |

脚本默认路径来自开发环境，并不是所有电脑的固定安装位置：ESP-IDF 默认位于 `D:\Document\Codex\2026-11-20\w\work\esp\v5.5.4\esp-idf`，工具目录为 `C:\Espressif`，刷机 Python 默认位于 `C:\Espressif\python_env\idf5.5_py3.14_env\Scripts\python.exe`，串口默认 `COM4`。路径不同请使用构建参数，或修改刷机脚本中的 Python 路径。

在解压后的工程根目录打开 PowerShell：

```powershell
[System.IO.Ports.SerialPort]::GetPortNames()
.\Build-Firmware.bat -IdfPath "D:\esp\v5.5.4\esp-idf" -ToolsPath "C:\Espressif"
```

将上述路径替换为自己的实际安装目录。确认构建成功后，再执行：

```powershell
.\Flash-Firmware.bat -Port COM4 -SkipBuild
```

`-SkipBuild` 只适用于已经成功构建并通过打包校验的当前版本。此脚本会校验版本、镜像地址、大小、SHA-256 和应用描述符；如果存在 `firmware/BUILD_REQUIRED.txt`，则禁止烧录。默认不执行全片擦除。

### 下载模式与恢复

HueLeaf Base 没有独立的 RESET 按键。自动连接 ROM 下载模式失败时，按以下方式操作：

1. 拔掉 USB 并通过电源键让设备完全关机；内置电池可能使单纯拔线无法断电。
2. 按住 BOOT，重新接入 USB 或开机，待串口重新枚举后松开 BOOT。
3. 使用实际串口，先读取芯片信息；连接不稳定时使用 115200 波特率和 ROM 模式。
4. 烧录完成后释放 BOOT，再执行复位。若设备仍停留在下载模式，完全关机后正常开机，不要继续按住 BOOT。

### 从源码构建（Windows / macOS / Linux）

安装 [ESP-IDF v5.5.4](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32c5/get-started/index.html)。Windows 建议使用已配置的对应版本 ESP-IDF 终端；macOS / Linux 可参考以下安装命令：

```bash
git clone --branch v5.5.4 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf
./install.sh esp32c5
. ./export.sh
```

启用工具链后，在 HueLeaf 工程根目录执行：

```bash
cd source
idf.py build
cd ..
python tests/package_firmware.py
```

源码已包含 `sdkconfig` 和 `partitions.csv`，不要随意重新配置芯片目标或扩大分区。打包脚本读取 ESP-IDF 生成的地址信息，校验版本及镜像尺寸。

成功构建后，`firmware/` 将包含以下文件（当前候选源码包中尚未生成）：

| 文件 | Flash 地址 |
| --- | --- |
| `bootloader-0x2000.bin` | `0x2000` |
| `partition-table-0x8000.bin` | `0x8000` |
| `hueleaf-app-0x10000.bin` | `0x10000` |
| `flash-layout.json` | 版本、地址、尺寸、芯片及镜像摘要 |
| `SHA256SUMS.txt` | 镜像 SHA-256 校验清单 |

### 手动 esptool 烧录

以下使用 ESP-IDF 环境中的 esptool 4.x 命令格式。Windows 将端口改为 `COM4` 等实际值；macOS 通常为 `/dev/cu.usbmodem*`，Linux 通常为 `/dev/ttyACM*`。先进入 ROM 下载模式并确认镜像校验通过。

```bash
python -m esptool --chip esp32c5 -p COM4 -b 115200 --before no_reset --after no_reset --no-stub flash_id
```

已核实设备分区表和引导程序与本版兼容时，可以只升级应用：

```bash
python -m esptool --chip esp32c5 -p COM4 -b 115200 --before no_reset --after no_reset --no-stub write_flash 0x10000 firmware/hueleaf-app-0x10000.bin
```

首次刷写、或需要恢复本工程完整布局时，在确认备份与硬件兼容后写入三个镜像：

```bash
python -m esptool --chip esp32c5 -p COM4 -b 115200 --before no_reset --after no_reset --no-stub write_flash --flash_mode dio --flash_freq 80m --flash_size 4MB 0x2000 firmware/bootloader-0x2000.bin 0x8000 firmware/partition-table-0x8000.bin 0x10000 firmware/hueleaf-app-0x10000.bin
```

烧录并校验成功后，可尝试以下复位方式：

```bash
python -m esptool --chip esp32c5 -p COM4 -b 115200 --before no_reset --after watchdog_reset --no-stub flash_id
```

如复位失败，释放 BOOT 后彻底关机再开机。不要因为 `Connecting...` 或串口错误直接全片擦除。更多命令见 [esptool 官方文档](https://docs.espressif.com/projects/esptool/en/latest/esp32c5/esptool/basic-commands.html)。

## 首次使用与设备操作

1. 正常开机，长按 BOOT 开启管理 Wi-Fi，等待屏幕出现连接二维码。
2. 手机或电脑连接屏幕所示的设备热点（默认 `Eink E6 3.7`），浏览器访问 `http://192.168.4.1`。系统提示无法访问互联网时，选择保持连接。
3. 在网络页扫描并配置家中路由器。设备连接成功后，也可使用屏幕显示的局域网地址进行管理。
4. 首次建议显示文字或日历，确认设备能正常完成一次刷屏，再配置照片、待办、倒计时和轮播。
5. 管理完成后，可通过后台或长按 BOOT 关闭 Wi-Fi；屏幕无需持续供电刷新即可保留已有内容。

### 按键说明

| 按键 | 操作 | 功能 |
| --- | --- | --- |
| BOOT | 单击 | 切换至下一项已启用的页面。 |
| BOOT | 双击 | 旋转显示方向 90°。 |
| BOOT | 长按 | 开启或关闭临时管理 Wi-Fi。 |
| 电源键 | 单击 | 进入已配置的快捷页面；再次单击返回原页面。 |
| 电源键 | 双击 | 切换白屏或恢复显示。 |
| 电源键 | 长按 | 由板载电源管理芯片处理开关机。 |

在「显示与轮播」勾选参与自动轮播的页面，配置分钟间隔、快捷页以及各页的黑白／彩色模式。文字及照片需先保存可显示内容。屏幕刷新期间可提交页面切换，队列仅保留最新选择；黑白模式仍走整屏刷新，不代表启用了局部快刷。

> 管理热点为开放网络，仅建议在可信近距离环境或可信局域网内使用。不要将设备后台端口暴露到公网。热点连接和实际 Wi-Fi 信道应以设备当前状态为准。

## 倒计时看板

v2026.12.14.3 对看板的显示、事项管理和提醒逻辑进行了整体重构。看板专注日期与进度，不重复天气、日签及宜忌功能。

### 自定义事项

进入 Web 后台「倒计时看板」，通过模板添加事项。最多保存 12 个自定义事项，屏幕显示条数可设置为 1～6 条，默认 6 条。

| 分类 | 标识色 | 默认提醒窗口 | 规则示例 |
| --- | --- | ---: | --- |
| 生日／纪念日 | 黄 | 30 天 | 原始日期 `1998-03-03`，每年 3 月 3 日循环 |
| 发薪日／账单日 | 蓝 | 7 天 | 每月 15 日，只填日号 |
| 法定假期 | 红 | 30 天 | 自动同步已公布的放假首日 |
| 自然周末 | 绿 | 5 天 | 每周自动计算，不考虑调休 |
| 自定义倒数日 | 黑 | 14 天 | 考试、出游、证件到期等 |

年度事项保留原始年份，每年按月日重复；月度事项支持 1～31 日，遇短月自动使用月底。2 月 29 日的年度事项在平年按 2 月 28 日计算。一次性事项过期自动隐藏，不会删除原配置。当前支持公历，不支持农历生日重复。

事项支持启用／停用、置顶、始终显示、复制、删除、分类内排序和搜索。可独立设置提前提醒天数，也可启用统一固定窗口（默认 14 天，可调）。设置为 0 天的自定义事项仅在当天显示，除非另行置顶或开启始终显示。

### 显示优先级与进度

先筛选当天、置顶、明天和窗口内／始终显示的事项，再补充近期自动假期、周末以及其他远期事项。选中的事项按日期升序展示，同日依次为法定假期、生日纪念日、发薪账单日、周末、自定义事项。置顶优先获得显示位置，但受屏幕行数限制。

进度计算采用提醒窗口，而非距上一年同日的时间：

```text
今天：100%
窗口外：0%
窗口内：(提醒窗口天数 - 剩余天数) / 提醒窗口天数 × 100%
```

今天整行红底白字，明天显示「明天」，临近日期采用强调色；远期事件显示剩余天数及约几周／几个月，避免整屏红色。事项不足 6 条时自动调整行高。以 2026-12-14、无进入提醒期的自定义事项为例：周末 5 天、元旦 18 天、春节 53 天、清明 110 天、劳动节 138 天、端午节 177 天。

### 假期自动更新

使用 [holiday-cn](https://github.com/NateScarlet/holiday-cn) 的年度数据，筛选七类法定假期实际放假首日，校验后缓存至 SD。内置 2026、2027 年假期表作为离线兜底，未公布年份不猜测日期。下半年进入相应同步时段后尝试下一年度数据；「立即同步假期」复用设备原有资料同步机制，也会刷新其他资料。

当前缓存保存的是假期首日，不含连续放假天数；周末周六、周日均显示「今天」。提醒为设备屏幕显示，不是手机消息、短信或闹钟推送。

## 照片显示与实屏校色

### 三种照片模式

照片处理主要在浏览器端完成，单张上传和批量相册使用同一量化链路。设备接收与显示原生 4bpp 帧，不对照片再次量化。

| 参数 | 均衡 | 保色 | 文字线稿 |
| --- | --- | --- | --- |
| 适用内容 | 人像、风景、生活照 | 插画、绘画、海报 | 截图、图标、文字 |
| Gamma（线性亮度） | 0.89 | 0.86 | 1.00 |
| 饱和度倍数 | 1.15 | 1.30 | 1.00 |
| 锐化强度 | 0.45 | 0.40 | 0 |
| 蛇形 FS 扩散强度 | 0.80 | 0.50 | 0 |
| 色调映射 | 0.86 | 0.88 | 0.80 |
| 色度权重 | 1.40 | 1.75 | 1.50 |
| 保边平滑 | 关闭 | 3×3 轻度双边 | 关闭 |

导入后根据图像色数、边缘密度及平坦区域占比推荐模式，可手动切换。横图在竖屏设备上默认旋转后等比裁剪，也可手动选择方向和取景。彩色与灰度可独立切换，灰度仅使用黑白墨色。旧算法保留在折叠的历史对照区。

新版采用 Lanczos 缩放、自适应直方图调整、暗部提亮、OKLab 感知色差、受约束混色及蛇形 Floyd–Steinberg 误差扩散。平坦区采用低周期蓝噪声混色，保护纯黑白端点、肤色、暖棕色及淡绿色，降低过量白墨、错误黄墨与暗部压黑。**仍受六种原生墨色限制，不是全彩屏。**

### 算法对照

[向日葵插画：完整对比](docs/preview/photos/sunflowers-comparison.png) · [薄荷绿插画：完整对比](docs/preview/photos/mint-comparison.png)

![向日葵插画数字量化对比](docs/preview/photos/sunflowers-comparison.png)

![薄荷绿插画数字量化对比](docs/preview/photos/mint-comparison.png)

这些对照图由真实量化代码生成。主机复算显示，在同一建议色板下，向日葵黄色区域黄墨覆盖率由旧均衡的 79.55% 提升至新保色的 96.60%；在同一旧实拍色板下，薄荷绿区域错误黄墨由 66.95% 降至 0%。更换色板本身也可能改善结果。上述指标仅是指定图片的像素索引统计，不能等同于实际屏幕色差或保证所有照片效果。[指标及筛选条件](docs/preview/photos/metrics.json)。

### 调色板标定

量化使用的反射色估计与驱动墨色码分离。建议初值如下，既有设备保存的色板不会被强制覆盖。

| 墨色 | 面板索引 | 建议 RGB | HEX |
| --- | ---: | --- | --- |
| 黑 | 0 | 35, 35, 40 | `#232328` |
| 白 | 1 | 200, 200, 190 | `#C8C8BE` |
| 黄 | 2 | 215, 185, 0 | `#D7B900` |
| 红 | 3 | 165, 35, 30 | `#A5231E` |
| 蓝 | 5 | 30, 60, 150 | `#1E3C96` |
| 绿 | 6 | 35, 100, 65 | `#236441` |

建议在常用室温和均匀照明下执行实屏校色：

1. 在「设置 → 照片校色与波形诊断」显示 A 六色基准卡，等待刷新完全结束。
2. 使用中性白卡作为拍摄参考，固定曝光、白平衡和角度，关闭闪光灯，尽量避免 HDR 及反光。
3. 拍摄原始照片，在后台校色工具中对色块内部取样，检查并保存色板。也可手动输入 RGB 或恢复建议初值。
4. 依次显示 B 混色阶梯、C 六色混色矩阵，拍照并导出校色追踪 JSON。
5. 将原图、实屏照片、实际点阵预览和传图追踪 JSON 一起用于后续分析。

<table>
  <tr>
    <td align="center"><img src="docs/preview/calibration/card0.png" width="180" alt="六色基准卡"><br>A · 六色基准</td>
    <td align="center"><img src="docs/preview/calibration/card1.png" width="180" alt="混色阶梯卡"><br>B · 混色阶梯</td>
    <td align="center"><img src="docs/preview/calibration/card2.png" width="180" alt="混色矩阵"><br>C · 混色矩阵</td>
  </tr>
</table>

测试卡直接输出原生墨色码，不经过照片量化。B/C 卡使用规则空间混色，点阵是测试图的一部分，单凭网格不能证明波形异常。混色曲线来自相机取样估计，不是专业仪器绝对反射率标定；匹配相应实拍色板时使用。

### 刷新与波形边界

默认使用原厂六色 OTP 整刷。高级刷新保留完整初始化、同帧重复刷新等实验选项，以及前帧颜色与同一卡片的对照追踪。重复刷新可能增加耗时、能耗或残影，不建议作为日常默认设置。

仓库中的多色索引与 LUT 校验工具目前仅用于离线研究；未取得当前 EPD037A02 的兼容多色波形，不会写入未经验证的 TICKEY、Modos 或 FrameFilm Ark LUT，也不宣称支持 46／48／55 种物理色彩。详见 [波形说明](docs/waveform-notes.md) 与 [多色研究](docs/UPDATE-2026.12.03.1.md)。

若连续切图出现残影，先清屏，再用相同图片、同一色板、同一模式重新发送。算法升级不会自动改写相册中原有量化帧；需重新导入或转换原图。

## 联网同步与离线使用

- **状态与网络：** 支持手动同步、网络状态、SD 剩余空间及同步记录。自动同步使用已保存的路由器凭据，默认从北京时间 03:30 开始，当前后台保存的是约 15 分钟的联网窗口。手动开启 Wi-Fi 默认不自动关闭，也可启用 15 分钟自动关闭选项。
- **天气：** 使用中央气象台及 Open-Meteo，支持仅缓存模式；选择新地点后建议先联网更新一次。必要的数据来源署名保留。
- **行程：** 内置中国地区索引供离线选择。填写出发、抵达时间和目的地后，可获取预报范围内的抵达日天气；未获取的数据不能凭空显示。列车、航班、座位等由用户录入，不代表实时承运方数据。
- **历史今天与日签：** 历史资料通过接口盒子获取并缓存，公共账号可能限频，可按需配置自己的账号。日签可通过 TSV 扩充，年度农历资料可在后台生成，旧缓存继续可用。
- **低功耗：** Wi-Fi 同步结束后可关闭，信息页在跨日或数据变化时按现有机制更新。RTC 支持离线日期计算，屏幕显示的时间并非每分钟实时局刷。低电量时自动联网受保护阈值限制，实际续航取决于刷屏频率、网络环境、电池和温度。

数据源及许可说明见 [docs/data-sources.md](docs/data-sources.md)。

## 本地数据与备份

SD 卡存放相册、业务配置及缓存；NVS 保存部分网络、显示和日签状态。升级前应备份整张 SD 卡及必要的设备设置。

| 路径 | 内容 |
| --- | --- |
| `COUNT.JSN` | 倒计时事项、重复规则、提前提醒、启停、置顶及显示策略 |
| `H2026.JSN`、`H2027.JSN` 等 | 按年份缓存的法定假期首日 |
| `photos/` | 相册原图及显示转换帧 |
| `WEATHER.BIN` | 主天气缓存 |
| `TRIPS.JSN`、`TRIPSEL.CFG` | 行程和显示选择 |
| `Wxxxxxxx.TSV` | 目的地与抵达日天气缓存 |
| `TODO.JSN` | 待办配置及字形数据 |
| `QUOTES.TSV` | 日签句库与出处 |
| `L2026.TSV`、`L2027.TSV` 等 | 全年农历、节气、宜忌资料 |
| `HMMDD.JSN` | 历史事件缓存 |
| `PWRKEY.CFG` | 电源键单击快捷页面 |

旧版倒计时 `date/mode/lead/window` 等字段继续兼容；新版分类、启停、置顶和提醒策略缺失时按默认规则读取，显式设置的提前提醒天数不被覆盖。旧待办及照片帧格式继续兼容。不要手工删除未知文件或格式化尚未备份的 SD 卡。

Flash 布局保持 4 MiB：NVS `0x9000`（`0x6000`）、PHY `0xF000`（`0x1000`）、factory APP `0x10000`（`0x2F0000`）、image_cache `0x300000`（`0x100000`）。当前不是双 OTA 应用分区布局，应用升级须保留对应的分区表。

## 开发与测试

### 工程结构

```text
HueLeaf Base/
├── source/                         ESP-IDF 工程
│   ├── CMakeLists.txt              固件版本与项目入口
│   ├── sdkconfig / partitions.csv  目标芯片与 Flash 布局
│   └── main/
│       ├── dashboard/              信息页、倒计时、原生点阵字库
│       ├── web_server/www/         本地 HTML、CSS、Vue、照片算法
│       ├── screen_driver/          EPD037A02 驱动、OTP、校色测试卡
│       ├── wifi_mgr/               Wi-Fi 管理
│       ├── net_sync/               联网资料同步
│       └── main.c                  应用调度
├── firmware/                       本地构建后生成的镜像及校验清单
├── tools/                          色板、字体、波形和网络诊断工具
├── tests/                          日期、页面、照片、驱动回归测试
├── docs/                           技术文档和页面预览
├── Build-Firmware.bat
├── Flash-Firmware.bat
├── CHANGELOG.md
└── BUILD-REPORT.md
```

`tools/display-theme.json` 是分类色号、建议照片色板和看板几何参数的共享来源。修改后使用 `python tools/sync_display_theme.py` 更新 C / JS 定义；设备端字体采用 Noto Sans CJK SC Bold 的原生 1-bit 字形数据。罕见字可能缺失，需通过离线工具补充并重新构建，目前不支持仅将字体文件复制到 SD 后动态加载。

### 主机侧回归

测试依赖因平台而异：需要 Python、Node.js，部分测试需要 C 编译器、libcjson、Chromium 等。以下命令在工程根目录执行：

```bash
python tools/sync_display_theme.py --check
python tests/countdown_test.py
node tests/countdown_web_test.js
python tests/countdown_browser_test.py
python tests/layout_check.py
python tools/check_fonts.py
node tests/simplified_modes_test.js
node tests/measured_color_test.js
node tests/image_pipeline_test.js
node tests/color_protection_test.js
python tests/waveform_sequence_check.py
python tests/multicolor_lab_test.py
```

| v2026.12.14.3 验收项 | 发布包记录 |
| --- | --- |
| 日期边界、优先级、旧配置读取 | 主机测试通过 |
| 375 / 1280 px Web 交互 | Chromium + 模拟设备接口通过 |
| 40 组设备页面布局、常用字库 | 主机测试通过 |
| 三种照片模式、灰度及示例图片 | 主机复算及回归通过 |
| 波形顺序及 24 处故障注入 | 主机测试通过 |
| 多色转换实验 | 离线模拟通过，未写入真实硬件 |
| ESP-IDF 5.5.4 完整编译与链接 | 未验证：构建环境缺失 |
| APP 分区余量、实际运行 RAM | 待目标构建及实机验证 |
| Windows 烧录、真实 Wi-Fi、实屏效果、续航 | 待实机验证 |

此前出现的电量显示字符串缓冲区问题已在源码中保留修复。构建失败必须先检查首条真实编译错误与完整日志，不应关闭编译警告、绕过镜像验证或烧录残留 BIN。详细测试记录见 [BUILD-REPORT.md](BUILD-REPORT.md)。

## 版本演进

| 版本 | 主要变化 |
| --- | --- |
| [2026.12.14.3](docs/UPDATE-2026.12.14.3.md) | 倒计时管理 UI、智能提醒与原生看板布局重构；三模式照片算法、共享主题、实测色板和预览优化。 |
| [2026.12.14.2](docs/UPDATE-2026.12.14.2.md) | 支持历史出生日期、年度及月度循环、独立提前提醒、旧配置读取。 |
| [2026.12.14.1](docs/UPDATE-2026.12.14.1.md) | 新增倒计时看板、法定假期缓存和轮播／快捷页支持。 |
| [2026.12.03.1](docs/UPDATE-2026.12.03.1.md) | 多色索引与 LUT 兼容性离线研究，未启用硬件多色刷新。 |
| [2026.12.02.4](docs/UPDATE-2026.12.02.4.md) | 照片模式整合、三墨色配方、实际点阵预览及传图追踪。 |
| [2026.12.02.3](docs/UPDATE-2026.12.02.3.md) | OTP 完整初始化实验、A/B 对照与刷新阶段诊断。 |
| [2026.12.02.2](docs/UPDATE-2026.12.02.2.md) | 实拍色板估计与混色响应模型。 |
| [2026.12.02.1](docs/UPDATE-2026.12.02.1.md) | 原生校色卡、校色 JSON 及保色算法改进。 |
| [2026.12.01.1](docs/UPDATE-2026.12.01.1.md) | 天气信息层次、缓存与低电量显示设置。 |
| [2026.11.30.13](docs/UPDATE-2026.11.30.13.md) | 原生字体、日签及照片处理改进。 |

历史技术记录保留在 `docs/UPDATE-*.md`，最新变更以 [CHANGELOG.md](CHANGELOG.md) 为准。旧版本的功能名称、默认参数和构建状态不再作为当前版本说明。

## 常见问题

| 问题 | 建议排查 |
| --- | --- |
| 找不到串口或一直 Connecting | 检查数据线、端口占用和实际 COM 编号。按下载模式步骤彻底关机后按住 BOOT 启动。 |
| Ninja 构建失败 | 查看根目录 `build-*.log` 和首条真实编译错误，检查 ESP-IDF 版本、工具链及 APP 大小。失败时不得烧录。 |
| 后台打不开 | 长按 BOOT 确认管理 Wi-Fi 已开启；连接设备热点访问 `192.168.4.1`，局域网使用实际分配的 IP。 |
| 自定义事项没上屏 | 检查是否启用、是否属于已关闭的发薪分类、提前窗口是否为 0、是否过期，以及显示条数和置顶设置；先保存再显示看板。 |
| 假期仍未更新 | 检查设备外网、SD 卡及联网校验时间。已缓存数据或内置表可离线使用，尚未公布年份不能保证获取。 |
| 照片与原图差距大 | 查看原图与点阵预览，核对当前色板，选择合适模式并重新量化；必要时用 A/B/C 色卡校准。 |
| 连续刷新有残影或网格 | 先清屏后使用相同输入对照。规则抖动纹理不等于波形异常；导出追踪 JSON 并附实拍照片。 |
| 黑白刷新仍然慢 | 当前彩色和黑白共用原厂整屏刷新路径，不支持已验证的局部快刷。 |
| 天气或历史资料没更新 | 检查路由器外网、数据源访问、缓存日期、公共接口限频和低电量限制。 |
| SD 卡无法识别 | 完成保存后关机重插，确认 FAT32；备份后再考虑重新格式化。 |
| 需要回滚 | 使用已验证的同硬件旧版镜像或原厂对应固件。恢复旧版前备份新配置，必要时恢复与旧版匹配的备份。 |

## 贡献与许可证

欢迎通过 [Issues](https://github.com/tankey33/ESP32-C5-display-epd-3.7inch-480x720/issues) 提交功能建议、硬件兼容记录和可复现的故障。建议附上固件版本、面板料号、ESP-IDF 版本、操作步骤及串口日志；照片问题同时提供原图、实屏照片、色板及传图追踪 JSON。涉及底层波形，应附对应面板、温度范围、来源及验证结果，不建议盲目替换 LUT。

社区代码基于上游采用 [Apache-2.0](LICENSE)；原厂硬件与文档按 [CC BY-NC-SA 4.0](LICENSE-CC-BY-NC-SA-4.0) 保留原声明。Vue、Noto Sans CJK、lunar-javascript、地名数据等遵循各自许可证，详细信息见 [NOTICE.md](NOTICE.md)。天气、历史事件及日签等数据的接口使用权限与内容再分发权限并不等同，仍需遵守来源服务条款。

感谢 OSPTEK 及电子纸开源社区提供的硬件、工具与技术资料。本项目为非官方社区固件，不代表原厂支持承诺；请在理解构建状态和硬件兼容性后使用。
