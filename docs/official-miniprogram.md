# OSPTEK 官方小程序兼容性核查（2026-12-14）

上游项目 2026-12-04 更新明确新增 `examples/hueleaf_base_demo`，官方说明目前提供预编译固件。微信搜索「鱼鹰开源」，使用彩叶 HueLeaf 页面，BLE 用于设备发现与 Wi-Fi 配置，传图和图库走同一路由器的局域网。

- [上游项目及发布说明](https://github.com/osptek/devkit-hueleaf_base)
- [官方演示用户手册](https://github.com/osptek/devkit-hueleaf_base/blob/main/examples/hueleaf_base_demo/README.md)

手册说明三种颜色格式：六色、真彩（两次刷屏）、全彩（单张数据约 507 KB），另有 FAT32 图库、缩略图、播放框。尚不能从这些描述确定色数、每一相位墨色映射及 LUT 电压时序，也不能确认与社区版 `otp6-v1` 的帧契约相容。

本版未加入 BLE 广播、GATT 服务或官方协议模拟，未复制官方二进制或更改刷新寄存器。官方固件是完整合并镜像，不可作为社区版插件写入；试用需先备份当前完整 Flash 和 TF 卡。后续移植需获得授权公开的 BLE UUID、特征值及配网状态机、局域网请求协议/数据格式、图库约定和对应多相位驱动；分块处理大帧，复用现有上传互斥、Wi-Fi lease、低电及休眠策略，目标编译和硬件验证后再标为支持。不能用单纯 BLE 广播或把 6 色重复刷新称为官方真彩兼容。

用户提供的 Codex 线程 URI 未能在本环境读取；上述结论依据独立取得的官方公开说明。
