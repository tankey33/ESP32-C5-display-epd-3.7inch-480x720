# HueLeaf Base v2026.12.14.4 · 周年倒计时与假期数据

以 v2026.12.14.3 候选源码为基础。保持三种照片模式、原厂 OTP 驱动、现有网络/按键及 4 MB 分区。此为源码候选，不含预编译 BIN。

## 看板

480×720 竖屏：84px 标题栏，日期与星期同一行、统计右对齐；六项时每行106px，少于六项均匀分布。名称 x44，分类条 x20、宽10，右列固定 x460，进度条 x44–460、高14。周年和年龄按目标年份减原始年份计算；自动按名称“生日”识别年龄，也可明确选择年龄/周年；法定假期显示官方放假天数，跨年日期带年份。取消近似周/月描述。分类颜色、紧迫度延续 .3；当天高亮黑底白字默认开启，分组默认关，分组标题占用行间空间时行高相应压缩。字体复用点阵，Web 使用系统字体近似同版式，不保证像素级一致。

进度：窗口内 `clamp((lead-days)/lead,0,1)`；当天100%，期外虚线空槽；恰好进入窗口的 0% 用8px起点色标。按原有选择优先级保留置顶与今日，显示数量受6行限制。

## 假期数据和同步

| 参数 | 默认 |
|---|---|
| 假期/周末/生日/工资/自定义提醒 | 30/5/30/7/14 天 |
| 数据源 | `https://raw.githubusercontent.com/NateScarlet/holiday-cn/master/{YEAR}.json`，`https://cdn.jsdelivr.net/gh/NateScarlet/holiday-cn@master/{YEAR}.json` |
| 配置 | 1–3个 HTTPS 模板，最长192字节，含 `{YEAR}`；不关闭证书校验；不跟随重定向 |
| 请求 | 9s 超时设置，单源最多2次；受现有同步批次60s预算约束，未新增常驻无线任务 |
| 数据大小 | 单年度 HTTP 响应不超过8191字节，完整读取后释放 TLS 再解析；深度≤8、最多100个日条目。非流式 JSON 解析 |
| 同步 | 开机/跨日/每日现有联网窗口，成功后当日跳过；失败1h/6h/24h，手动只同步假期 |
| 缓存 | FAT32 `JYYYY.JSN`（8.3 文件名），版本2，起止日期、调休、来源、获取时间、FNV 内容指纹；最近校验及退避存 NVS `sync/hol_checked`、`sync/hol_retry` |
| 时间 | 现有北京时间 UTC+8，RTC 有效时允许离线计算，联网尝试 SNTP；无有效时间显示未同步 |
| 降级 | 校验通过的缓存→2026/27 已公布公告内置数据→2025–2099 节日日期预估，不给未公布年份编造假期天数 |

解析校验日期、年份（允许元旦跨年）、名称、连续段长度1–15、重复日期、调休、节日日期合理范围。合并国庆中秋连续假期支持。HTTP 404 或零长度响应视为未发布；次年未发布并且其他来源没有实质错误时允许本次成功。无变化不重写缓存、无须刷屏。来源变更会更新元数据，显示内容无变化不触发刷屏。FNV 仅用于发现内容变化或意外损坏，不是数字签名；合法但虚假的数据仍可能通过结构检查，因此默认采用可信数据源。

已发布公告来源：[2026年通知](https://www.beijing.gov.cn/cs/gncs/zcwj/202603/t20260327_4568275.html)，[2027年通知](https://www.xinhuanet.com/politics/20261105/378198bc10ba4d1b83837c64fef5d28b/c.html)。节日估计使用仓库既有 lunar-js 离线生成节日日期表，`node tools/make_holiday_estimates.js` 可重新生成，不含预计放假天数。

后台「倒计时→同步与数据」查看年度列表、日期范围、天数、调休、来源、同步状态；「高级·假期数据源」修改或恢复默认，再保存。无需改动前端外部依赖；jsDelivr 仅是年度数据备用地址，不加载网页脚本。旧 COUNT.JSN 项目原样保留；旧 HYYYY.JSN 只有首日，无法证明放假总天数，保留原文件但不作为新完整假期缓存使用。

## 示例（2026-12-14）

| 事项 | 日期 | 天数 | 附加说明 |
|---|---|---:|---|
| 周末 | 2026-12-19 | 5 | 自然周六 |
| 元旦 | 2027-01-01 | 18 | 放假3天 |
| 春节 | 2027-02-05 | 53 | 放假9天 |
| 清明节 | 2027-04-03 | 110 | 放假3天 |


## 改动范围

- `source/main/dashboard/`：`countdown_theme.h`、`dashboard_draw.c`、`page_data.c/h`、新增 `holiday_schedule.h` 与 `holiday_estimates.h`。
- `source/main/net_sync/net_sync.c`：复用异步任务，独立假期同步、每日检查、失败退避。
- `source/main/web_server/web_server.c`、`www/index.html`、`app.css`、`app.js`：预览、周年/年龄字段、假期详情及同步。`eink_pipeline.js` 与 `eink_worker.js` 更新共享主题/缓存版本，照片算法不变。
- `tools/display-theme.json`、`tools/make_holiday_estimates.js`、`tests/countdown_test.py`、`tests/countdown_browser_test.py`、`tests/layout_check.inc`、`tests/package_firmware.py`、`source/CMakeLists.txt`、`Flash-Firmware.ps1`、README/CHANGELOG/RELEASE/BUILD-REPORT 与预览。

## 已知限制

- [构建与验证报告](../BUILD-REPORT.md)：主机测试通过，不等于 ESP-IDF 目标编译；工具链缺失，无 BIN。
- 当前 RTC/SNTP 策略保留，时区固定 UTC+8，未增加全局时区可配置功能。HTTPS 读取为有界缓冲而非流式 JSON；实际 TLS/低内存/超时须上板测试。现有同步批次的总时限可能提前截断备用请求。
- 日期预估为节日本日而非官方放假首日。只在取得完整官方公告数据后才显示放假天数。
- 官方微信小程序功能经核查确认存在，但尚无公开可核验协议及波形移植材料，本版不声称兼容。详见 [官方小程序核查](official-miniprogram.md)。

## 网页预览

截图使用虚构事项。[手机预览](preview/web/countdown-holidays-375.png) · [桌面预览](preview/web/countdown-holidays-1280.png)。
