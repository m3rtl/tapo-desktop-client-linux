#!/usr/bin/env bash
# Builds dist/tapo-desktop: one self-contained x86_64 Linux binary.
#
# FFmpeg (RTSP/H.264/H.265/G.711 only), SDL2, Dear ImGui and ncnn (with the NanoDet-Plus
# network that recognises people and animals) are linked statically.
# The binary is built with Zig against glibc 2.31, so it runs on Ubuntu 20.04+,
# Zorin OS 16+, Linux Mint 20+, Debian 11+, Fedora 32+ etc. without installing anything.
# At runtime SDL loads X11 / OpenGL / PulseAudio (PipeWire) / ALSA dynamically –
# these are present on every Linux desktop.
#
# Requirements for building: bash, curl, tar, xz, make, cmake, pkg-config, a host C compiler (for nasm),
# and apt-get (Debian/Ubuntu-based host) to fetch the X11/Pulse/ALSA header packages.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
WORK="${WORK:-$ROOT/build}"
JOBS="${JOBS:-$(nproc)}"
GLIBC="${GLIBC:-2.31}"
TARGET="x86_64-linux-gnu.$GLIBC"

DL="$WORK/dl"; SRC="$WORK/src"; OBJ="$WORK/obj"; PREFIX="$WORK/prefix"; TOOLS="$WORK/tools"; HDR="$WORK/hdr"
mkdir -p "$DL" "$SRC" "$OBJ" "$PREFIX" "$TOOLS/bin" "$HDR" "$ROOT/dist"

ZIG_VER=0.13.0
FFMPEG_VER=7.1
SDL_VER=2.30.9
IMGUI_VER=1.91.5
NASM_VER=2.16.03
NCNN_VER=20260526
NANODET=nanodet-plus-m-1.5x_416_ncnn

fetch() {  # url sha256 filename
    local url="$1" sha="$2" file="$DL/$3"
    if [ ! -f "$file" ]; then
        echo ">> downloading $3"
        curl -fL --retry 3 -o "$file.part" "$url"
        mv "$file.part" "$file"
    fi
    echo "$sha  $file" | sha256sum -c --quiet - || { echo "checksum mismatch: $file" >&2; rm -f "$file"; exit 1; }
}
unpack() {  # archive dirname
    [ -d "$SRC/$2" ] || tar -xf "$DL/$1" -C "$SRC"
}

fetch "https://ziglang.org/download/$ZIG_VER/zig-linux-x86_64-$ZIG_VER.tar.xz" \
      d45312e61ebcc48032b77bc4cf7fd6915c11fa16e4aad116b66c9468211230ea zig-$ZIG_VER.tar.xz
fetch "https://ffmpeg.org/releases/ffmpeg-$FFMPEG_VER.tar.xz" \
      40973d44970dbc83ef302b0609f2e74982be2d85916dd2ee7472d30678a7abe6 ffmpeg-$FFMPEG_VER.tar.xz
fetch "https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VER/SDL2-$SDL_VER.tar.gz" \
      24b574f71c87a763f50704bbb630cbe38298d544a1f890f099a4696b1d6beba4 SDL2-$SDL_VER.tar.gz
fetch "https://github.com/ocornut/imgui/archive/refs/tags/v$IMGUI_VER.tar.gz" \
      2aa2d169c569368439e5d5667e0796d09ca5cc6432965ce082e516937d7db254 imgui-$IMGUI_VER.tar.gz
fetch "https://www.nasm.us/pub/nasm/releasebuilds/$NASM_VER/nasm-$NASM_VER.tar.xz" \
      1412a1c760bbd05db026b6c0d1657affd6631cd0a63cddb6f73cc6d4aa616148 nasm-$NASM_VER.tar.xz
fetch "https://github.com/Tencent/ncnn/releases/download/$NCNN_VER/ncnn-$NCNN_VER-full-source.zip" \
      754659d6fe65545cf2ef4483ffb84526fea631f8764c44b150f1601d0fb4004b ncnn-$NCNN_VER.zip
fetch "https://github.com/RangiLyu/nanodet/releases/download/v1.0.0-alpha-1/$NANODET.zip" \
      6bb45a1593b6f593952fa42d28ccc2f83347db04131a815901eedec4f58e8177 $NANODET.zip

unpack zig-$ZIG_VER.tar.xz zig-linux-x86_64-$ZIG_VER
unpack ffmpeg-$FFMPEG_VER.tar.xz ffmpeg-$FFMPEG_VER
unpack SDL2-$SDL_VER.tar.gz SDL2-$SDL_VER
unpack imgui-$IMGUI_VER.tar.gz imgui-$IMGUI_VER
unpack nasm-$NASM_VER.tar.xz nasm-$NASM_VER
unpack_zip() {  # archive dirname (these archives have no top folder)
    [ -d "$SRC/$2" ] && return
    rm -rf "$SRC/$2.part" && mkdir -p "$SRC/$2.part"
    (cd "$SRC/$2.part" && cmake -E tar xf "$DL/$1")
    mv "$SRC/$2.part" "$SRC/$2"
}
unpack_zip ncnn-$NCNN_VER.zip ncnn-$NCNN_VER
unpack_zip $NANODET.zip $NANODET

ZIG="$SRC/zig-linux-x86_64-$ZIG_VER/zig"
export ZIG_GLOBAL_CACHE_DIR="$WORK/zig-cache" ZIG_LOCAL_CACHE_DIR="$WORK/zig-cache"

# compiler wrappers: zig cc targeting old glibc and the baseline x86-64 CPU.
# -ffile-prefix-map keeps local build paths (home directory, user name) out of the binary.
PREFIX_MAP="-ffile-prefix-map=$WORK=/build -ffile-prefix-map=$ROOT=/src"
cat > "$TOOLS/bin/zcc" <<EOF
#!/bin/sh
exec "$ZIG" cc -target $TARGET -mcpu=baseline $PREFIX_MAP "\$@"
EOF
cat > "$TOOLS/bin/zc++" <<EOF
#!/bin/sh
exec "$ZIG" c++ -target $TARGET -mcpu=baseline $PREFIX_MAP "\$@"
EOF
printf '#!/bin/sh\nexec "%s" ar "$@"\n' "$ZIG" > "$TOOLS/bin/zar"
printf '#!/bin/sh\nexec "%s" ranlib "$@"\n' "$ZIG" > "$TOOLS/bin/zranlib"
chmod +x "$TOOLS/bin/"*
export PATH="$TOOLS/bin:$PATH"

# ---------------------------------------------------------------- nasm (host tool)
if [ ! -x "$TOOLS/bin/nasm" ]; then
    echo ">> building nasm"
    mkdir -p "$OBJ/nasm" && cd "$OBJ/nasm"
    "$SRC/nasm-$NASM_VER/configure" --prefix="$TOOLS" >/dev/null
    make -j"$JOBS" >/dev/null && make install >/dev/null
fi

# ------------------------------------------- X11 / PulseAudio / ALSA headers (no libs linked)
HDR_STAMP=3
if [ "$(cat "$HDR/.done" 2>/dev/null)" != "$HDR_STAMP" ]; then
    rm -rf "$HDR" "$WORK/debs" "$PREFIX/lib/libSDL2.a" "$OBJ/sdl" && mkdir -p "$HDR"
    echo ">> fetching header packages"
    mkdir -p "$WORK/debs" && cd "$WORK/debs"
    apt-get download libx11-dev x11proto-dev libxext-dev libxrandr-dev libxrender-dev libxcursor-dev \
        libxi-dev libxfixes-dev libxss-dev libpulse-dev libasound2-dev libgl-dev libglx-dev libegl-dev \
        libgles-dev mesa-common-dev libva-dev >/dev/null
    for d in *.deb; do dpkg-deb -x "$d" "$HDR"; done
    # SDL derives the runtime sonames from the .so symlinks – point them at the real host libraries
    LIBDIR="$HDR/usr/lib/x86_64-linux-gnu"
    for l in "$LIBDIR"/*.so; do
        t="$(readlink "$l" || true)"
        [ -n "$t" ] || continue
        for sys in /usr/lib/x86_64-linux-gnu /lib/x86_64-linux-gnu /usr/lib64; do
            if [ -e "$sys/$t" ]; then ln -sf "$sys/$t" "$l"; break; fi
        done
    done
    missing=""
    for n in X11 Xext Xcursor Xi Xfixes Xrandr Xrender Xss pulse asound; do
        [ -e "$LIBDIR/lib$n.so" ] || missing="$missing lib$n"
    done
    if [ -n "$missing" ]; then
        echo "!! runtime libraries missing on this build host:$missing" >&2
        echo "   (needed only to determine sonames; Debian/Ubuntu: sudo apt-get install libx11-6 libxext6" >&2
        echo "   libxcursor1 libxi6 libxfixes3 libxrandr2 libxrender1 libxss1 libpulse0 libasound2)" >&2
        exit 1
    fi
    echo "$HDR_STAMP" > "$HDR/.done"
fi

# --------------------------------------------------------------------------- SDL2
if [ ! -f "$PREFIX/lib/libSDL2.a" ]; then
    echo ">> building SDL2"
    PKG_CONFIG_LIBDIR="$HDR/usr/lib/x86_64-linux-gnu/pkgconfig:$HDR/usr/share/pkgconfig" \
    PKG_CONFIG_SYSROOT_DIR="$HDR" PKG_CONFIG_PATH="" \
    cmake -S "$SRC/SDL2-$SDL_VER" -B "$OBJ/sdl" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=zcc -DCMAKE_AR="$TOOLS/bin/zar" -DCMAKE_RANLIB="$TOOLS/bin/zranlib" \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_PREFIX_PATH="$HDR/usr" \
        -DCMAKE_LIBRARY_PATH="$HDR/usr/lib/x86_64-linux-gnu" -DCMAKE_INCLUDE_PATH="$HDR/usr/include" \
        -DCMAKE_C_FLAGS="-I$HDR/usr/include" -DCMAKE_EXE_LINKER_FLAGS="-Wl,--allow-shlib-undefined" \
        -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_STATIC_PIC=ON -DSDL_TEST=OFF \
        -DSDL_X11=ON -DSDL_X11_SHARED=ON -DSDL_WAYLAND=OFF -DSDL_KMSDRM=OFF -DSDL_VULKAN=OFF \
        -DSDL_OPENGL=ON -DSDL_OPENGLES=ON -DSDL_RPI=OFF -DSDL_DIRECTFB=OFF \
        -DSDL_PULSEAUDIO=ON -DSDL_PULSEAUDIO_SHARED=ON -DSDL_ALSA=ON -DSDL_ALSA_SHARED=ON \
        -DSDL_PIPEWIRE=OFF -DSDL_JACK=OFF -DSDL_SNDIO=OFF -DSDL_ESD=OFF -DSDL_ARTS=OFF -DSDL_NAS=OFF \
        -DSDL_LIBSAMPLERATE=OFF -DSDL_DBUS=OFF -DSDL_IBUS=OFF -DSDL_LIBUDEV=OFF -DSDL_HIDAPI=OFF \
        -DSDL_HAPTIC=OFF -DSDL_JOYSTICK=OFF -DSDL_SENSOR=OFF -DSDL_POWER=OFF \
        > "$OBJ/sdl-configure.log"
    SDL_CFG="$(cat "$OBJ"/sdl/include-config-*/SDL2/SDL_config.h "$OBJ"/sdl/include/SDL2/SDL_config.h 2>/dev/null || true)"
    for def in SDL_VIDEO_DRIVER_X11_DYNAMIC SDL_AUDIO_DRIVER_PULSEAUDIO_DYNAMIC SDL_AUDIO_DRIVER_ALSA_DYNAMIC; do
        if ! grep -q "define $def " <<<"$SDL_CFG"; then
            echo "!! SDL configure: $def not set – the binary would not be portable (see $OBJ/sdl-configure.log)" >&2
            rm -rf "$OBJ/sdl"
            exit 1
        fi
    done
    cmake --build "$OBJ/sdl" -j"$JOBS" >/dev/null
    cmake --install "$OBJ/sdl" >/dev/null
fi

# -------------------------------------------------------------------- libva (loaded at run time)
# FFmpeg wants to link libva. It gets our forwarding shim instead, so that the binary neither
# links nor requires libva (see src/vaapi_shim.c).
VASHIM="$WORK/vashim"
mkdir -p "$VASHIM/include"
ln -sfn "$HDR/usr/include/va" "$VASHIM/include/va"
zcc -O2 -fPIC -Wall -I"$VASHIM/include" -c "$ROOT/src/vaapi_shim.c" -o "$VASHIM/vaapi_shim.o"
rm -f "$VASHIM/libva_shim.a" && zar rcs "$VASHIM/libva_shim.a" "$VASHIM/vaapi_shim.o"
for lib in libva libva-drm; do
    printf 'Name: %s\nDescription: run-time loader\nVersion: 1.20.0\nCflags: -I%s/include\nLibs: -L%s -lva_shim -ldl -lpthread\n' \
        "$lib" "$VASHIM" "$VASHIM" > "$VASHIM/$lib.pc"
done

# ------------------------------------------------------------------------- FFmpeg
FF_STAMP=2  # raise after changing the options below
if [ ! -f "$PREFIX/lib/libavformat.a" ] || [ "$(cat "$PREFIX/.ffmpeg" 2>/dev/null)" != "$FF_STAMP" ]; then
    echo ">> building FFmpeg (minimal)"
    rm -rf "$OBJ/ffmpeg" "$WORK/ffstage"
    mkdir -p "$OBJ/ffmpeg" && cd "$OBJ/ffmpeg"
    # neutral --prefix: FFmpeg embeds its configure line in the library
    PKG_CONFIG_PATH="" PKG_CONFIG_LIBDIR="$VASHIM" \
    "$SRC/ffmpeg-$FFMPEG_VER/configure" --prefix=/usr/local \
        --cc=zcc --cxx=zc++ --ar=zar --ranlib=zranlib --x86asmexe=nasm --pkg-config=pkg-config \
        --enable-static --disable-shared --enable-pic --enable-pthreads \
        --disable-autodetect --disable-programs --disable-doc --disable-debug \
        --disable-avdevice --disable-avfilter --disable-swresample \
        --disable-everything \
        --enable-protocol=tcp,udp,rtp,file \
        --enable-demuxer=rtsp,sdp,rtp,matroska \
        --enable-decoder=h264,hevc,pcm_alaw,pcm_mulaw,mjpeg \
        --enable-parser=h264,hevc \
        --enable-encoder=mjpeg \
        --enable-muxer=matroska \
        --enable-vaapi --enable-hwaccel=h264_vaapi,hevc_vaapi \
        > "$OBJ/ffmpeg-configure.log"
    for def in CONFIG_H264_VAAPI_HWACCEL CONFIG_HEVC_VAAPI_HWACCEL; do
        grep -q "define $def 1" config_components.h || { echo "!! FFmpeg configure: $def missing (see $OBJ/ffmpeg/ffbuild/config.log)" >&2; exit 1; }
    done
    # zig's glibc stubs still export sysctl(), but <sys/sysctl.h> is gone since glibc 2.32
    sed -i 's/^#define HAVE_SYSCTL 1/#define HAVE_SYSCTL 0/' config.h
    make -j"$JOBS" >/dev/null
    make install DESTDIR="$WORK/ffstage" >/dev/null
    cp -a "$WORK/ffstage/usr/local/include/." "$PREFIX/include/"
    cp -a "$WORK/ffstage/usr/local/lib/"*.a "$PREFIX/lib/"
    echo "$FF_STAMP" > "$PREFIX/.ffmpeg"
fi

# ---------------------------------------------------------------- ncnn (neural network)
# Only the layers that the network and ncnn's x86 kernels need. The kernels for AVX and
# AVX2 are chosen at run time; the baseline is SSE2.
NCNN_STAMP=1  # raise after changing the options below
if [ "$(cat "$PREFIX/.ncnn" 2>/dev/null)" != "$NCNN_VER-$NCNN_STAMP" ]; then
    echo ">> building ncnn (minimal)"
    rm -rf "$OBJ/ncnn"
    KEEP=" input convolution convolutiondepthwise pooling binaryop concat crop interp permute reshape shufflechannel sigmoid slice
 split packing padding flatten innerproduct cast clip relu quantize dequantize requantize "
    KEEP="${KEEP//$'\n'/ }"
    LAYERS=()
    for l in $(sed -n 's/^ncnn_add_layer(\([A-Za-z0-9_]*\).*/\1/p' "$SRC/ncnn-$NCNN_VER/src/CMakeLists.txt" | tr '[:upper:]' '[:lower:]'); do
        case "$KEEP" in *" $l "*) ;; *) LAYERS+=("-DWITH_LAYER_$l=OFF") ;; esac
    done
    cmake -S "$SRC/ncnn-$NCNN_VER" -B "$OBJ/ncnn" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=zcc -DCMAKE_CXX_COMPILER=zc++ -DCMAKE_AR="$TOOLS/bin/zar" -DCMAKE_RANLIB="$TOOLS/bin/zranlib" \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_INSTALL_LIBDIR=lib \
        -DNCNN_VULKAN=OFF -DNCNN_OPENMP=OFF -DNCNN_SHARED_LIB=OFF -DNCNN_PYTHON=OFF \
        -DNCNN_BUILD_TOOLS=OFF -DNCNN_BUILD_EXAMPLES=OFF -DNCNN_BUILD_BENCHMARK=OFF -DNCNN_BUILD_TESTS=OFF \
        -DNCNN_INT8=OFF -DNCNN_BF16=OFF -DNCNN_PIXEL_ROTATE=OFF -DNCNN_PIXEL_AFFINE=OFF -DNCNN_PIXEL_DRAWING=OFF \
        -DNCNN_DISABLE_RTTI=ON -DNCNN_DISABLE_EXCEPTION=ON -DNCNN_RUNTIME_CPU=ON \
        -DNCNN_AVX512=OFF -DNCNN_AVXVNNI=OFF -DNCNN_AVXVNNIINT8=OFF -DNCNN_AVXNECONVERT=OFF \
        "${LAYERS[@]}" > "$OBJ/ncnn-configure.log" 2>&1 || { tail -20 "$OBJ/ncnn-configure.log" >&2; exit 1; }
    grep -q "SUPPORT_X86_AVX2 - Success" "$OBJ/ncnn-configure.log" || { echo "!! ncnn configure: no AVX2 kernels (see $OBJ/ncnn-configure.log)" >&2; exit 1; }
    cmake --build "$OBJ/ncnn" -j"$JOBS" > "$OBJ/ncnn-build.log" 2>&1 || { tail -30 "$OBJ/ncnn-build.log" >&2; exit 1; }
    cmake --install "$OBJ/ncnn" >/dev/null
    echo "$NCNN_VER-$NCNN_STAMP" > "$PREFIX/.ncnn"
fi

# ------------------------------------------------------------------- tapo-desktop
echo ">> building tapo-desktop"
IMGUI="$SRC/imgui-$IMGUI_VER"
cd "$ROOT"
zc++ -std=c++17 -O2 -DNDEBUG -Wall -Wno-unused-function \
    -I"$PREFIX/include" -I"$PREFIX/include/SDL2" -I"$PREFIX/include/ncnn" -I"$IMGUI" -I"$IMGUI/backends" -idirafter "$HDR/usr/include" \
    src/main.cpp src/player.cpp src/onvif.cpp src/config.cpp src/i18n.cpp src/updater.cpp src/ui_kit.cpp \
    src/picture.cpp src/clip.cpp src/motion.cpp src/keyring.cpp src/desktop.cpp \
    src/views.cpp src/mini.cpp src/ui_image.cpp src/gallery.cpp src/background.cpp src/detect.cpp src/ui_detect.cpp \
    -DDETECT_PARAM="\"$SRC/$NANODET/$NANODET.param\"" -DDETECT_BIN="\"$SRC/$NANODET/$NANODET.bin\"" src/detect_model.S \
    "$IMGUI/imgui.cpp" "$IMGUI/imgui_draw.cpp" "$IMGUI/imgui_tables.cpp" "$IMGUI/imgui_widgets.cpp" \
    "$IMGUI/backends/imgui_impl_sdl2.cpp" "$IMGUI/backends/imgui_impl_sdlrenderer2.cpp" \
    "$IMGUI/misc/cpp/imgui_stdlib.cpp" \
    "$PREFIX/lib/libavformat.a" "$PREFIX/lib/libavcodec.a" "$PREFIX/lib/libswscale.a" \
    "$PREFIX/lib/libavutil.a" "$PREFIX/lib/libncnn.a" "$VASHIM/libva_shim.a" "$PREFIX/lib/libSDL2.a" \
    -lm -lpthread -ldl -lrt -s \
    -o dist/tapo-desktop

# privacy check: no local paths or user names in the release binary
PATTERNS=(-e "$HOME" -e "$ROOT" -e "$WORK" -e "/home/")
[ -z "${CI:-}" ] && PATTERNS+=(-e "$(id -un)")   # CI user ("runner") is not private
LEAKS="$(strings -n 4 dist/tapo-desktop | grep -F "${PATTERNS[@]}" || true)"
if [ -n "$LEAKS" ]; then
    echo "!! local paths/user name found in dist/tapo-desktop – not fit for release:" >&2
    echo "$LEAKS" | head -20 >&2
    exit 1
fi

echo
echo "done: $ROOT/dist/tapo-desktop ($(du -h dist/tapo-desktop | cut -f1)) – privacy check passed"
