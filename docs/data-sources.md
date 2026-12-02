# 数据来源与署名 · 核查日期 2026-12-01

| 来源 | 依据及链接 | 屏幕/后台处理 | 待确认事项 |
|---|---|---|---|
| Open-Meteo 天气、行程 | [官方 Licence](https://open-meteo.com/en/license)，[项目说明](https://github.com/open-meteo/open-meteo#data-sources)，数据 CC BY 4.0；服务免费端点非商业条件与数据许可证不同 | 必要短署名 Open-Meteo 始终可见；后台有链接、许可及单位换算/摘要说明 | 商业使用需确认 API 服务计划和具体底层来源；物理屏不能点链接，后台补足链接 |
| CAMS 空气质量 | [Open-Meteo Air Quality API](https://open-meteo.com/en/docs/air-quality-api) 要求明确归属 CAMS 与 Open-Meteo；[Copernicus 产品许可](https://ads.atmosphere.copernicus.eu/licences/licence-to-use-copernicus-products) | 必要短署名 Open-Meteo · CAMS，后台详细链接 | 确认实际采用的 CAMS 产品、年份、是否需要更完整的原始数据署名 |
| 中央气象台 | [网站声明](https://m.nmc.cn/publish/cms/view/722665831f0a4e98800c41e691444963.html) 对商业使用与修改再发布有限制 | 中文短署名始终保留；后台声明链接 | 未取得书面授权，不能推定允许商业分发或修改再发布 |
| 中文维基百科 | [Wikimedia 使用条款](https://foundation.wikimedia.org/wiki/Policy:Terms_of_Use)；通常 CC BY-SA 4.0（个别内容例外），需作者归属、许可及变更说明 | 物理屏短署名，后台条款链接 | 旧历史缓存未保存具体文章 URL/修订 ID/作者，现有短署名不等于完整合规；逐条补足后再公开发布 |
| 接口盒子 | [历史今天 API 说明](https://www.apihz.cn/api/zicitoday.html) | 保留短署名和后台链接 | API 可调用不等于允许再分发；上游内容授权不明 |
| 日签 | QUOTES.TSV 用户导入及内置书名、作者、链接 | 保留书名、作者，网址留后台/原文件 | 用户导入的许可由用户确认；公版原文不意味着现代中文译文公版 |
| 农历 | [lunar-javascript](https://github.com/6tail/lunar-javascript)；随包 LUNAR-LICENSE.txt | MIT 许可保留在项目中 | 数据内容及派生表适用情况仍需维护者确认 |
| 字体/地名 | NOTICE.md 与随包 OFL、MIT、WTFPL | 保留原许可与署名 | 不分发字体源文件 |

## AQI 标准

Open-Meteo 接口取 us_aqi，NMC 接口取 aqi，不转换为对方标准。依据 [AirNow AQI Basics](https://www.airnow.gov/aqi/aqi-basics/) 与 [中国生态环境部 HJ 633—2026](https://www.mee.gov.cn/ywgz/fgbz/bz/bzwb/jcffbz/202602/t20260225_1144441.shtml)。屏幕用 0–50 优、51–100 良、101–150 轻度、151–200 中度、201–300 重度、>300 严重作为简短展示标签，US AQI 的健康描述与中国标准并不完全相同，不能据此推算污染物浓度；后台显示标准。六色屏不具备橙紫等所有标准色，因此颜色为界面语义映射而非标准色图例。

**设计取舍：默认关闭扩展来源显示，不关闭必要署名。** 页面简洁与合规冲突时以合规为先；没有证实单独后台署名足够，故保守保留可见短署名。本报告不是授权意见，尚待人工确认的内容不能视为已取得许可。
