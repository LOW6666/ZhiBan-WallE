# 智伴瓦力 (ZhiBan Wall-E)

基于 Edgi-Talk 平台和 ESP32 的智能语音交互机器人项目。

## 项目简介

智伴瓦力是一个集语音交互、视觉识别、运动控制于一体的智能机器人项目。以 Wall-E 为外形，搭载小智语音助手，支持 WiFi 联网、按键唤醒、语音对话等功能。

## 项目结构

| 目录 | 说明 |
|------|------|
| `Edgi_Talk_M55_walle/` | RT-Thread 实时操作系统上的小智语音交互工程（M55 应用核心） |
| `ESP32CAM/` | ESP32-CAM 摄像头模块代码，支持人脸检测 |
| `wall-e/` | Wall-E 机器人运动控制代码（Arduino） |
| `lanya/` | 蓝牙模块代码 |

## 硬件平台

- **主控**: Edgi-Talk 开发板（M33 + M55 双核）
- **视觉**: ESP32-CAM
- **运动**: Wall-E 底盘 + 舵机/电机控制
- **连接**: WiFi 2.4GHz + 蓝牙

## 快速开始

### Edgi_Talk_M55 语音交互工程

> ⚠️ 需要 RT-Thread Studio 2.2.9 或以上版本

1. 使用 RT-Thread Studio 导入 `Edgi_Talk_M55_walle/` 工程
2. 编译并烧录到 Edgi-Talk 开发板
3. 首次使用需配网（AP 模式）并绑定 [小智后台](https://xiaozhi.me/)
4. 按下用户按键开始语音交互

详细说明见 [Edgi_Talk_M55_walle/README_zh.md](Edgi_Talk_M55_walle/README_zh.md)

### ESP32CAM 摄像头

使用 Arduino IDE 打开 `ESP32CAM/ESP32CAM/ESP32CAM.ino`，烧录到 ESP32-CAM 模块。

### Wall-E 运动控制

使用 Arduino IDE 打开 `wall-e/wall-e.ino`，烧录到 Wall-E 主控板。

## 许可证

本项目为开源项目，详见各子模块。

## 致谢

- [小智 AI](https://xiaozhi.me/) — 语音交互平台
- [RT-Thread](https://www.rt-thread.org/) — 实时操作系统
- [Edgi-Talk](https://www.edgi-talk.com/) — 开发平台
