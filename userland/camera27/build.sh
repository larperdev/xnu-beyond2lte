#!/bin/sh
# cam.dylib for cameracaptured (Scion's tools/ios27/camera/build.sh, the sources in this folder)
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/../../out/b2l-cam.dylib}
SDK=$(xcrun --sdk iphoneos --show-sdk-path)
xcrun --sdk iphoneos clang -arch arm64 -isysroot "$SDK" -miphoneos-version-min=16.0 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
	-dynamiclib -install_name /usr/local/lib/b2l-cam.dylib \
	-DHAKIOS_CAMERA_N104 -DHAKIOS_CAMERA_CONSOLE '-DHAKIOS_CAMERA_FW="/private/var/hakios/camera"' -I"$HERE" \
	-framework CoreFoundation -framework CoreMedia -framework CoreVideo -framework CoreGraphics -framework IOSurface -lobjc -Wl,-U,_FigCapturePreloadShaders \
	-o "$OUT" "$HERE"/camera27.c "$HERE"/camera_trace.c "$HERE"/camera_oslog.c "$HERE"/camera_formats.c "$HERE"/camera_apptrace.c \
	"$HERE"/camera_statetrace.c "$HERE"/camera_layout.c "$HERE"/camera_refuse.c "$HERE"/camera_flowtrace.c "$HERE"/camera_colour.c \
	"$HERE"/camera_sbtrace.c "$HERE"/camera_tenbit.c "$HERE"/camera_outputs.c "$HERE"/camera_flownext.c "$HERE"/camera_previewtrace.c \
	"$HERE"/camera_stills.c "$HERE"/camera_connecttrace.c "$HERE"/camera_metal.c "$HERE"/camera_pixeltrace.c "$HERE"/camera_stitchtrace.c \
	"$HERE"/camera_device.c "$HERE"/camera_say.c "$HERE"/camera_isp.c
codesign -f -s - "$OUT" 2>/dev/null
[ "$(lipo -archs "$OUT")" = arm64 ] || { echo "build.sh: $(basename "$OUT") is not plain arm64" >&2; exit 1; }
shasum -a 256 "$OUT"
