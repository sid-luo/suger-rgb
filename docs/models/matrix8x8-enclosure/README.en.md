# Suger RGB 2.0 · 8×8 Desktop Lamp 3D-Printed Enclosure

[简体中文](README.md) · [Back to Project Home](../../../README.md)

This directory holds the final 3D-printable enclosure files (Bambu `.3mf` / standard `.stl`) for Suger RGB v2.0 (ESP32-C3 Pro Mini + 8×8 WS2812B flexible LED matrix).

<p align="center">
  <img src="../../assets/photos/enclosure-front-duo.jpg" width="680" alt="White and black 3D-printed enclosures">
</p>

## ⚠️ Must-Read: Two Filament Colors Required

Whether you print the **white** or **black** version, these two optical parts **must** be printed in different colors:

- **Front diffuser sheet**: **MUST be white filament** for clean, even light diffusion.
- **Internal 8×8 pixel baffle grid**: **MUST be black (or dark) filament** to block light bleed between neighboring LEDs.

In practice:
- **White version**: print the body, covers, and **diffuser sheet** in **white**, and print the **8×8 baffle grid** separately in **black (or dark)** filament.
- **Black version**: print the body, covers, and **8×8 baffle grid** in **black**, and print the **diffuser sheet** separately in **white** filament.

<p align="center">
  <img src="../../assets/printing/pei-baffle-and-diffuser.jpg" width="680" alt="Black 8x8 baffle grid and white diffuser sheet on a PEI plate">
</p>

<table>
  <tr>
    <td width="50%" align="center">
      <img src="../../assets/printing/bambu-plate-white.jpg" alt="Bambu Studio white plate layout">
      <br><sub>Bambu 3MF white plate (includes white diffuser sheet)</sub>
    </td>
    <td width="50%" align="center">
      <img src="../../assets/printing/bambu-plate-black.jpg" alt="Bambu Studio black plate layout">
      <br><sub>Bambu 3MF black plate (includes black 8×8 baffle grid)</sub>
    </td>
  </tr>
</table>

## Files

> [!NOTE]
> Bambu Lab printer users can open our `.3mf` project files directly and print; other printers can slice the individual `.stl` files. (Place your finalized `.3mf` / `.stl` files in this directory and list direct download links here.)

## Recommended Print Settings

| Setting | Recommendation |
| --- | --- |
| **Filament** | Matte PLA or PETG (**diffuser sheet MUST be white; 8×8 grid MUST be black/dark**) |
| **Layer Height** | 0.20 mm (0.16 mm optional for the cantilever button cover) |
| **Build Plate** | **Textured PEI plate** recommended—printing the diffuser flat gives a clean frosted texture |
| **Walls / Infill** | 2–3 perimeters, 15%–20% infill |

## Assembly Order

1. Solder `5V`, `GND`, and `GPIO4 → DIN` following the [wiring diagram & photo](../../../README.md#-simple-3-wire-soldering-diagram--real-photo), then flash and test the matrix and BOOT button.
2. Layer the **white diffuser sheet → black 8×8 baffle grid → 8×8 flexible LED matrix** inside the front frame and secure the rear panel.
3. Place the ESP32-C3 Pro Mini in the base with the USB-C port aligned to the rear slot and the BOOT switch under the cantilever pin, then snap the top button cover in place.
