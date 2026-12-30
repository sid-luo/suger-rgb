<p align="center">
  <img src="assets/suger-rgb-logo.svg" width="460" alt="Suger RGB">
</p>

<h1 align="center">Suger RGB v2.0</h1>

<p align="center">
  Turn YOYI / Nightscout glucose and trend data into an 8×8 pixel desk lamp you can read at a glance.
</p>

<p align="center">
  <strong>English</strong> · <a href="README.zh-CN.md">简体中文</a>
</p>

<p align="center">
  <a href="https://rgb.sidluo.com/installer/"><strong>⚡ Web Installer</strong></a>
  · <a href="https://hiyoyi.com"><strong>☁️ YOYI (Free Nightscout Alternative)</strong></a>
  · <a href="docs/GUIDE.en.md"><strong>📖 Full Guide</strong></a>
</p>

<p align="center">
  <img src="docs/assets/photos/lit-style-ambient-and-mgdl.jpg" width="880" alt="Suger RGB 2.0 real hardware photo: black enclosure in Full Ambient mode and white enclosure in Smart Pixel Digits mode (98 mg/dL)">
</p>

---

Suger RGB is an open-source, ultra-low-cost desktop glucose indicator lamp built with an **ESP32-C3 Pro Mini**, an **8×8 WS2812B flexible LED matrix (64 pixels)**, and a **3D-printed tilted desk enclosure**. You can source all core electronics for **under $10**, and flash the firmware right from your browser—no IDE or coding required.

With a CGM app, alerts often arrive only after glucose has already gone too high or too low. From years of managing diabetes, “passively” noticing glucose levels and trends makes a huge difference: catching a shift out of the corner of your eye on your desk lets you intervene early before a spike or crash happens.

> [!TIP]
> ### ☁️ No Nightscout yet? Pair it with [YOYI](https://hiyoyi.com)
>
> **[YOYI](https://hiyoyi.com)** is another open-source project by the same author—100% compatible with Nightscout APIs as a drop-in replacement. Deploy it in minutes on Cloudflare's free tier (**no server, no credit card, full ownership of your data**).
>
> When connected to YOYI, Suger RGB v2.0 automatically upgrades to a **real-time WebSocket link**, unlocking **remote display-style switching, Do Not Disturb / Night Mode control, lamp identification, and remote snooze** right from the web.
>
> **[Visit YOYI →](https://hiyoyi.com)** · **[GitHub Repository →](https://github.com/sid-luo/nightscout-for-cloudflare)**

> [!IMPORTANT]
> **Not a medical device**: Suger RGB is a community-driven open-source DIY project. It is not supported by any company and is not approved or regulated for diabetes therapy. Never make treatment decisions based solely on this lamp; you are responsible for building and using it at your own risk.
>
> **Photosensitivity notice**: This lamp produces dynamic or flashing light during urgent low/high glucose alerts. If you have photosensitive epilepsy, migraines, or light sensitivity, use with caution and stop immediately if you feel unwell.

---

## Hardware Photos

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/photos/enclosure-front-duo.jpg" alt="Front view of white and black enclosures">
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/photos/enclosure-rear-details.jpg" alt="Rear view of white and black enclosures">
    </td>
  </tr>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/photos/enclosure-side-profile.jpg" alt="Side profile of white and black enclosures">
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/photos/enclosure-side-front.jpg" alt="Side and front view">
    </td>
  </tr>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/photos/lit-style-digits-mmol.jpg" alt="Lit photo: glucose digits">
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/photos/lit-style-arrow.jpg" alt="Lit photo: trend arrow">
    </td>
  </tr>
</table>

---

## 🛒 Low-Cost Bill of Materials (BOM)

### ⚠️ IMPORTANT: Do NOT Buy ESP32-C3 Super Mini — Use ESP32-C3 Pro Mini

> [!WARNING]
> **Do not buy or use an ESP32-C3 Super Mini (typically the short black board) for this project.** In testing, Super Mini boards frequently suffer from weak Wi-Fi, an undiscoverable setup hotspot, or failed connections even after a successful flash.
>
> **Choose the blue 16-pin ESP32-C3 Pro Mini (with ceramic antenna & external antenna pad).** Both firmware reliability and the enclosure fit are built around this board.

| Part | Specification | Est. Cost |
| --- | --- | --- |
| **Controller** | **ESP32-C3 Pro Mini** (blue 16-pin board, 4 MB Flash) | A few dollars |
| **LED Matrix** | **WS2812B 8×8 flexible LED matrix** (5V, 64× 5050 pixels, with JST-SM 3-pin black connector) | A few dollars |
| **3D Enclosure** | **Requires 2 filament colors: White + Black (or dark)** — see print guide below | Minimal filament cost |
| **Cable & Power** | USB-C **data** cable (for flashing) + 5V / 2A USB power adapter | Any spare charger |
| **Network & Data** | 2.4 GHz Wi-Fi + [YOYI](https://hiyoyi.com) (free Nightscout alternative) or Nightscout | Free |

*Both core electronics parts can easily be sourced for **under $10 total** on AliExpress—make sure to pick the exact variants below:*

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/hardware/bom-ws2812b-8x8-panel.jpg" alt="Affordable 8x8 WS2812B flexible matrix panel reference">
      <br><sub>1. 8×8 WS2812B flexible LED matrix (with JST-SM 3-pin black connector)</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/hardware/bom-esp32-c3-pro-mini.jpg" alt="Affordable ESP32-C3 Pro Mini blue 16P board reference">
      <br><sub>2. ESP32-C3 Pro Mini (select the blue 16P Pro Mini, not the black SuperMini)</sub>
    </td>
  </tr>
</table>

<details>
<summary>View ESP32-C3 Pro Mini front &amp; back reference photo</summary>

<p align="center">
  <img src="docs/assets/hardware/esp32-c3-pro-mini-front-back.png" width="680" alt="ESP32-C3 Pro Mini front and back photo">
  <br><sub>Front on the left (BOOT / RST buttons &amp; ceramic antenna), back solder pads on the right</sub>
</p>

</details>

---

## ✨ What's New in v2.0

### 1. Three Always-On Display Styles (One-Click Switch)

In always-on mode, **short-press the rear function button (BOOT)** to cycle between 3 built-in styles (automatically saved):

| Style | Description |
| --- | --- |
| **Smart Pixel Digits** *(Default)* | Displays the exact glucose reading on the 8×8 matrix—crisp static layout for short numbers and blur-free smooth scroll for wider values. Supports `mmol/L`, `mg/dL`, or auto-detection from YOYI / Nightscout |
| **Minimal Trend Arrow** | Centered 6×6 trend arrow (`→` / `↗` / `↑` / `↘` / `↓`): calm when steady, with directional flowing waves when rising or falling |
| **Full Ambient Lamp** | Soft 8×8 ambient glow: solid color when steady, upward brightness wave when rising, and downward chase when falling |

### 2. Five Glucose Color Zones & Emergency Alerts

Every display style (including Night DND) maps glucose to the same 5 color ranges:

| mmol/L | mg/dL | Color | Meaning |
| ---: | ---: | --- | --- |
| `< 3.5` | `< 63` | 🟣 Purple | Urgent Low |
| `3.5–<4.4` | `63–79` | 🔵 Blue | Low |
| `4.4–<8.5` | `80–152` | 🟢 Green | In Range |
| `8.5–<10.0` | `153–179` | 🟠 Orange | Elevated |
| `≥ 10.0` | `≥ 180` | 🔴 Red | High |

- **Urgent Low Alert** (`< 3.3 mmol/L` / `< 60 mg/dL`): intense **purple double-pulse heartbeat flash** to break through room lighting immediately.
- **Urgent High Alert** (`≥ 15.0 mmol/L` / `≥ 270 mg/dL`): vivid **45° rainbow aurora flow** across the panel, arrow, or digits.
- **Stale Data** (no valid reading for 10+ minutes): soft **white breathing** to prompt checking your CGM or Wi-Fi.
- **Setup Mode**: low-brightness white chasing dot.

### 3. Do Not Disturb, Night Mode & Button Controls

Enable **Do Not Disturb** from the phone setup page (or remotely via YOYI):

- **Dark when in range**: stays completely off during normal readings and lights up automatically only for **low (`< 3.9 mmol/L` / `< 70 mg/dL`)** or **high (`≥ 10.0 mmol/L` / `≥ 180 mg/dL`)** glucose.
- **Night DND** *(default `22:30–07:30`)*: switches high/low alerts to a **vivid full-panel solid color** so you can tell your general range at a glance from a distance—even without glasses in the dark.

| Function Button (BOOT) Action | Always-On Mode | Do Not Disturb Mode |
| --- | --- | --- |
| **Short press** | Cycle through the 3 display styles & save | Snooze an active alert (default 15 min day / 30 min night), or peek for 1 min when dark |
| **Hold 5 seconds** | Enter phone setup mode (white chasing dot) | Enter phone setup mode (white chasing dot) |
| **Hold 5 seconds again in setup** | Clear saved Wi-Fi & cloud URL (keeps display preferences) | Same as left |

---

## 🔌 Simple 3-Wire Soldering (Diagram + Real Photo)

Connect the 3 wires from the **input side (`DIN`)** of the 8×8 matrix (or its matching JST-SM 3-pin black pigtail) to the ESP32-C3 Pro Mini:

<p align="center">
  <img src="docs/assets/hardware/pro-mini-jst-sm-wiring.en.png" width="760" alt="ESP32-C3 Pro Mini to JST-SM 3-Pin wiring diagram (back view, USB at top)">
</p>

> Diagram shows the **back of the board with USB at the top**. Wire colors can vary by supplier—always verify the `5V / DIN / GND` markings on your LED matrix and connect the data wire to **`DIN` (input)**, never `DOUT`.

```text
ESP32-C3 Pro Mini          WS2812B 8×8 Matrix (JST-SM 3-Pin Input)

5V    -------------------- Red   · +5V Power
GPIO4 -------------------> Green · DIN Data Signal
GND   -------------------- White · Ground
```

**Real soldering photo reference (Red `5V` · White `GND` · Green `GPIO4`):**

<p align="center">
  <img src="docs/assets/hardware/pro-mini-wiring-real.jpg" width="620" alt="Real close-up photo of 3 wires soldered to ESP32-C3 Pro Mini">
</p>

---

## 🖨️ 3D-Printed Enclosure (Important: 2 Filament Colors Required)

Snap-fit 3D-printed case (no screws, no glue, no external acrylic diffuser), available as **Bambu Studio `.3mf`** (pre-configured) and **universal `.stl`**:

- **Bambu `.3mf` quick download**: [All 5 Parts Dual-Plate](docs/models/matrix8x8-enclosure/bambu-3mf/all-5-parts-dual-plate.3mf) · [Black 4 Parts](docs/models/matrix8x8-enclosure/bambu-3mf/black-4-parts.3mf) · [White 4 Parts](docs/models/matrix8x8-enclosure/bambu-3mf/white-4-parts.3mf) · [White Diffuser](docs/models/matrix8x8-enclosure/bambu-3mf/single-parts/03-diffuser-white.3mf) · [Black Grid](docs/models/matrix8x8-enclosure/bambu-3mf/single-parts/02-light-grid-black.3mf)
- **All files (including small-bed single parts & STLs)**: **[Open 3D Enclosure Models &amp; Print Guide →](docs/models/matrix8x8-enclosure/README.en.md)**

> [!IMPORTANT]
> ### 🎨 Must-Read Before Printing: Two Filament Colors Are Required (White + Black / Dark)
>
> Regardless of whether you build the **white** or **black** version of the lamp, the two optical parts **cannot** share the same color:
> 1. **Front diffuser sheet MUST be printed in white filament** so light diffuses evenly and cleanly.
> 2. **Internal 8×8 pixel baffle grid MUST be printed in black (or dark) filament** to prevent light bleed between adjacent pixels.
>
> In practice:
> - **For a white enclosure**: print the main shell, covers, and **diffuser sheet** in **white**, and print the **8×8 baffle grid** separately in **black (or dark)** filament.
> - **For a black enclosure**: print the main shell, covers, and **8×8 baffle grid** in **black**, and print the **diffuser sheet** separately in **white** filament.

<p align="center">
  <img src="docs/assets/printing/pei-baffle-and-diffuser.jpg" width="760" alt="Black 8x8 pixel baffle grid and white diffuser sheet on a textured PEI build plate next to a lit lamp">
  <br><sub>Two essential optical parts on a textured PEI plate: black 8×8 anti-bleed grid (left) + white diffuser sheet (right)</sub>
</p>

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/printing/bambu-plate-white.jpg" alt="Bambu Studio white filament build plate layout">
      <br><sub>Bambu 3MF white plate: white shell, covers &amp; <b>white diffuser sheet</b></sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/printing/bambu-plate-black.jpg" alt="Bambu Studio black filament build plate layout">
      <br><sub>Bambu 3MF black plate: black shell, covers &amp; <b>black 8×8 baffle grid</b></sub>
    </td>
  </tr>
</table>

---

## 🚀 Get Started in 5 Steps

1. **Solder 3 wires**: With USB unplugged, connect `5V`, `GND`, and `GPIO4 → DIN` as shown above.
2. **Flash in your browser**: Connect the ESP32-C3 Pro Mini with a USB-C data cable, open the **[Suger RGB Web Installer](https://rgb.sidluo.com/installer/)** in desktop Chrome, Edge, or the latest Firefox, click **Connect and install**, and select the serial port.
3. **Join the setup hotspot**: Once flashed, the matrix shows a dim white chasing dot. Join the open `Suger-RGB-XXXX` Wi-Fi network on your phone (if the setup page does not pop up automatically, visit `http://192.168.4.1/`).
4. **Configure Wi-Fi & data source**: Enter your 2.4 GHz Wi-Fi and your **YOYI** or **Nightscout** URL (paste the dedicated `?token=` link for privacy mode or YOYI remote control), click **Validate connection**, and click **Save & restart**.
5. **Assemble & enjoy**: Fit the 8×8 matrix, black baffle grid, white diffuser, and board into the 3D-printed enclosure, plug in 5V USB power, and press the rear button anytime to switch display styles.

> Need help with USB ports or Windows drivers? See **[Installation &amp; Flashing Troubleshooting](docs/INSTALL.en.md)**. For detailed setup and FAQ, see the **[Full User Guide](docs/GUIDE.en.md)**.

---

## 📚 Documentation & Links

- [Web Firmware Installer (v2.0.0)](https://rgb.sidluo.com/installer/)
- [YOYI (Free Nightscout Alternative)](https://hiyoyi.com)
- [3D-Printed Enclosure & Print Guide](docs/models/matrix8x8-enclosure/README.en.md)
- [Full User Guide](docs/GUIDE.en.md)
- [Flashing, Manual esptool & Building from Source](docs/INSTALL.en.md)

---

## 📄 License & Credits

Suger RGB firmware and documentation are released under the [GNU GPL v3.0 or later](LICENSE). Selected light effects are adapted from MIT-licensed [WLED v0.14.4](https://github.com/wled/WLED/tree/v0.14.4); see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for complete notices.

Thanks to the [Nightscout](https://nightscout.github.io/) community, the WLED project, and everyone building open-source diabetes tools.
