<p align="center">
  <img src="assets/suger-rgb-logo.svg" width="460" alt="Suger RGB">
</p>

<h1 align="center">Suger RGB v2.0</h1>

<p align="center">
  把 YOYI / Nightscout 血糖与走势，变成桌上余光一眼看懂的 8×8 像素灯。
</p>

<p align="center">
  <a href="README.md">English</a> · <strong>简体中文</strong>
</p>

<p align="center">
  <a href="https://rgb.sidluo.com/installer/"><strong>⚡ 网页一键安装</strong></a>
  · <a href="https://hiyoyi.com"><strong>☁️ YOYI（免费 Nightscout 替代品）</strong></a>
  · <a href="docs/GUIDE.md"><strong>📖 详细教程</strong></a>
</p>

<p align="center">
  <img src="docs/assets/photos/lit-style-ambient-and-mgdl.jpg" width="880" alt="Suger RGB 2.0 真机点亮实拍：黑色外壳全亮氛围灯模式与白色外壳像素数字 98 模式">
</p>

---

Suger RGB 是一个面向控糖人群的开源低成本桌面血糖提示灯：由一块 **ESP32-C3 Pro Mini**、一块 **8×8 WS2812B 柔性点阵屏（64 颗灯珠）** 和 **3D 打印斜立桌面外壳**组成，核心电子物料在淘宝购买约 **20 元左右**即可搞定。无需编译代码，插上 USB 用浏览器即可一键刷写固件。

在使用 CGM 的时候，往往要等到高血糖或低血糖已经发生才会收到 App 提醒。在多年控糖经历中，“被动”看到血糖数值和走势是非常重要的一环——不打断手头的工作，余光扫一眼桌上的像素灯光，就能更早发现趋势、尽早干预。

> [!TIP]
> ### ☁️ 还没有 Nightscout？推荐搭配作者的另一开源项目 [YOYI](https://hiyoyi.com)
>
> **[YOYI](https://hiyoyi.com)** 100% 兼容 Nightscout 全部 API，可作为 Nightscout 的零成本平替：依托 Cloudflare 免费计划**几分钟一键部署（无需服务器、无需信用卡）**，数据完全由你自己掌控。
>
> 接入 YOYI 后，Suger RGB v2.0 会自动开启 **WebSocket 实时推送**，还支持直接在 YOYI 网页中**远程切换显示样式、开关勿扰/夜间模式、一键亮灯定位与远程暂息**。
>
> **[前往 YOYI →](https://hiyoyi.com)** · **[GitHub 开源仓库 →](https://github.com/sid-luo/nightscout-for-cloudflare)**

> [!IMPORTANT]
> **非医疗设备声明**：Suger RGB 是开源社区 DIY 项目，不由任何公司提供正式支持，也未获批准或受监管用于糖尿病治疗。请勿仅依据本设备灯光做出治疗决策；设备搭建与使用风险由用户自行承担。
>
> **光敏安全提示**：本设备在极低/极高血糖时会触发动态或闪烁灯光。光敏性癫痫、偏头痛患者或对闪光敏感者请谨慎使用，如有不适请立即停止。

---

## 真机实拍

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/photos/enclosure-front-duo.jpg" alt="黑白双色正面实拍">
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/photos/enclosure-rear-details.jpg" alt="黑白双色背面实拍">
    </td>
  </tr>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/photos/enclosure-side-profile.jpg" alt="黑白双色侧面实拍">
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/photos/enclosure-side-front.jpg" alt="侧面与正面组合实拍">
    </td>
  </tr>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/photos/lit-style-digits-mmol.jpg" alt="真机点亮实拍：6.6">
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/photos/lit-style-arrow.jpg" alt="真机点亮实拍：趋势箭头">
    </td>
  </tr>
</table>

---

## 🛒 低成本硬件清单（BOM）

### ⚠️ 避坑提醒：请勿购买 ESP32-C3 Super Mini，请选购 ESP32-C3 Pro Mini

> [!WARNING]
> **请勿购买或使用 ESP32-C3 Super Mini（常见黑色短板）制作本项目。** 实测该型号普遍存在 Wi-Fi 信号极弱、搜不到配网热点或频繁掉线的问题，即使固件刷写成功也难以稳定联网。
>
> **请认准蓝色 PCB 的 ESP32-C3 Pro Mini（16P 带陶瓷天线与外接天线座）**，本项目的稳定联网与外壳卡槽均基于此板设计。

| 部件 | 规格要求 | 参考成本 |
| --- | --- | --- |
| **主控板** | **ESP32-C3 Pro Mini**（蓝色 16P 板，4 MB Flash） | 十元左右 |
| **LED 点阵** | **WS2812B 8×8 柔性点阵屏**（5V，64 颗 5050 灯珠，带 JST-SM 3Pin 黑色接头） | 十元左右 |
| **3D 打印外壳** | **需准备白色 + 黑色（或深色）两种耗材**（详见下方打印说明） | 自打成本极低 |
| **线材与电源** | 支持**数据传输**的 USB-C 线（刷机用）+ 5V / 2A USB 充电头 | 利用家中闲置即可 |
| **网络与数据源** | 2.4 GHz Wi-Fi + [YOYI](https://hiyoyi.com)（免费 Nightscout 替代品）或 Nightscout | 免费 |

*在淘宝购买以上核心电子料合计约 **20 元左右**即可配齐（下方为款式参考，注意看清选项）：*

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/hardware/bom-ws2812b-8x8-panel.jpg" alt="WS2812B 8x8 柔性点阵屏低价选购参考">
      <br><sub>① 8×8 WS2812B 柔性点阵屏（自带 JST-SM 3Pin 黑色插头）</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/hardware/bom-esp32-c3-pro-mini.jpg" alt="ESP32-C3 Pro Mini 蓝色 16P 开发板低价选购参考">
      <br><sub>② ESP32-C3 Pro Mini（注意选中蓝色 16P Pro Mini，别选黑色 SuperMini）</sub>
    </td>
  </tr>
</table>

<details>
<summary>查看 ESP32-C3 Pro Mini 主板正反面实物对照图</summary>

<p align="center">
  <img src="docs/assets/hardware/esp32-c3-pro-mini-front-back.png" width="680" alt="ESP32-C3 Pro Mini 正反面实拍">
  <br><sub>左侧为正面（含 BOOT / RST 按键与陶瓷天线），右侧为背面焊盘</sub>
</p>

</details>

---

## ✨ v2.0 核心功能

### 1. 三种常显样式（短按底座按键秒切）

常亮模式下，**短按底座实体功能键 (BOOT)** 即可在以下 3 种样式间循环切换并自动保存：

| 样式 | 说明 |
| --- | --- |
| **智能像素数字**（默认） | 直接在 8×8 矩阵上清晰显示当前血糖读数；短数值静态错落显示，较宽数值自动无拖影慢速滚动；支持 `mmol/L`、`mg/dL` 或自动跟随云端单位 |
| **极简趋势大箭头** | 居中 6×6 大箭头直指当前走势（`→` / `↗` / `↑` / `↘` / `↓`），平稳时静谧柔和，上升或下降时自带对应方向的流动波纹 |
| **全亮氛围灯** | 整屏 8×8 柔和泛光，平稳时纯色常亮，上升时向上柔和波浪推进，下降时向下流动提示 |

### 2. 五段血糖颜色与紧急报警

无论处于哪种显示样式（包含夜间勿扰），颜色均统一对应以下 5 个血糖区间：

| 血糖（mmol/L） | 血糖（mg/dL） | 灯光颜色 | 状态含义 |
| ---: | ---: | --- | --- |
| `< 3.5` | `< 63` | 🟣 紫色 | 严重偏低 |
| `3.5–<4.4` | `63–79` | 🔵 蓝色 | 偏低 |
| `4.4–<8.5` | `80–152` | 🟢 绿色 | 正常平稳 |
| `8.5–<10.0` | `153–179` | 🟠 橙色 | 偏高 |
| `≥ 10.0` | `≥ 180` | 🔴 红色 | 高血糖 |

- **低血糖紧急报警**（`< 3.3 mmol/L` / `< 60 mg/dL`）：触发强烈的**紫色双脉冲心跳闪烁**，第一时间提醒补糖复测。
- **高血糖紧急报警**（`≥ 15.0 mmol/L` / `≥ 270 mg/dL`）：整屏、箭头或数字切换为醒目的 **45° 彩虹极光流光**，提醒尽快处理。
- **数据超时提示**（超过 10 分钟未收到有效新数据）：整屏柔和**白光慢呼吸**，提示检查 CGM 或网络。
- **配网状态**：低亮度白点追逐。

### 3. 勿扰模式、夜间模式与按键交互

在配网页（或 YOYI 网页端）可随时开启**勿扰模式**：

- **正常黑屏待机**：血糖处于安全范围时完全熄屏不打扰；仅在**低血糖（`< 3.9 mmol/L` / `< 70 mg/dL`）**或**高血糖（`≥ 10.0 mmol/L` / `≥ 180 mg/dL`）**时自动亮灯提醒。
- **夜间勿扰**（默认 `22:30–07:30`）：夜间高/低血糖自动切换为**醒目整屏纯色**，半夜睁眼即使不戴眼镜、离得远，也能一眼看清大概高低。

| 按键操作（底座功能键 / BOOT） | 常亮模式 | 勿扰模式 |
| --- | --- | --- |
| **短按一下** | 循环切换 3 种显示样式并记住 | 报警亮灯时临时暂息（默认白天 15 分钟 / 夜间 30 分钟）；黑屏时点亮查看 1 分钟 |
| **长按 5 秒** | 进入手机配网模式（白点追逐） | 进入手机配网模式（白点追逐） |
| **配网状态下再长按 5 秒** | 清除已保存的 Wi-Fi 与云端连接（保留个人显示偏好） | 同左 |

---

## 🔌 极简三线焊接（连线示意图 + 实拍）

仅需将 8×8 点阵屏 **输入端（`DIN` 侧）** 的 3 根线（或配套 JST-SM 3Pin 黑色插头）焊接到 ESP32-C3 Pro Mini 的 3 个焊盘即可：

<p align="center">
  <img src="docs/assets/hardware/pro-mini-jst-sm-wiring.png" width="760" alt="ESP32-C3 Pro Mini 与 JST-SM 3Pin 接口接线示意图（背面视角、USB 朝上）">
</p>

> 接线示意图为**主板背面视角，USB 接口朝上**。不同批次线色可能略有差异，请以灯板 `5V / DIN / GND` 丝印为准，**数据线务必接输入端 `DIN`，不要接输出端 `DOUT`**。

```text
ESP32-C3 Pro Mini          WS2812B 8×8 点阵 (JST-SM 3Pin 输入端)

5V    -------------------- 红线 · 5V（电源正极）
GPIO4 -------------------> 绿线 · DIN（数据信号）
GND   -------------------- 白线 · GND（电源负极）
```

**主板实际焊接走线实拍参考（红 `5V` · 白 `GND` · 绿 `GPIO4`）：**

<p align="center">
  <img src="docs/assets/hardware/pro-mini-wiring-real.jpg" width="620" alt="ESP32-C3 Pro Mini 实际焊接三根线实拍近照">
</p>

---

## 🖨️ 3D 打印桌面外壳（必看：双色耗材说明）

外壳采用纯 3D 打印卡扣结构（免螺丝、免胶水、免外购亚克力板），提供**拓竹直打 `.3mf`**（已预设参数）与**通用 `.stl`** 两套文件：

- **拓竹直打 `.3mf`**：[全套 5 件双盘工程](docs/models/matrix8x8-enclosure/bambu-3mf/all-5-parts-dual-plate.3mf) · [黑色 4 件套](docs/models/matrix8x8-enclosure/bambu-3mf/black-4-parts.3mf) · [白色 4 件套](docs/models/matrix8x8-enclosure/bambu-3mf/white-4-parts.3mf) · [白色透光板单件](docs/models/matrix8x8-enclosure/bambu-3mf/single-parts/03-diffuser-white.3mf) · [黑色栅格单件](docs/models/matrix8x8-enclosure/bambu-3mf/single-parts/02-light-grid-black.3mf)
- **全部文件（含小热床分件与通用 STL）**：**[进入 3D 外壳模型目录与打印说明 →](docs/models/matrix8x8-enclosure/README.md)**

> [!IMPORTANT]
> ### 🎨 打印前必看：必须准备「白色 + 黑色（或深色）」两种颜色耗材！
>
> 无论你想制作**白色外壳**还是**黑色外壳**，以下两个光学核心零件的颜色都**不可互换**：
> 1. **正面透光板（柔光片）必须是白色耗材**：才能均匀柔和地透出灯光；
> 2. **内部 8×8 防串光栅格必须是黑色或深色耗材**：才能严密遮挡相邻灯珠，避免像素串光糊成一片。
>
> 因此：
> - **制作白色版**：外壳主体、背板、按键顶盖、**透光板**使用**白色**耗材，但**8×8 栅格**必须换成**黑色（或深色）**耗材单独打印；
> - **制作黑色版**：外壳主体、背板、按键顶盖、**8×8 栅格**使用**黑色**耗材，但**透光板**必须换成**白色**耗材单独打印。

<p align="center">
  <img src="docs/assets/printing/pei-baffle-and-diffuser.jpg" width="760" alt="金色 PEI 纹理板上黑色 8x8 防串光栅格与白色透光板实物对比">
  <br><sub>核心光学双件实拍：左为黑色 8×8 防串光栅格，右为白色柔光透光板（左上角为组装后的成品点亮效果）</sub>
</p>

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/printing/bambu-plate-white.jpg" alt="拓竹 Bambu Studio 白色件切片排版（含白色透光板）">
      <br><sub>拓竹 3MF 白色耗材盘：白壳主体 + 盖板 + <b>白色透光板</b></sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/printing/bambu-plate-black.jpg" alt="拓竹 Bambu Studio 黑色件切片排版（含黑色 8x8 栅格）">
      <br><sub>拓竹 3MF 黑色耗材盘：黑壳主体 + 盖板 + <b>黑色 8×8 栅格</b></sub>
    </td>
  </tr>
</table>

---

## 🚀 5 步快速上手

1. **接好三根线**：先断电，按上方接线示意图与焊接实拍焊好 `5V`、`GND`、`GPIO4 → DIN`。
2. **网页一键刷固件**：用支持数据传输的 USB-C 线将 ESP32-C3 Pro Mini 接上电脑，使用桌面版 Chrome、Edge 或最新版 Firefox 打开 **[Suger RGB 网页安装器](https://rgb.sidluo.com/installer/)**，点击“连接设备并安装”并选择对应串口。
3. **连接配网热点**：刷写完成后灯光会显示低亮度白点追逐，用手机连接无密码 Wi-Fi 热点 `Suger-RGB-XXXX`（如未自动弹出页面，浏览器打开 `http://192.168.4.1/`）。
4. **填写 Wi-Fi 与数据源**：输入 2.4 GHz Wi-Fi 与你的 **YOYI** 或 **Nightscout** 地址（启用隐私模式或 YOYI 远程控灯时直接粘贴带 `?token=` 的专用链接），点击“验证连接”确认读到真实血糖后点击“保存并重启”。
5. **装壳上桌**：将 8×8 软灯板、黑色栅格、白色透光板与主板装入 3D 打印外壳，插上 5V 电源即可自动亮灯工作！

> 刷机遇到串口不显示或驱动问题，请参阅 **[网页安装与刷写排查](docs/INSTALL.md)**；完整配网说明与常见问题请参阅 **[详细使用教程](docs/GUIDE.md)**。

---

## 📚 相关文档与链接

- [网页一键安装器 (v2.0.0)](https://rgb.sidluo.com/installer/)
- [YOYI（免费 Nightscout 替代品）](https://hiyoyi.com)
- [3D 打印外壳文件与打印说明](docs/models/matrix8x8-enclosure/README.md)
- [详细使用教程](docs/GUIDE.md)
- [网页安装、手动烧录与源码编译](docs/INSTALL.md)

---

## 📄 开源协议与致谢

Suger RGB 固件与文档按 [GNU GPL v3.0 或更高版本](LICENSE) 开源发布。部分灯效思路参考并改编自 MIT 许可的 [WLED v0.14.4](https://github.com/wled/WLED/tree/v0.14.4)，完整第三方声明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。

感谢 [Nightscout](https://nightscout.github.io/) 社区、WLED 项目以及所有支持和分享开源控糖工具的朋友。
