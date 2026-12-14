# HueLeaf Base 社区固件 · ESP32‑C5 六色墨水屏

[English](README.en.md) · [发行说明](RELEASE.md) · [第三方声明](NOTICE.md)

将鱼鹰光电（OSPTEK）的彩叶 HueLeaf Base 改成可离线使用的桌面信息屏。板子用原有的 3.7 英寸、480×720 六色 EPD037A02，手机或电脑可通过设备自带的网页后台管理。平时 Wi‑Fi 关闭，屏幕保留上次画面。需要传图、修改待办或更新资料时，长按 BOOT 开启临时 Wi‑Fi。

这是社区二次开发版本，基于 OSPTEK 的 `examples/3.7einkDvb`，上游提交为 `a34b55b168e0e6e12fc6215c6706e7a850e2d6a4`。源码使用 ESP‑IDF **v5.5.4**。本发布包把原开发版的小字点阵换成 Noto Sans CJK SC Bold，本次发布为待编译候选源码包，不含已经编译的新版 BIN。

- [原厂 HueLeaf Base 项目、原理图及出厂固件](https://gitee.com/osptek/devkit-hueleaf_base)
- [EPD037A02 屏幕资料](https://gitee.com/osptek/display-epd-3.7inch-480x720/tree/main/versions/EPD037A02)
- [ESP‑IDF v5.5.4](https://github.com/espressif/esp-idf/tree/v5.5.4)

## v2026.12.14.4 · 周年倒计时与官方假期同步（当前候选源码）

以 v2026.12.14.3 为基线，保持原有照片三模式、Web 分类管理及底层 OTP 刷新。84px 标题栏与六行 106px 列表；纪念日自动显示周年，生日自动显示年龄，目标日期带星期，已公布假期显示放假总天数。提醒窗口外显示虚线空槽，进入窗口当天有起点标记。默认开启当天黑底白字高亮；可选近期/之后分组。

- 后台「倒计时 → 同步与数据」可查看当年与次年假期、起止日期、调休、来源、最近校验及下次检查；立即同步只请求假期。默认 GitHub holiday-cn 与 jsDelivr 镜像，HTTPS 证书校验，来源可在高级区编辑（`{YEAR}` 占位符）。
- FAT32 SD 卡按年份保存 `JYYYY.JSN`，带数据版本、来源、获取时间、内容指纹；旧 `COUNT.JSN` 事项自动使用新增字段默认值。离线优先缓存，再使用内置的 2026/2027 已公布公告；其他年份仅显示节日日期预估，不推测放假长度。
- OSPTEK 2026-12-04 新增微信小程序官方演示固件，已核查其蓝牙配网、局域网传图及三种颜色格式。该演示目前公开预编译镜像，未取得兼容协议或对应波形源码；本社区固件**尚不支持**连接官方小程序，不混烧官方镜像。见 [官方功能核查](docs/official-miniprogram.md)。
- [本版变更与测试](docs/UPDATE-2026.12.14.4.md) · [构建验证](BUILD-REPORT.md)。本包没有预编译 BIN，先使用 Build-Firmware.bat 构建通过再烧录。

## v2026.12.14.3 · 倒计时与照片还原（历史候选源码）

基于 .12.14.2。新版智能倒计时看板与 Web 分类管理、三种照片算法、实拍色板标定及两张图的真实数字对比，见 [专项更新](docs/UPDATE-2026.12.14.3.md)、[变更记录](CHANGELOG.md) 和 [构建验证](BUILD-REPORT.md)。可使用原有 Build-Firmware.bat / Flash-Firmware.bat。当前环境缺 ESP-IDF，未完成目标编译，不含 BIN。

## v2026.11.30.13 · 原生字体、照片与日签（候选源码）

基于用户要求的 v2026.11.26.2 的显示分支后继 v2026.11.30.2（两次显示相关提交）；保留该基线的 Wi-Fi、net_sync、主任务、分区表和 sdkconfig，不引入 .11/.12 的网络改动。已完成主机测试，尚未在 ESP-IDF 5.5.4 编译或上板验收。

- 设备仪表板使用原生 20～128 px 字形，待办不再放大旧位图；旧 TODO.JSN 和传图帧格式兼容。常用字库内置，安装无需额外 SD 文件。罕见字符暂以方框显示。`tools/make_fonts.py` 可离线生成额外字符字库；SD 字库动态装载尚未实现，不能只复制 FONT.BIN 就宣称生效。
- 照片「细腻／锐利／鲜艳」采用新 Worker 算法，经典路径保持一致。默认色板只是近似值；手机耗时和实物色差需复测。
- 日签支持顺序与随机、今日快照、整轮进度和重置；旧 TSV 保持原格式。NVS 保存 `quotes/state_v2`；最多 128 条唯一有效句签参与选择。
- 设置 → 高级刷新设置：标准（默认 OTP）、清晰（实验性同帧二次 DRF，仅直接上传）、省时（单次，物理刷新时长不变）。未验证的自定义 LUT 不写入控制器。
- Windows：双击 `Build-Firmware.bat` 或 `Flash-Firmware.bat`；先备份 SD 卡与 NVS，保留分区，不执行全片擦除。

详见 [本次变更与测试](docs/UPDATE-2026.11.30.13.md)、[波形研究](docs/waveform-notes.md)。

## v2026.11.25.1 · 联网同步与六色照片

- 「状态与网络」提供立即同步、当前页刷新、SD 剩余空间和本次开机最近 50 条同步记录。可在高级设置调整联网窗口，默认北京时间 03:30–05:30。
- 已保存路由器凭据时，开机首次、跨日及每日窗口会触发同步。自动失败按 5 分钟、30 分钟和 2 小时退避，达到四次后等到次日。重新取得局域网地址或手动同步可提前重试。电量低于 10% 时暂停自动联网。
- 历史缓存逐日检查未来七天；天气在完整预报写入缓存后记账。行程天气按抵达日读取及更新。同步或网页传输时暂缓关闭 Wi‑Fi。配网后热点可能切换信道，手机可改连同一路由器并扫屏幕的局域网二维码。
- 图片页可调整设备色板，选择 Floyd–Steinberg、Atkinson、Stucki 或 Bayer，切换原始取景与转换预览。照片、插画、截图及证件照有独立预设。相册拖拽排序按浏览器和分页保留。
- 默认色板为参考值。面板使用原厂 OTP 整屏刷新。实际颜色、耗电、长时间残影和断网回补需上板验证。


## 适配范围

| 项目 | 要求 |
| --- | --- |
| 开发板 | OSPTEK 彩叶 HueLeaf Base，ESP32‑C5，4 MB Flash |
| 屏幕 | EPD037A02，3.7 英寸，480×720，黑、白、红、黄、蓝、绿 |
| 板载器件 | PCF8563 RTC、AXP2101 电源管理、microSD/TF 卡槽 |
| 刷机 | USB‑C 数据线、Windows 或 macOS、Python 3 和 esptool |
| SD 卡 | 已备份的 FAT32 卡。行程、天气缓存、待办、相册、日签和历史资料依赖 SD 卡 |
| 网络 | 手机或电脑可连接设备的 5 GHz 热点。下载天气和历史资料时，设备还需连上可以访问相应数据源的路由器 |

本包使用原厂 4 MB 分区布局。准备刷写其他屏幕、其他板卡版本或不同 Flash 容量的设备时，请先核查硬件和分区表。

## 功能

| 页面 | 可以做什么 |
| --- | --- |
| 文字 | 从网页编辑、预览并发送文字画面。可在刷新时使用该页单独设置的黑白或彩色模式。 |
| 照片 | 浏览器端裁剪、旋转、调整颜色和做六色抖动。支持单张直接上屏、批量保存原图到 SD、从缩略图选择已存照片上屏，以及多选删除。相册轮播可更换照片。SD 原图与用于墨水屏显示的转换帧分开保存。 |
| 桌面日历 | 显示本月日历、当前日期、星期和设备时间。北京时间由联网校时和板载 RTC 支持。 |
| 天气时钟 | 默认扬州。显示实况、天气数据时间和从当天起七天的预报。设备保存路由器凭据后可以自动联网同步；可以手动刷新，也可以把自动更新设为只用缓存。断网时保留最近一次有效结果。 |
| 日历日签 | 大日期、星期、农历、节气、每日宜忌与带出处的摘句。保留原句库，可添加、下载 TSV 模板、批量导入或指定一句上屏。首次初始化写入 2026、2027 全年资料，后台可重新生成一整年的资料。 |
| 待办事项 | 最多 5 项。可编辑、勾选、删除，选填截止时间，选择标准、大字或特大字，并在网页实时预览后保存并显示。 |
| 我的行程 | 最多 12 条高铁／火车或航班记录。可手动填写车次或航班号、站点或机场、出发和抵达的北京时间、座位、闸口和接驳备注。支持逐条上屏或自动选择最近行程。 |
| 历史上的今天 | 通过国内接口盒子读取同月同日的事件，联网时每个自然日尝试更新一次，缓存从当天起七天。首次初始化带有 11 月 22 日至 28 日的七条可离线浏览的种子资料。 |

### 行程和目的地天气

1. 打开「行程 → 添加行程」，选票种并填写信息。跨天行程单独填写抵达日期。
2. 在「目的地天气地点」输入前缀。例如输入「扬」，从候选里选择扬州市、邗江区或广陵区。设备内置约 2,800 条中国地区索引，连着设备热点也能查询本地索引。需要时也可以填经纬度。
3. 点击「保存到 SD 卡」。设备能访问 Open‑Meteo 时，会查询今天至七天后（含第七天）的抵达日预报，并缓存到 SD 卡。抵达当天，设备已联网且天气未设为仅缓存时，打开行程页会重新请求当天的预报。屏幕显示抵达日期，预报内容变化时才再次刷屏。稍后点「重新读取」，查看「已缓存」或「待缓存」。
4. 点击某条记录的「显示这条」，或选择「自动显示最近行程」。自动模式在出发当天优先选择当天尚未结束的行程。若已停留在行程页，跨日后会重绘。已经缓存的目的地天气可离线显示。
5. 可以手动删除行程。设备会在抵达日期过去七天后自动从行程列表移除该记录。行程信息由用户录入，登机口、检票口和时刻以实际承运方通知为准。

### 轮播、配色和按键

在「显示与轮播 → 自动轮播」勾选页面，并设置分钟间隔。网页顶部的「立即切换并刷新」可以切换页面。屏幕正在刷新时也可以提交切换，队列里只保留最近一次选择。文字和照片需要先发送或保存可显示的内容。

在「显示与轮播 → 页面显示模式」可为各页独立选黑白或彩色。配置自动保存，下次刷屏生效。黑白配色与彩色使用相同的整屏刷新流程，通常需要约 30 秒。时间显示在页面重绘时更新。本版包含的显示能力为整屏刷新，局部快刷、每分钟时钟局刷和微信小程序蓝牙传输仍待实现。

| 操作 | 行为 |
| --- | --- |
| BOOT 单击 | 切到下一项已启用的页面 |
| BOOT 双击 | 旋转 90° |
| BOOT 长按 | 开启或关闭临时 Wi‑Fi；开启时显示连接二维码 |
| 电源键单击 | 打开在「显示与轮播 → 电源键单击」配置的快捷页面，并暂停轮播 |
| 在快捷页面再单击电源键 | 返回原页面，重新开始该页的轮播计时 |
| 电源键双击 | 切到白屏或恢复 |
| 电源键长按 | 由原板电源管理芯片处理开关机 |

蓝灯用于充电与主动联网提示。充电时蓝灯常亮，充满和普通待机时蓝灯熄灭。电池供电时，主动开启 Wi‑Fi 后首次确认外网可用，蓝灯短亮约两秒。原板绿灯由电源线路控制。电池低于 10% 时，后台及下次刷新的日历、天气、日签、待办等信息页提示低电量。

## 下载后的文件

| 路径 | 用途 |
| --- | --- |
| `firmware/hueleaf-app-0x10000.bin` | 适配原厂分区的应用镜像 |
| `firmware/bootloader-0x2000.bin` | 完整刷机所需的引导程序 |
| `firmware/partition-table-0x8000.bin` | 4 MB 分区表 |
| `firmware/SHA256SUMS.txt` | 三个二进制文件的 SHA‑256 |
| `firmware/flash-layout.json` | 可供脚本读取的地址和镜像信息 |
| `source/` | 可独立构建的 ESP‑IDF 项目 |
| `RELEASE.md` | 建议仓库名、Topics 和可粘贴的 GitHub Release 文本 |

## 刷机前

1. 备份 SD 卡文件。接好可传数据的 USB‑C 线，关闭串口监视器和正在占用端口的刷机软件。
2. 确认设备是 HueLeaf Base ESP32‑C5、Flash 容量是 4 MB。应用升级推荐用原厂分区表。
3. 在下文找到对应系统的端口和命令。首次刷机或分区未知时，使用完整写入。正常升级只写应用即可。
4. 如需保留整块板子的本地备份，可先用下文的 `read_flash` 命令读出 4 MB 镜像。备份可能含 Wi‑Fi 配置和自用数据，请仅本地保存。

## Windows · PowerShell

在解压后的仓库根目录打开 PowerShell。可在「设备管理器 → 端口」查看 `COM` 编号，或对比插拔前后的列表。

```powershell
[System.IO.Ports.SerialPort]::GetPortNames()
py -3 -m venv .venv
$py = ".\.venv\Scripts\python.exe"
& $py -m pip install "esptool==4.13.0"
& $py -m esptool version
$port = "COM4"  # 替换为你看到的端口
& $py -m esptool --chip esp32c5 --port $port flash_id
Get-FileHash .\firmware\*.bin -Algorithm SHA256
```

可选的整板备份，以及对比分区表。两行哈希一致时，当前分区表与本包相同。

```powershell
& $py -m esptool --chip esp32c5 --port $port --baud 460800 read_flash 0x0 0x400000 hueleaf-local-backup.bin
& $py -m esptool --chip esp32c5 --port $port read_flash 0x8000 0xC00 current-partitions.bin
Get-FileHash current-partitions.bin, .\firmware\partition-table-0x8000.bin -Algorithm SHA256
```

**已有原厂分区的设备 · 只升级应用**

```powershell
& $py -m esptool --chip esp32c5 --port $port --baud 460800 write_flash 0x10000 .\firmware\hueleaf-app-0x10000.bin
```

**空白板或需要重写分区 · 完整写入**

```powershell
& $py -m esptool --chip esp32c5 --port $port --baud 460800 write_flash --flash_mode dio --flash_freq 80m --flash_size 4MB 0x2000 .\firmware\bootloader-0x2000.bin 0x8000 .\firmware\partition-table-0x8000.bin 0x10000 .\firmware\hueleaf-app-0x10000.bin
```

## macOS · Terminal

在解压后的仓库根目录运行。端口常类似 `/dev/cu.usbmodemXXXX` 或 `/dev/cu.usbserial-XXXX`，以你实际看到的为准。

```bash
ls /dev/cu.*
python3 -m venv .venv
. .venv/bin/activate
python -m pip install "esptool==4.13.0"
python -m esptool version
PORT=/dev/cu.usbmodemXXXX  # 替换为实际端口
python -m esptool --chip esp32c5 --port "$PORT" flash_id
(cd firmware && shasum -a 256 -c SHA256SUMS.txt)
```

可选的本地备份和分区表对比。

```bash
python -m esptool --chip esp32c5 --port "$PORT" --baud 460800 read_flash 0x0 0x400000 hueleaf-local-backup.bin
python -m esptool --chip esp32c5 --port "$PORT" read_flash 0x8000 0xC00 current-partitions.bin
shasum -a 256 current-partitions.bin firmware/partition-table-0x8000.bin
```

**已有原厂分区的设备 · 只升级应用**

```bash
python -m esptool --chip esp32c5 --port "$PORT" --baud 460800 \
  write_flash 0x10000 firmware/hueleaf-app-0x10000.bin
```

**空白板或需要重写分区 · 完整写入**

```bash
python -m esptool --chip esp32c5 --port "$PORT" --baud 460800 \
  write_flash --flash_mode dio --flash_freq 80m --flash_size 4MB \
  0x2000 firmware/bootloader-0x2000.bin \
  0x8000 firmware/partition-table-0x8000.bin \
  0x10000 firmware/hueleaf-app-0x10000.bin
```

看到 `Hash of data verified` 后，等待设备复位和第一次刷屏。若停在 `Connecting...`，按住 BOOT，短按 RESET，再在 esptool 识别芯片后松开 BOOT。刷写不稳定时，可把速率降到 `115200`。应用升级保留现有分区和 SD 内容；跨分区的完整刷写前请备份。这里使用 esptool 4.13.0 的下划线命令格式。[esptool 文档](https://docs.espressif.com/projects/esptool/en/latest/esp32c5/esptool/basic-commands.html)

## 首次进入后台

1. 正常启动后，长按 BOOT，等设备显示 Wi‑Fi 二维码。
2. 手机或电脑连接屏幕上的 **Eink E6 3.7**，浏览器打开 `http://192.168.4.1`。手机提示热点无法上网时，选择保持连接。
3. 在「网络」页点「扫描 Wi‑Fi」，选择自己的路由器并输入密码。设备拿到局域网地址后，也可以从同一局域网访问该地址。
4. 先用「文字」或「待办」发送一页，确认设备上屏，再配置行程、相册和轮播。
5. 手动开启的管理 Wi‑Fi 不会因空闲关闭。长按 BOOT 或用后台网络页的滑块关闭。下次要访问，重新用 BOOT 开启。

热点为开放网络，后台用于可信的近距离环境或局域网。请勿将后台端口暴露到公网。默认热点使用 5 GHz 信道 36，源码中的地区配置为 CN。其他地区使用时，请按当地频道配置核对 `wifi_mgr.c` 和 `wifi_mgr.h`。

### 常用操作

- **文字** · 在「文本」输入内容，调整样式，在预览核对画面后发送。要把文字加入轮播，先成功传输一张文字画面。
- **照片** · 在「图片」选择一张或多张照片。要保留到相册，选择保存到 SD。要临时上屏，在编辑器确认构图后直接传输。已存照片可以从缩略图重新选取，或多选删除。照片原文件留在卡上，旋转和抖动用于生成上屏画面。
- **天气** · 连接路由器后打开「天气」，检查地点，再手动刷新一次。确认屏幕有数据后可关闭 Wi-Fi，随后重新切到天气页检查离线缓存。地点改动后建议在线刷新一次，为新地点建立缓存。
- **待办** · 输入事项并按需填写截止时间。调整字号，在预览里检查文字是否完整，点击「保存并显示」。
- **日签** · 在「日历日签」点击「下载导入模板」，按模板填写 UTF-8 TSV 再导入。可显示当天摘句或指定一条。需要补充年份时，选择 2025 至 2099 之间的年份，再点「更新全年农历到 SD」。
- **历史** · 路由器有外网时让设备完成当日更新，然后在后台检查各日缓存。离线时设备按当前日期匹配卡上的记录。


### 局域网二维码和历史数据源

- 路由器地址二维码成功显示后停留 60 秒，再回到原页面或当前轮播所选页面。管理 Wi‑Fi 一直保持开启，使用后台滑块或再次长按 BOOT 关闭。连接路由器时，页面右上角显示 Wi‑Fi 图标。
- 在「历史今天 → 历史数据源账号」可以保存自己的接口盒子 ID 和密钥，避开公共演示账号的共享频次限制。保存时设备尝试补齐缺失日期。此前写入 SD 卡的历史缓存保留原来源。

## SD 卡数据

| 文件或目录 | 内容 |
| --- | --- |
| `photos/` | 已保存的照片原图和显示转换帧 |
| `WEATHER.BIN` | 主天气页最近一次有效的七天缓存 |
| `TRIPS.JSN` · `TRIPSEL.CFG` | 行程和手动选择的显示项 |
| `Wxxxxxxx.TSV` | 按目的地和抵达日期保存的行程天气 |
| `TODO.JSN` | 待办文字、完成状态、截止时间、字号及字形数据 |
| `QUOTES.TSV` | 摘句与出处 |
| `L2026.TSV`、`L2027.TSV` 等 | 各年份的全年农历、宜忌和节气 |
| `HMMDD.JSN` · `HUPDATE.DAT` | 历史事件和旧版同步日期。新版按日期检查缓存，不写旧标记 |
| `PWRKEY.CFG` | 电源键单击快捷页面 |

设备首次发现缺少的年度资料或历史种子文件时会写入 SD 卡。旧版待办在首次读取时可迁移。拔卡前完成后台保存和屏幕刷新。固件遇到挂载失败会保留卡上资料，卡的格式化由电脑侧完成。

## 从源码构建

安装并启用 **ESP‑IDF v5.5.4**。Windows 使用对应版本的 ESP‑IDF 终端；macOS 可以用以下命令安装目标工具链。

```bash
git clone --branch v5.5.4 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf
./install.sh esp32c5
. ./export.sh
```

返回本仓库根目录，每个系统都可运行下面的构建命令。随包 `sdkconfig` 已设置目标和分区布局。串口监视可用 `idf.py -p 实际端口 monitor`，按 Ctrl+] 退出。

```text
cd source
idf.py build
idf.py -p COM4 app-flash
```

macOS 把 `COM4` 换成实际的 `/dev/cu.*` 端口。需要编译并写入引导程序和分区表时，把 `app-flash` 改为 `flash`。Windows 和 macOS 安装细节见官方文档。[ESP‑IDF 安装指南](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32c5/get-started/index.html)

## 常见问题

| 现象 | 排查 |
| --- | --- |
| 没有串口 | 换一条数据线或 USB 口，对比插拔前后的设备列表。关闭占用端口的软件。 |
| 后台打不开 | 长按 BOOT 确认临时 Wi‑Fi 已开。连接设备热点后访问 `192.168.4.1`。回到局域网时使用路由器分配的实际地址。 |
| 搜索有候选，但天气仍待缓存 | 地点候选可以离线用。下载预报需要设备连上有外网的路由器，且抵达日位于预报范围内。后台「重新读取」可查看缓存状态。 |
| 历史今天没有新内容 | 需要设备能访问接口盒子的 HTTPS 接口。公开演示账号有限频，失败后走缓存和退避重试。联网后可查看七天缓存。SD 卡上已有的日期资料仍可读。 |
| 不显示 SD 相册或待办保存失败 | 确认 SD 卡为 FAT32，关机重新插卡后启动。可以通过串口查看挂载结果。 |
| 黑白仍然慢 | 当前仍使用整屏刷新，和页面颜色设置无关。刷屏过程中可排队选择下一页。 |
| 需要恢复原厂固件 | 从原厂仓库获取适配 HueLeaf Base 的完整镜像，并按原厂说明写回。先备份设备及 SD 卡资料。 |

## 贡献和许可证

欢迎在 Issues 分享上游尚未实现的功能方案、同型号面板已验证的刷新指令、兼容性记录，或你自己开发的固件。提交 PR 时，请说明板卡和屏幕型号、ESP‑IDF 版本、复现步骤，以及实机验证结果。涉及刷屏可附 BUSY 耗时、残影和耗电测量。

基于上游的代码按 [Apache‑2.0](LICENSE) 发布。原厂硬件资料和文档适用 [CC BY‑NC‑SA 4.0](LICENSE-CC-BY-NC-SA-4.0)。本包保留第三方字体、库、数据来源和各自许可证，详见 [NOTICE.md](NOTICE.md)。

### v2026.11.25.1 照片处理

照片页提供经典、细腻、锐利和鲜艳。合成基准下经典保持默认，另外三档供对比。显示与轮播的高级色板校准支持逐色上屏、拍摄白卡和点击取样。建议在常用温度、均匀照明下校准。色板写入 SD 并备份 NVS。面板固定温度参数沿用原厂配置。


### v2026.11.26.1

在「状态与网络 → 高级同步设置与诊断」设置每日联网时间。定时联网立即同步，约 15 分钟后关闭。手动联网可选 15 分钟自动关闭。照片上的 Wi-Fi 图标不再绘制底色。


### v2026.11.26.2

照片页新增可选的「六色净化」，用设备色板抑制平坦色块里的少量异色点。经典仍为默认，旧配置、SD 卡及帧格式可继续使用。 [FrameFilm / ForFilm](docs/framefilm-analysis.md)


参考 ForFilm 的六色处理顺序、分栏预览和任务状态呈现。HueLeaf 独立实现，未复制上游代码、界面资源或色板。FrameFilm 使用 GPL-3.0。 [FrameFilm / ForFilm](https://github.com/kirmisaki/FrameFilm/tree/main/tools/ForFilm)


### v2026.11.30.1

新增原生尺寸的拉丁字形与数字、统一天气单位和低温至高温顺序，日签支持顺序和随机并保存进度。现有句库和 OTP 波形保持兼容。字形可用 dashboard/make_native_glyphs.py 从 Noto Sans CJK SC Bold 重新生成。

### v2026.11.30.2

- 六色屏页面根据实际字形笔画对齐标题、日期、数值和单位，统一标题色条、主要内容边距和天气页脚。
- 天气七日预报分列显示高温与低温，湿度、风速和空气质量使用黑色数值。行程保持按抵达日显示目的地预报。
- 配网二维码旋转时会重新计算大小，为热点和地址保留空间。兼容原有 SD 文件、配置与帧格式。
- [排版规范与预览](docs/layout-spec.md)

## v2026.12.01.1 信息精简候选版

天气页六天预报、统一统计格、低电池状态槽、过期提示与来源分槽；显示高级区可配置缓存 1–72 小时、低电 5–50%、预报 5–7 天、含今天、天气文字和扩展来源。必要短署名保留。新 NVS 键 `screen_info_v1` 自动默认，不变更旧键、分区、天气缓存和照片帧。见 [审计](docs/screen-content-audit.md)、[数据来源](docs/data-sources.md)、[布局规范](docs/layout-spec.md)。本包为源码候选版，先运行 `python tests/layout_check.py` 及 `Build-Firmware.bat`，实际编译和硬件后台回归通过后再发布。


## v2026.12.02.1 照片校色与诊断
设置页新增原生六色、混色阶梯和矩阵，导出追踪 JSON；照片默认保色细腻。详见 [升级报告](docs/UPDATE-2026.12.02.1.md)。保持 OTP 波形和网络配置。候选源码，需本机编译实测。

## v2026.12.02.2 (candidate)
本机三张实拍色卡估计、12组混色响应与七种照片模式，保留经典及旧细腻。见 [升级报告](docs/UPDATE-2026.12.02.2.md)。

## v2026.12.02.3（候选）
屏幕驱动完整初始化实验、同帧 A/B 对照、波形阶段追踪及实拍相对色差比较。默认保持原厂 OTP 与旧策略；没有新增 RAM LUT。详见 [报告](docs/UPDATE-2026.12.02.3.md)。

## v2026.12.02.4 (candidate)
Three daily photo modes, restricted three-ink recipes, near-white/black protection, exact-frame preview and upload trace. Permanent battery buffer fix. OTP/network/partitions unchanged. Source only; build and hardware validation required. [Report](docs/UPDATE-2026.12.02.4.md).

## v2026.12.03.1 多色波形研究候选

当前仍使用六色 OTP，未取得可确认的 TICKEY/EPD037A02 多色 LUT，不包含实际多色刷新功能。新增离线多相位索引实验工具及能力状态，详见 [技术说明](docs/UPDATE-2026.12.03.1.md)。未提供预编译 BIN，不必为显示改善单独刷入此候选版。

## v2026.12.14.1 倒计时看板

后台新增“倒计时”，独立于天气、日签及待办。默认显示自然周末及中国法定假期；自定义生日、纪念日、发薪日及其他日期，支持一次性、每月和每年重复，最多12项，屏幕显示最近6项。使用现有定时 Wi-Fi 同步任务更新假期，内置2026–2027年已公布的放假首日；缓存于 SD 卡。该历史版本未预测未公布年份；v2026.12.14.4 已改为明确标记的节日日期预估。可在显示与轮播设置中加入新页面及电源键快捷入口。详见 [更新说明](docs/UPDATE-2026.12.14.1.md)。

## v2026.12.14.2 — 纪念日与每月发薪提醒

每年按原始日期月日循环，每月只填几号，每项独立设置提前提醒天数；进入提醒期才显示。详见 [更新说明](docs/UPDATE-2026.12.14.2.md)。
