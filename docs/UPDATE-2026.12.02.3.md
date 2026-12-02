# v2026.12.02.3 屏幕驱动专项更新版

## 范围与证据
基线为用户已刷入的 v2026.12.02.2。最新照片为原生 B 阶梯卡，规则纹理包含该卡固有的 4×4 Bayer 结构；开发者反馈波形优化可减轻颗粒感，因此本轮只改变驱动路径，不改变任何照片量化参数、色板、Bayer 卡或帧格式。单张照片不能判定物理波形失稳。

现有每帧复位后仅写 E9=01，启动初始化表及显式 PSR OTP 选择并非每帧执行。这是可控制的变量，不是已经证实的失效根因。新增完整初始化模式（policy=3），按已有配置执行双复位 → E9/01、30/04、41/00、E0/02、E6/19 → BUSY → PSR 00/0F29 → BUSY → 原有 DTM、PON、DRF、POF。保留原有超时和错误恢复，不改电压、PLL 值、温度值、BUSY 极性、引脚或 SPI 时钟。旧 policy=0/1/2 的行为不变，NVS 键不变。新增模式用于直接上传和走 screen_driver_upload 的缓存重放；普通仪表板和配网二维码使用原路径。没有实机证据证明完整初始化比旧路径更好，故默认及原设置不变。

## FrameFilm 核查与安全边界
- OSPTEK 精确料号说明：<https://github.com/osptek/display-epd-3.7inch-480x720/tree/main/versions/EPD037A02>；六色资料：<https://github.com/osptek/epd-3.7-480x720-spi-jd7601>。
- FrameFilm 普通 3.7 驱动：<https://github.com/kirmisaki/FrameFilm/blob/main/firmware/frame_film/components/film_hal/src/hal_epd_370.c>。
- Ark 3.7 驱动：<https://github.com/kirmisaki/FrameFilm/blob/main/firmware/frame_film_ark/components/film_hal/src/hal_epd_370.c>；源码明确标识 GDEH037E01，使用 0x20 写 799 字节 LUT，并实现 ColorFast/ColorQual。协议和机型约束：<https://github.com/kirmisaki/FrameFilm/blob/main/AGENTS.md>。
- EPD037A02 与 GDEH037E01 是否使用同一膜片及兼容波形，尚无针对用户面板批次的可靠验证。相同尺寸和标称控制器不是充分依据。没有复制 GPL 上游代码/LUT，也没有写入任意 LUT 或宣称已移植 46/55 色。须取得开发者针对 EPD037A02 的确认及对应波形文件/相位映射、温度范围后，才能实施真实多相位波形移植；还需遵守上游 GPL 许可。ESP32-C5 无 PSRAM，后续应以 SD/Flash 流式分相位实现，非完整 345600 字节常驻 RAM。

## 使用
1. 关闭轮播、USB 供电，更新固件后刷新浏览器缓存。
2. 设置 → 照片校色与波形诊断 → 驱动初始化 A/B 对照。先用纯色卡的两个按钮，再用 B 卡的两个按钮；每组都先白底、再相同目标卡。保持温度、曝光、白平衡、拍摄角度和光线不变。每次完成拍照并导出追踪 JSON、串口日志。每组典型两次约30秒的刷新，不保证固定时间。
3. 若 B 路径实拍效果更好，进入设置 → 高级刷新设置 → 完整初始化（实验），保存，然后用同一个原始图/同一量化模式刷新。若无改善或异常，恢复标准策略。原有清屏按钮可用于照片前手工白底预处理；不在 HTTP 上传期间增加清屏，不引入长时间收包阻塞。
4. 新增日志 WAVE init=legacy/full、PON/POF elapsed_ms 和 CAL init=...；原有 DRF BUSY 时间、源帧 FNV 保留。校准作业 refresh_ms 现在记录 PON/DRF/POF 的总时长。追踪 JSON 记录请求的初始化模式，串口确认实际执行；两张相同卡的 FNV 必须一致。`tools/calibration_photo.py` 对两张实拍分别取样，再用 `tools/compare_waveform_photos.py A/photo-analysis.json B/photo-analysis.json --out diff.json` 输出相对色差及明度变化。相对色差不代表改善，也不是仪器标定。

## 验证
- `python tests/waveform_sequence_check.py`：抽取实际驱动例程，用主机 C 编译模拟 SPI/BUSY，验证两套初始化命令顺序、PON/DRF/POF 顺序、24处注入失败时立即返回；核查新增 API/前端连接。不是完整 IDF 构建或实机测试。
- `cc -std=c11 -Wall -Wextra -Werror tests/calibration_card_test.c -o cardtest`：三张卡 172800 字节，哈希 A a7f58545 / B 04b44635 / C c2a99245。
- Node 语法检查，image_pipeline_test.js、measured_color_test.js、color_protection_test.js 均通过；算法文件保持字节一致。相对相机色差工具合成测试通过。
- 网络核心、sdkconfig、分区、照片算法及波形参数表保持字节一致；HTTP 路由数不增。
- 本环境没有 ESP-IDF 5.5.4/COM4，未实际编译、链接或刷机。无法证明网格显著减少，亦未确认真正多色波形兼容。此版本是可本机编译的诊断候选源码，不是已验收正式固件或预编译 BIN。

## 发布构建

本版修复电量文字格式化缓冲区，在 ESP-IDF 5.5.4 构建通过。发布包含三份经过 SHA-256 校验的镜像。完整初始化与色彩实拍对照仍待实机复测。
