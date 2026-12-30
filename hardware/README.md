# Suger RGB 2.0 · 8×8 Desktop Lamp 3D-Printed Enclosure

[简体中文](README.zh-CN.md) · [Back to Project Home](../README.md)

Fits an `80×80 mm` flexible WS2812B 8×8 LED matrix and an `ESP32-C3 Pro Mini`. Snap-fit design—no screws, no glue, and no external acrylic diffuser required.

<p align="center">
  <img src="../docs/assets/photos/enclosure-front-duo.jpg" width="680" alt="White and black 3D-printed enclosures">
</p>

## Filament Color Requirement (Important)

Whether you build the white or black version, **two filament colors are required (White + Black / Dark)**:
- **Diffuser (`03-diffuser-white`) MUST be white** (`0.8 mm` thick)
- **Pixel grid (`02-light-grid-black`) MUST be black or dark** (prevents light bleed between pixels)

- **Black build**: print [`black-4-parts.3mf`](bambu-3mf/black-4-parts.3mf) in black + [`03-diffuser-white.3mf`](bambu-3mf/single-parts/03-diffuser-white.3mf) in white (or use the dual-plate project [`all-5-parts-dual-plate.3mf`](bambu-3mf/all-5-parts-dual-plate.3mf))
- **White build**: print [`white-4-parts.3mf`](bambu-3mf/white-4-parts.3mf) in white + [`02-light-grid-black.3mf`](bambu-3mf/single-parts/02-light-grid-black.3mf) in black

<p align="center">
  <img src="../docs/assets/printing/pei-baffle-and-diffuser.jpg" width="680" alt="Black 8x8 baffle grid and white diffuser sheet on a PEI plate">
</p>

## Downloads

### Bambu Studio Ready-to-Print (`bambu-3mf/`)

| File | Contents |
| --- | --- |
| [`all-5-parts-dual-plate.3mf`](bambu-3mf/all-5-parts-dual-plate.3mf) | All 5 parts on 2 plates (Plate 1: black 4 parts; Plate 2: white diffuser) |
| [`black-4-parts.3mf`](bambu-3mf/black-4-parts.3mf) | Black 4-part set (body + grid + rear plate + top cover, no diffuser) |
| [`white-4-parts.3mf`](bambu-3mf/white-4-parts.3mf) | White 4-part set (body + diffuser + rear plate + top cover, no grid) |

<details>
<summary>Individual 3MF parts (for small beds like A1 mini or single-part reprints)</summary>

- [`01-body-frame-tree-support.3mf`](bambu-3mf/single-parts/01-body-frame-tree-support.3mf) — Main body (tree supports pre-configured)
- [`02-light-grid-black.3mf`](bambu-3mf/single-parts/02-light-grid-black.3mf) — 8×8 pixel grid (black recommended, no supports)
- [`03-diffuser-white.3mf`](bambu-3mf/single-parts/03-diffuser-white.3mf) — Front diffuser (white required, no supports)
- [`04-rear-clamp-plate.3mf`](bambu-3mf/single-parts/04-rear-clamp-plate.3mf) — Rear clamp plate (no supports)
- [`05-top-button-cover.3mf`](bambu-3mf/single-parts/05-top-button-cover.3mf) — Top BOOT button cover (no supports)

</details>

### Universal STL Files (`stl/`, pre-oriented flat for printing)

| File | Contents |
| --- | --- |
| [`all-5-parts.stl`](stl/all-5-parts.stl) | All 5 parts combined |
| [`black-4-parts.stl`](stl/black-4-parts.stl) | Black 4-part set (includes grid, no diffuser) |
| [`white-4-parts.stl`](stl/white-4-parts.stl) | White 4-part set (includes diffuser, no grid) |

<details>
<summary>Individual STL parts (for small beds or separate color plates)</summary>

- [`01-body-frame-tree-support.stl`](stl/single-parts/01-body-frame-tree-support.stl) — Main body (**enable Tree Supports, On Build Plate Only**)
- [`02-light-grid-black.stl`](stl/single-parts/02-light-grid-black.stl) — 8×8 pixel grid (black recommended, no supports)
- [`03-diffuser-white.stl`](stl/single-parts/03-diffuser-white.stl) — Front diffuser (white required, no supports)
- [`04-rear-clamp-plate.stl`](stl/single-parts/04-rear-clamp-plate.stl) — Rear clamp plate (no supports)
- [`05-top-button-cover.stl`](stl/single-parts/05-top-button-cover.stl) — Top BOOT button cover (no supports)

</details>

## Print Settings (Non-Bambu Slicers)

- **Material**: PLA / PLA+ on a textured PEI build plate
- **Settings**: `0.20 mm` layer height, `3` walls, `20%` gyroid infill, no brim
- **Supports**: **Main body only** — Tree Supports (On Build Plate Only); all other 4 parts print support-free

## Assembly

1. Remove the small tree supports underneath the main body.
2. Layer **white diffuser → black pixel grid → 8×8 flexible LED matrix** inside the frame (wires routed down into the base) and snap in the rear clamp plate.
3. Align the ESP32-C3 Pro Mini USB-C port to the rear cutout, seat the board in the base, and snap the top button cover on.
