# Windows 一键刷机

1. 从 Release 下载并解压完整发布包。
2. 用 USB 数据线连接设备，运行 `HueLeaf-Flash.bat`。只有一个串口时自动选中，有多个时按提示选择。
3. 选择 Release 附件同名的预编译 ZIP，或打开完整包内的 `firmware/flash-layout.json`。
4. 等待镜像校验、写入、复位和串口检查。

预编译路径会自动准备独立 Python 环境与 esptool 4.13.0。源码 ZIP 需要 ESP-IDF 5.5.4，BAT 会查找 Git 并修复已知的电量标签编译错误。自定义 Git 位置可用 `HUELEAF_GIT` 指定。

日志保存在 `%LOCALAPPDATA%/HueLeafFlasher/logs`。失败时窗口显示 `session.error.txt` 的位置，其中记录失败阶段、首条匹配的编译器错误、以及其他日志路径。刷写使用 0x2000、0x8000、0x10000，保留现有 NVS 和 SD 卡内容。设备刷新屏幕和联网的时机由所刷版本决定。
