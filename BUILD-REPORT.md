# v2026.12.14.4 验收报告（候选源码）

基础：v2026.12.14.3 完整源码。下列为本次主机验证，不是 ESP32-C5 目标构建：

- `python tests/countdown_test.py`：生产 C 日期、事项选择与迁移、年度 JSON 解析及实际公布日期、跨年/闰年/月末、周年年龄、缓存指纹、篡改/重复/不连续日期拒绝、缺缓存时预估。SD/HTTP 为主机替身，不代表真实 Wi-Fi/TLS 验收。
- `node tests/countdown_web_test.js`、`node --check source/main/web_server/www/app.js`：通过。
- `python tests/countdown_browser_test.py`：Chromium 375/1280px、实际 Vue 界面 + mock API、编辑/复制/删除/保存、历史今天页签、周年/年龄/放假长度、展开假期详情与 URL 编辑无横向溢出，通过。
- `python tests/layout_check.py`：40 场景，原生 C 绘制预览；`python tools/check_fonts.py`：字库检查通过；`python tools/sync_display_theme.py --check`：共享主题一致。
- `node tests/simplified_modes_test.js`、`node tests/measured_color_test.js`、`node tests/image_pipeline_test.js`、`node tests/color_protection_test.js`：通过，原有三模式、灰度及 4bpp 帧契约保持。
- `python tests/waveform_sequence_check.py`：原厂/完整初始化命令顺序、24 故障注入通过；`python tests/screen_info_check.py`：配置及电池状态逻辑通过；`python tests/multicolor_lab_test.py`：离线模拟通过，无硬件输出。

## 阻塞

执行 `cmake -S source -B /tmp/hl4-idf-build` 时，`IDF_PATH` 未设且没有 `idf.py`，缺失 `/tools/cmake/project.cmake`，因此 `idf_build_set_property` 无法执行。未进入 C5 编译、链接及 APP 分区大小检查。不能证明完整编译通过，无预编译 BIN。Windows BAT、证书连接/实际网络超时及退避跨休眠、Flash/RAM 实测、实屏和实际续航均未验收。必须在安装 ESP-IDF v5.5.4 的本机完成 `Build-Firmware.bat`，通过后使用 `Flash-Firmware.bat`。不要使用残留旧 BIN。

## 公开版复核

换用虚构事项后，本机通过 375/1280px 浏览器检查、倒计时 JavaScript 测试及 app.js 语法检查。预览使用模拟设备 API。ESP32-C5 目标构建及实机测试待完成。
