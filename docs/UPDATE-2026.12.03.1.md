# v2026.12.03.1 多色波形研究候选（未启用真实多色）

基线：v2026.12.02.4 完整源码 ZIP。目标是照片原生中间色增加，而非六色空间抖动。2026-12-03 检索结果：

- OSPTEK [EPD037A02 厂商仓库](https://github.com/osptek/epd-3.7-480x720-spi-jd7601) 标注六色、480×720、SPI、JD7601。未检索到针对本料号及批次的授权多色 LUT。
- [TICKEY 支持页](https://enilinx-tickey.com/pages/support)；[TICKEY 产品技术报道](https://www.cnx-software.com/2026/09/17/enilinx-tickey-esp32-s3-color-e-paper-badge-with-open-firmware/) 描述 Modos 48+ 色能力，未提供可核验的 EPD037A02 波形。
- [Modos Glider](https://github.com/Modos-Labs/Glider) 说明 Spectra 6 的电压编码及波形文件转换，不能视为 JD7601 的 799 字节寄存器表。
- [FrameFilm Ark 驱动](https://github.com/kirmisaki/FrameFilm/blob/main/firmware/frame_film_ark/components/film_hal/src/hal_epd_370.c) 明确 GDEH037E01，使用 799 字节 RAM LUT，ColorFast 两相、ColorQual 三相；[协议](https://github.com/kirmisaki/FrameFilm/blob/main/docs/film/film.md) 使用 8bpp 索引。该驱动 GPL-3.0-or-later，未复制代码或 LUT；HueLeaf 原有许可证保持不变。不能因相同控制器或尺寸认定电泳膜、批次和电压时序兼容。
- [Good Display 波形说明](https://www.good-display.com/comp/portalResProblem/list.do?compId=portalResProblem_list-15888575290056170) 指出波形与温度、生产批次等相关。

## 实施

`tools/multicolor_lab.py` 独立离线转换工具：读取外部提供的实测颜色及相位映射，校验面板、尺寸、控制器、资料字段、LUT 文件 SHA256 和 799 字节长度；用 OKLab 最近色转换 480×720 竖屏照片为 345600 字节 8 位索引，输出模拟 PNG、索引使用统计及各相位 172800 字节的干运行哈希。每个相位按当前 HueLeaf 物理竖屏列序生成 360 字节块。实际硬件 SPI/SD 流式驱动尚未实现，不输出可烧录 LUT 或相位帧，不接触设备。该自定义实验数据格式不是 TICKEY 或 FrameFilm 文件格式。

`/api/panel` 增加 native_multicolor=false、multicolor_status 字段（保留原字段），校色页明确说明未启用。设备仍拒绝非 otp6-v1 上传格式。照片模式、色板、帧协议、旧相册、屏幕驱动、Wi-Fi、lwIP、分区和电源策略保持不变；继承 .4 电量文字 16 字节缓冲区。

## 使用离线工具

电脑端 Python 3，安装 Pillow 和 NumPy (`python -m pip install pillow numpy`)。外部厂家资料必须真实可追溯；`tools/multicolor-profile.template.json` 是空模板，故意不能通过检查，不包含任何波形字节。补齐经确认的料号/批次、温度范围、清屏初始状态、恢复序列依据、两或三份 LUT 和 SHA256，以及实测 RGB 和每个索引对应的有序相位半字节码。

```
python tools/multicolor_lab.py --profile D:/verified/profile.json --image D:/photo.jpg --out D:/lab-result
```

输出 `photo.index8.dryrun` 是仅供离线研究的索引，不可上传至当前固件或烧入 Flash。`preview-simulation.png` 依赖输入色板，并非实屏结果。`report.json` 始终标记未验证电气兼容。哈希校验不等于对波形电压/时序的安全认证。测试使用临时合成 55 色数据，未随包附带合成 LUT。

## 验收与下一步

仅主机测试通过，不具备 ESP-IDF 5.5.4 或串口实机环境。完整候选源码附原 Windows 构建/刷机流程，未生成 BIN。此版**不会改善实际可显示颜色数量**；如果只是为了获得更丰富的实屏颜色，不必刷本版。取得原厂或开发者确认的 EPD037A02 专用多相位 LUT、初始化/恢复序列、索引映射、实测色板和温度范围后，才可开发设备端 SPI 流式引擎，采用独立照片协议并验证清屏、电源时序、SD 分块、BUSY、回退与后台访问。现有六色 OTP 不受实验影响。
