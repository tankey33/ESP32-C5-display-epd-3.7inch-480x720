# v2026.12.01.1 变更、验证和发布门槛

## 基线与范围

基线是对话内 v2026.11.30.13 源码包，不是用户电脑上未提供的仓库工作树。包无 .git，故无法查看本机 git log。复用原生字体、语义色、统一布局 include、主机渲染。未修改 Wi-Fi 状态机、net_sync、main、sdkconfig、分区表、面板刷新驱动及图像量化模块。HTTP 服务参数仍为 64 个 URI、7 个连接，新增后注册项 62 个。已有网页和后端服务框架不变。

## 修改文件

- `source/main/dashboard/dashboard_draw.c`, `dashboard_layout.inc`, `dashboard.h`, `dashboard_data.c`: 页面、共享统计格、状态/署名槽、缓存时间与独立设置持久化。
- `source/main/dashboard/native_font.bin`, `tools/make_fonts.py`, `tools/check_fonts.py`: 扩充字形并检查 .inc。
- `source/main/pmic/axp2101.c/.h`: 从已有 PMIC 采样提供只读显示状态；低电时补查 VBUS。未改充电、供电及指示灯控制策略。
- `source/main/screen_ui/screen_ui.c`: 配网及 LAN 标题简化，保留二维码数据和流程。
- `source/main/web_server/web_server.c`, `www/app.js`, `www/index.html`: 新配置、状态与关于页；新增 API 限长 256 B，检查类型、范围；原有路由保留。
- `source/CMakeLists.txt`, `Flash-Firmware.ps1`, `firmware/BUILD_REQUIRED.txt`: 版本；保留原构建、烧录逻辑。
- `tests/layout_check.py/.inc`, `tests/screen_info_check.py`: 页面、槽位、文字像素碰撞、三格统计、配置和低电量模拟测试。
- `docs/screen-content-audit.md`, `data-sources.md`, `layout-spec.md`, 本文、`README.md`, `README.en.md`, `RELEASE.md`, `NOTICE.md`、预览目录。

## 已执行的测试

| 项目 | 结果 |
|---|---|
| 主机 C 绘制预览 | 7×5=35 个页面/状态（状态页为模拟），另有配网二维码；所有受测场景安全边界、文字像素相交、header 和 metric 检查通过 |
| 字库 | 9,612 条，1,007,058 B，955 个所扫描字符覆盖、CRC32 3b4c8c10 |
| 配置和低电量 | 生产函数摘取主机编译：默认、编码解码、参数拒绝、写失败保持旧配置、阈值/滞回、充电/USB、无效采样通过 |
| JS | app.js、eink_pipeline.js Node 语法检查通过 |
| 图像算法 | 原有测试通过，未修改 pipeline |
| 日签 | 原有 900,000 次纯 C 选择测试通过 |
| 安全基线 | Wi-Fi、main、net_sync、sdkconfig/defaults、分区、屏幕驱动和量化文件字节完全一致 |
| 实际 ESP-IDF 编译/镜像 | 未执行：当前环境没有 ESP-IDF 工具链 |
| 真实浏览器与 NVS 断电恢复 | 尚未执行；主机模拟不代表真实设备 |
| LAN、配网、整屏刷新期间网络、充电实测 | 尚未执行 |

## 本机验证

1. 建议保留能正常访问后台的 v2026.11.26.2 及原始 BIN。解压本包至短路径，运行 `Build-Firmware.bat`。检查 APP 不超过 0x2F0000 字节，确认项目 v2026.12.01.1、无新增编译警告及 SHA256。
2. 进入设备 ROM 下载模式，关闭其他 COM4 占用程序，运行 `Flash-Firmware.bat -SkipBuild`；不要全片擦除。若自动复位失败，按此前验证的手动 BOOT 上电方式。确认三个镜像 hash 与实际版本。
3. 先验收后台：LAN ping 100 次，丢包率 <2%；首页/API 各 10 次 HTTP200，首页 <3 s；真实浏览器完整加载页面、静态资源；管理模式 5 分钟且屏幕刷新期间可访问；3 轮进入退出；热点/2.4G/5G。
4. 在显示高级设置保存各参数，重新打开、重启读回；默认从明天显示六天；含今天时最多七天；检查无数据、过期、长城市、三位 AQI 及来源/警告组合。拔插 USB 验证低电警告，下次刷屏时更新。
5. 校验天气、历史、月历、日签、待办、行程、图片上传与轮播。通过所有实机验收后才可标记稳定版。回归失败先保留串口和网络时间轴，不继续堆补丁。

## 尚存限制

- 默认关闭扩展来源，不关闭必需短署名；来源授权详见 data-sources.md。NMC/接口盒子和具体维基条目作者归属仍需人工确认。
- 不含今天时七日缓存最多提供六天；不能凭空产生第八日或预报降水概率。无数据不显示虚假值。
- AQI 胶囊在数字正下方，不与三位数横向挤占；语义颜色并非完整法定色谱。低电提示位于仪表板页首，不覆盖照片帧或 QR，USB 插入后需下次刷新才能改变已显示的墨水像素。
- 已有横屏适配不改；全局运行时通用碰撞求解、任意文本语义重复识别、独立照片/真实错误页的所有状态组合未完整实现。主机状态页仅为模拟，现有空状态由各实际页面生成。
- 新字库比基线增长 33,758 B；链接体积和运行 RAM 尚待实际编译。新增诊断接口按需读取，不增加常驻任务；旧 HTTP 管理门控、锁和网络行为仍保留，因此本版并非后台连通性修复。
