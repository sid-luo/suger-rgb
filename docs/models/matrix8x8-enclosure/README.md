# Suger RGB 2.0 · 8×8 桌面方灯 3D 打印外壳

[English](README.en.md) · [返回项目首页](../../../README.zh-CN.md)

适配 `80×80 mm` 柔性 WS2812B 8×8 点阵屏 + `ESP32-C3 Pro Mini`。纯 3D 打印卡扣结构，免螺丝、免胶水、免外购亚克力柔光板。

<p align="center">
  <img src="../../assets/photos/enclosure-front-duo.jpg" width="680" alt="黑白双色 3D 打印外壳实拍">
</p>

## 耗材配色要求（必看）

无论做白色还是黑色机身，**必须准备白色 + 黑色（或深色）两种耗材**：
- **透光板（`03-diffuser-white`）必须用白色耗材**（`0.8 mm` 厚度）
- **隔光格栅（`02-light-grid-black`）必须用黑色或深色耗材**（防止相邻像素串光）

- **做黑色版**：用黑色打 [`black-4-parts.3mf`](bambu-3mf/black-4-parts.3mf) + 用白色补打 [`03-diffuser-white.3mf`](bambu-3mf/single-parts/03-diffuser-white.3mf)（或直接打开双盘工程 [`all-5-parts-dual-plate.3mf`](bambu-3mf/all-5-parts-dual-plate.3mf)）
- **做白色版**：用白色打 [`white-4-parts.3mf`](bambu-3mf/white-4-parts.3mf) + 用黑色补打 [`02-light-grid-black.3mf`](bambu-3mf/single-parts/02-light-grid-black.3mf)

<p align="center">
  <img src="../../assets/printing/pei-baffle-and-diffuser.jpg" width="680" alt="PEI 板上的黑色 8x8 栅格与白色透光板">
</p>

## 文件下载

### 拓竹直打版（`bambu-3mf/`，已预设参数）

| 文件 | 说明 |
| --- | --- |
| [`all-5-parts-dual-plate.3mf`](bambu-3mf/all-5-parts-dual-plate.3mf) | 全套 5 件黑白双盘总工程（盘 1 黑 4 件 + 盘 2 白透光板） |
| [`black-4-parts.3mf`](bambu-3mf/black-4-parts.3mf) | 黑色 4 件套（机身 + 格栅 + 背板 + 按键盖，不含透光板） |
| [`white-4-parts.3mf`](bambu-3mf/white-4-parts.3mf) | 白色 4 件套（机身 + 透光板 + 背板 + 按键盖，不含格栅） |

<details>
<summary>单件分开打印（适合 A1 mini 等小热床或单件补打）</summary>

- [`01-body-frame-tree-support.3mf`](bambu-3mf/single-parts/01-body-frame-tree-support.3mf) — 主体机身（含树状支撑）
- [`02-light-grid-black.3mf`](bambu-3mf/single-parts/02-light-grid-black.3mf) — 8×8 隔光格栅（建议黑色，无支撑）
- [`03-diffuser-white.3mf`](bambu-3mf/single-parts/03-diffuser-white.3mf) — 柔光透光板（必须白色，无支撑）
- [`04-rear-clamp-plate.3mf`](bambu-3mf/single-parts/04-rear-clamp-plate.3mf) — 屏幕夹紧背板（无支撑）
- [`05-top-button-cover.3mf`](bambu-3mf/single-parts/05-top-button-cover.3mf) — 底座按键顶盖（无支撑）

</details>

### 通用打印机版（`stl/`，已摆正贴床姿态）

| 文件 | 说明 |
| --- | --- |
| [`all-5-parts.stl`](stl/all-5-parts.stl) | 全套 5 件合集 |
| [`black-4-parts.stl`](stl/black-4-parts.stl) | 黑色 4 件套（含格栅，不含透光板） |
| [`white-4-parts.stl`](stl/white-4-parts.stl) | 白色 4 件套（含透光板，不含格栅） |

<details>
<summary>独立单件 STL（小热床或分色打印）</summary>

- [`01-body-frame-tree-support.stl`](stl/single-parts/01-body-frame-tree-support.stl) — 主体机身（**需开启树状支撑，仅打印板上**）
- [`02-light-grid-black.stl`](stl/single-parts/02-light-grid-black.stl) — 8×8 隔光格栅（建议黑色，无支撑）
- [`03-diffuser-white.stl`](stl/single-parts/03-diffuser-white.stl) — 柔光透光板（必须白色，无支撑）
- [`04-rear-clamp-plate.stl`](stl/single-parts/04-rear-clamp-plate.stl) — 屏幕夹紧背板（无支撑）
- [`05-top-button-cover.stl`](stl/single-parts/05-top-button-cover.stl) — 底座按键顶盖（无支撑）

</details>

## 推荐打印参数（非拓竹切片）

- **耗材**：PLA / PLA+，纹理 PEI 热床板
- **参数**：`0.20 mm` 层高，`3` 圈壁厚，`20%` 陀螺仪（Gyroid）填充，无需 Brim
- **支撑**：**仅主体机身**开启树状支撑（仅打印板上），其余 4 件均为 0 支撑

## 组装顺序

1. 拆除主体机身底部的少量树状支撑。
2. 机头内从前到后依次放入：**白色透光板 → 黑色隔光格栅 → 8×8 软灯板**（排线朝下穿入底座），插入并扣紧背板。
3. 将焊好线的 ESP32-C3 Pro Mini 的 USB-C 口对准后壁开孔放入底座，最后扣紧底座按键顶盖即可。
