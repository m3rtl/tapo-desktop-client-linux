# Third-party components

The release binary statically links the following libraries:

| Component | Version | License | Source |
|---|---|---|---|
| FFmpeg (libavformat, libavcodec, libswscale, libavutil) | 7.1 | LGPL-2.1-or-later | https://ffmpeg.org |
| SDL2 | 2.30.9 | zlib | https://libsdl.org |
| Dear ImGui | 1.91.5 | MIT | https://github.com/ocornut/imgui |
| ncnn | 20260526 | BSD-3-Clause, parts zlib and BSD-2-Clause; Copyright (C) 2017 Tencent | https://github.com/Tencent/ncnn |
| NanoDet-Plus-m-1.5x (network that recognises people and animals, trained on COCO) | v1.0.0-alpha-1 | Apache-2.0; Copyright RangiLyu | https://github.com/RangiLyu/nanodet |
| LLVM libc++ / libc++abi (via Zig) | Zig 0.13.0 | Apache-2.0 WITH LLVM-exception | https://ziglang.org |

FFmpeg is built without any GPL or non-free components (see the `configure` line in
`build.sh`). In line with the LGPL, `build.sh` lets you rebuild and relink the
application against a modified FFmpeg.

libva (MIT), libsecret (LGPL-2.1-or-later) and libdbus (AFL-2.1 or GPL-2.0-or-later) are not
part of the binary. If they are installed, the program loads them at runtime.
