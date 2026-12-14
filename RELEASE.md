# GitHub 发布资料

推荐仓库 `tankey33/ESP32-C5-display-epd-3.7inch-480x720`

推荐标题 **HueLeaf Base 社区固件 · ESP32-C5 3.7 英寸六色墨水屏**

推荐标签 `v2026.12.14.4`

推荐 Topics `esp32-c5` `esp-idf` `e-paper` `eink` `epd037a02` `hueleaf`

## v2026.12.14.4 当前候选源码

新版倒计时、周年年龄及假期同步，详见 [更新说明](docs/UPDATE-2026.12.14.4.md) 和 [构建验证](BUILD-REPORT.md)。[原厂小程序兼容性](docs/official-miniprogram.md)仅核查，未移植。无预编译 BIN。

## v2026.12.14.3 历史候选源码

倒计时与照片专项，详细 [更新说明](docs/UPDATE-2026.12.14.3.md)；[构建验证](BUILD-REPORT.md)。未完成 ESP-IDF 目标编译，无预编译镜像。

## v2026.11.30.13 候选源码

本次交付为源码和 Windows 编译刷机脚本，无已编译的新版固件。详细变更、测试数据、迁移和风险见 [docs/UPDATE-2026.11.30.13.md](docs/UPDATE-2026.11.30.13.md)。

## 仓库简介

ESP32-C5 六色墨水屏社区固件，支持离线日历、天气缓存、SD 相册、待办、行程与历史今天，附 Windows 和 macOS 刷机指南。

Community firmware for the OSPTEK HueLeaf Base with offline calendar, cached weather, SD gallery, to-dos, itineraries and On This Day.

## 可粘贴到 GitHub Release 的正文

### HueLeaf Base 社区固件 v2026.11.25.1

适配 ESP32-C5、4 MB Flash、3.7 英寸 480×720 EPD037A02 六色屏。包含 SD 相册、农历日签、待办、七天天气缓存、机票与高铁行程、目的地预报和历史今天。可按分钟轮播，也可设置电源键单击直达某页。

本次更新包括独立联网同步任务、Wi-Fi 租约、逐日历史缓存回补、同步诊断、可校准六色处理和后台资源拆分。旧版缓存和原厂 4 MB 分区布局保留。实机的断网回补、配网切换、色板与耗电有待复测。

下载 ZIP 后先读 README。原厂分区设备可只刷应用到 `0x10000`。完整安装所需的引导程序和分区表也已附上。刷机前请核对设备型号和各镜像的 SHA-256。

Built with ESP-IDF v5.5.4. The ZIP includes source, flash images, checksums and instructions for Windows and macOS.

基于鱼鹰光电 HueLeaf Base。欢迎分享上游尚未实现的功能方案、实机测试结果或自行开发的固件。 [原项目](https://gitee.com/osptek/devkit-hueleaf_base)

## 上传流程

1. 解压后，把内层目录中的内容放在 GitHub 仓库根目录。保留许可证和第三方声明。
2. 使用标签 `v2026.11.25.1` 创建 GitHub Release，将完整 ZIP 作为 Release 附件上传。
3. 核查仓库首页的中英文 README、固件路径，以及 Release 附件的下载链接。


### v2026.11.25.1 预发布

加入实验性 OKLab 量化、色板取样和 SD 校验存储。合成基准下经典保持默认。


### v2026.11.26.1

在「状态与网络 → 高级同步设置与诊断」设置每日联网时间。定时联网立即同步，约 15 分钟后关闭。手动联网可选 15 分钟自动关闭。照片上的 Wi-Fi 图标不再绘制底色。


### v2026.11.26.2

新增可选「六色净化」照片预设。保持经典默认、分区与帧格式，手机性能和实屏效果待测。 [FrameFilm / ForFilm](docs/framefilm-analysis.md)


参考 ForFilm 的六色处理顺序、分栏预览和任务状态呈现。HueLeaf 独立实现，未复制上游代码、界面资源或色板。FrameFilm 使用 GPL-3.0。 [FrameFilm / ForFilm](https://github.com/kirmisaki/FrameFilm/tree/main/tools/ForFilm)


### v2026.11.30.1

新增原生尺寸的拉丁字形与数字、统一天气单位和低温至高温顺序，日签支持顺序和随机并保存进度。现有句库和 OTP 波形保持兼容。字形可用 dashboard/make_native_glyphs.py 从 Noto Sans CJK SC Bold 重新生成。

### v2026.11.30.2

更新六色墨水屏排版，统一页首笔画对齐、日期右缘、天气数值及单位。七日预报分开高低温，改善行程、待办、月历、日签、历史与配网的阅读顺序。升级兼容现有分区、SD 数据和配置。

[排版规范与验证方法](docs/layout-spec.md)

## v2026.12.01.1 — source candidate

- 页面信息审计、天气重排、共享统计组件、低电/过期提示分槽；日历、历史、行程、待办、日签和配网页精简。
- 新增 `/api/display/info` GET/POST 与 `/api/display/info-status` GET，保留原接口；新 NVS 键 `screen_info_v1`，默认 6h / 15% / 6 天，扩展署名、含今天、天气文字关。
- 保留原厂 OTP、wifi_mgr、main、net_sync、SDK 配置、分区及图像帧。
- 主机预览与现有测试已运行，未运行 ESP-IDF 构建和实机测试；版权待确认项目见 `docs/data-sources.md`。


## v2026.12.02.1 (candidate)
照片泛白修复、原生色卡、校准追踪及 FrameFilm 驱动对照。见 [完整记录](docs/UPDATE-2026.12.02.1.md)。

## v2026.12.02.2 (candidate)
本机实拍色板及混色模型、七种模式、四组前帧对照。源码候选版，需本机编译和实机测试。见 [报告](docs/UPDATE-2026.12.02.2.md)。

## v2026.12.02.3 (candidate)
新增完整初始化策略与纯色/混色卡的独立 A/B 对照。未修改真实 LUT 或原图量化。需本机编译及实机测试。[报告](docs/UPDATE-2026.12.02.3.md)。

## v2026.12.02.4 (candidate)
Three daily photo modes, restricted three-ink recipes, near-white/black protection, exact-frame preview and upload trace. Permanent battery buffer fix. OTP/network/partitions unchanged. Source only; build and hardware validation required. [Report](docs/UPDATE-2026.12.02.4.md).

## v2026.12.03.1 — research candidate (source only)

新增离线实测多色色板、8bpp 索引与多相位转换干运行；不启用 RAM LUT，不复制其他面板波形。不改变现有实际颜色数量。保留 v2026.12.02.4 的照片、电量缓冲区修复及原厂 OTP 路径。详见 docs/UPDATE-2026.12.03.1.md。

## v2026.12.14.1 — countdown dashboard candidate (source only)

新增倒计时看板、自动假期同步、一次/每月/每年自定义事项、九页面轮播与旧配置迁移。保留照片算法、OTP 波形、电量缓冲区修复及离线多色研究工具。主机测试通过，尚未执行 ESP-IDF 5.5.4 完整编译与实机联网验证。

## v2026.12.14.2 — recurring countdown reminders (source candidate)

Annual original dates since 1900, monthly day-only input, configurable lead days, legacy configuration migration. See docs/UPDATE-2026.12.14.2.md. No precompiled binaries.
