# v2026.11.30.13 显示专项候选源码：变更、验证与限制

## 基线与兼容
本地 Windows 的 v2026.11.26.2 工程不能直接访问。通过 [GitHub 比较](https://github.com/tankey33/ESP32-C5-display-epd-3.7inch-480x720/compare/v2026.11.26.2...v2026.11.30.2) 核对后者是前者的两个显示相关提交后继（ahead 2, behind 0）。使用上传压缩包内层与 GitHub v2026.11.30.2 标签一致的文件；Wi-Fi、主任务、net_sync 的 Git blob 哈希核对通过。没有使用 .11/.12 的 LAN 试验修复。基线已包含 net_sync、色板校准、PALETTE.JSN schema/CRC 与 NVS 回退、Worker、OKLab、四面体候选、部分原生数字和初版日签状态。本次只补足/重写对应逻辑。分区表、sdkconfig、sdkconfig.defaults、main.c、wifi_mgr.c、net_sync.c 逐字节不变。原来 4MB flash、工厂 app 0x2F0000（3,080,192 字节）；基线 app 2,911,904 字节，剩余 168,288 字节。新版嵌入字库 973,300 字节，替换原 966,586 字节资源，另外取消引用旧 native_glyphs 表；实际 app 大小和链接内存未测量，不能把估计当作 build 结果。

## 实现
- `source/main/dashboard/native_font.{c,h}`, `native_font.bin`, `tools/make_fonts.py`, `tools/check_fonts.py`: HLF1 LE 头（magic/version/count/payload_length/CRC32），排序索引（size/code、offset、advance、width/height、bearing），1bpp 行对齐。FreeType light autohint 和阈值 112；20/28px 支持 GB2312 一级与现有源文本，其余 24/32/40px 界面字及 ASCII，56/72/96/128px 数字符号。按字号二分查找，不做旧 16px 整数放大。使用原生 Bold 字体，缺字占位框。固定内置资源无须 SD；离线生成工具支持 `--full --sd-text`，但设备端 SD 扩展字库装载、网页上传、Medium/2bpp、严格每个竖笔画≥2px 的约束尚未实现。原字体许可证保留。额外字符可通过 `--sd-text` 加入重新生成嵌入字库，重编译前先检查分区大小。
- `dashboard_draw.c`, `dashboard_data.c`, `dashboard.h`, `dashboard_layout.inc`, `screen_ui.c`, `qrcode.c`: 原生文字、比例 ASCII advance、降档和像素裁剪、UTF-8 解码、深色正文；待办直接从旧 JSON 的 items.text 渲染，继续接收原 bitmap。待办字号档位变为20/28/40。绘制指令上限320，取消5KiB旧待办渲染位图。七天预报上下两行低/高 °C，主页和行程低 ~ 高 °C。Open-Meteo 的 `temperature_2m_min`/`temperature_2m_max` 映射到 low/high，风速请求 `wind_speed_unit=ms`；中央气象台沿用既有 wind.speed 数据。QR 文字使用原生字形，二维码模块不变。二维码 Reed-Solomon 增加长度保护。横屏仪表板沿用旧版整体缩放/旋转；部分超长文本省略而非换行。浏览器自由文本页仍是 canvas 渲染，网页与设备字形不完全相同。
- `quote_picker.{c,h}`, `dashboard_draw.c`, `web_server.c`, `app.js`, `index.html`: 持久化 NVS blob `quotes/state_v2`（NVS 自带 CRC），保留旧 state_v1 迁移、今日 TSV 快照、哈希顺序与 recent[6]，随机插入新增的剩余项，删除项剔除，编辑为新哈希；日期无效/同日/回拨不推进；预览不改变状态，断电后同日仍显示今日快照。静态 N≥7 严格整轮和最近六条排除；动态编辑导致约束冲突则暂不选新条目，超过六个自然日可释放历史限制；小于七条提示。最多128唯一条目，重复哈希合并；超过限额前端提示。GET `/api/quotes` 仍返回旧 TSV，状态走 `/api/quotes/settings`；新增 POST `/api/quotes/mode`（0/1）和 `/api/quotes/reset`，原 preview/import 接口保留。文件修改时重建索引，读指定偏移；扫描及 NVS 持锁，尚未完成所有 SD I/O 移出锁的重构。真实断电与文件错误未上板验证。
- `eink_pipeline.js`, `app.js`, `tools/make_blue_noise.py`: 新路径的 Worker 线性光 Lanczos3、同尺寸跳过，超大图片先在浏览器做限幅裁剪（最长边2048，之后线性重采样），OKLab L 反锐化及光晕限幅，32³ 线性 RGB 四面体候选、越界最近墨色，64² void-and-cluster 离线蓝噪声阈值、边缘权重、Yule-Nielsen n，截图/线稿自动无抖动。保留经典和 clean 路径；旧色板持久化功能保留。新路径没有完整移植旧的所有降噪、局部对比、肤色保护与扩散调节选项，前端旧调节项不保证每项在新引擎生效。无真实手机 2.5s 测试。
- `screen_driver.{c,h}`, `web_server.c`, `index.html`, `app.js`: 高级刷新策略持久化到 NVS，默认不变；仅直接上传的清晰模式实验性重复一次 DRF，其他仍为一次；原有 BUSY 超时和 recovery，`tools/check_lut.py` 只做未来封装检查。无验证的 LUT/温度寄存器值不下发；省时选项不缩短物理刷新时长。详见 waveform-notes.md。
- `source/main/CMakeLists.txt`, `source/CMakeLists.txt`, `README.md`, `README.en.md`, `RELEASE.md`, `NOTICE.md`, `Build-Firmware.*`, `Flash-Firmware.*`, `tests/package_firmware.py`: 资源嵌入、版本、构建/烧录脚本与说明。无预编译 BIN。

## 主机验证
- `cc -std=c11 -Wall -Wextra -Werror tests/quote_picker_test.c source/main/dashboard/quote_picker.c -Isource/main/dashboard -o quote_test`，运行 `quote_test`：900,000 次选择，N=1～30、同日、回拨、状态复制恢复、静态整轮/滚动最近六条、删增用例通过。
- `python tests/layout_check.py`：21 个场景，另有 Wi-Fi QR quiet zone 检查，边界断言通过，最大194条绘制命令，40张 PNG（含辅助线）；图片是主机实际 C 绘制，不是实拍。
- `python tools/check_fonts.py`：HLF1 CRC、索引范围、顺序与字形长度通过，20px 源文字所需字符893个全部包含。未取得用户 SD 的所有实际文本。可另传入 `QUOTES.TSV TODO.JSN TRIPS.JSN` 的本地路径。
- `node tests/image_pipeline_test.js`：Lanczos 常量/同尺寸、四面体表范围、截图路径、取消及帧长度通过。默认近似实测色板在整个线性 RGB 32³ 网格内仅覆盖496个采样点（并非屏幕色域质量评分），其它点使用回退；未经硬件校准的近似值不可作为真实色域验证。
- `node tests/dither_bench.js`：480x720 合成灰阶/颜色块/线条/噪声图，默认参数。旧版与新版经典 IDs 逐字节相等；SHA256 `4386ce2f913821470c79fe1bab7ec4b24b221b46951df443b364815b39f49e8f` 固定回归。`makeFrame` 未修改，帧 172800 bytes。

|引擎|量化 ms（主机，未含文件解码/裁剪/Worker 消息）|ΔE_OK σ1|ΔE_OK σ1.5|全局 L SSIM（σ1模糊后）|孤立墨点计数|
|---|---:|---:|---:|---:|---:|
|经典|572|0.0920|0.0896|0.8676|23644|
|细腻|654|0.0925|0.0905|0.8696|20650|
|锐利|503|0.0925|0.0905|0.8694|20545|
|鲜艳|500|0.0936|0.0923|0.8695|15191|

本次改善 SSIM 与孤立点，但 ΔE 两个指标略差，不能认为照片验收全部通过。孤立点是同一平坦区的计数，不是整个图像的百分比。未验证任意图像内容、动态截图抗锯齿或手机速度。

## Windows 编译与实机验收
1. 解压到短路径，双击 Build-Firmware.bat；核对 app desc、分区地址、镜像大小和 SHA256。生成 firmware/flash-layout.json 之前没有可烧写的新版 BIN。
2. 备份 SD 卡及 NVS，关闭串口监视器，双击 Flash-Firmware.bat。必要时断 USB 和电源，按住 BOOT 重新上电，COM4 出现后松开；烧录后不按 BOOT 复位。脚本不做 erase-flash。
3. 检查固件版本 .13，Wi-Fi 连接、LAN 网页、图片上传、照片旋转、相册、轮播、NFC、SD、天气/历史同步和电量，与 .26.2 对比。
4. 检查每页字体、负温度/日期/长站名、m/s/°C，测试无 SD、不同方向、低电量以及中文热点名。检查实际用户句库字形覆盖。
5. 默认 OTP 单次刷新、清晰二次刷新和恢复标准；观察 BUSY、耗时、残影与能耗；失败立即回标准或回滚，未批准自定义波形。
6. 日签随机至少30条，同日重启、回拨、增删库、跨轮和连续7天；重置/预览不推进今日。NVS 空间检查。
7. 检查 app 分区实际大小、启动 heap/最小 heap/栈余量，无新增编译警告。中端手机从打开图片到量化完成测实际时间。没有本机工具链和硬件，以上未完成，不能标记最终验收通过。
