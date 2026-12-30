# Third-party notices

## Inter typeface

The `su` and `e` vector outlines in the Suger RGB logo are derived from Inter ExtraBold with optical size 32 and weight 800. The firmware does not ship the complete font binary.

Source: <https://github.com/google/fonts/tree/main/ofl/inter>

Upstream project: <https://github.com/rsms/inter>

```text
Copyright 2020 The Inter Project Authors (https://github.com/rsms/inter)
```

Inter is provided under the SIL Open Font License, Version 1.1. See [`licenses/Inter-OFL-1.1.txt`](licenses/Inter-OFL-1.1.txt).

## WLED v0.14.4 effects

Parts of `main/led_controller.c` are modified, standalone adaptations of the following effects and helpers from WLED v0.14.4:

- Fade / triangular luminance envelope
- Color Twinkles
- Twinklefox
- Chase Rainbow
- Theater Chase Rainbow

Source: <https://github.com/wled/WLED/blob/v0.14.4/wled00/FX.cpp>

Pinned release license: <https://github.com/wled/WLED/blob/v0.14.4/LICENSE>

The code was modified in 2026 for a small ESP-IDF C firmware, fixed glucose colors, a non-zero low-brightness floor, a bounded LED count, and a project-wide output-current budget. It is not a copy of or replacement for the complete WLED firmware.

The notices associated with the upstream source include:

```text
Copyright (c) 2016 Harm Aldick
Copyright (c) 2016 Christian Schwinne
```

WLED v0.14.4 and the relevant upstream effect source are provided under the MIT License:

```text
MIT License

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

The current WLED main branch uses a different license. Suger RGB intentionally references the historical v0.14.4 tag above; do not replace the source link with `main` without reviewing the licensing impact.

## ESP Web Tools 10.4.0

The browser installer bundles the `dist/web` build of ESP Web Tools 10.4.0.

Source: <https://github.com/esphome/esp-web-tools/tree/10.4.0>

ESP Web Tools is provided under the Apache License 2.0. The bundled license is at [`docs/installer/vendor/esp-web-tools/LICENSE`](docs/installer/vendor/esp-web-tools/LICENSE).
