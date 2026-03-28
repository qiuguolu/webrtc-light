#!/bin/bash -eu

SCRIPT_ROOT="$( cd "$( dirname "${BASH_SOURCE[0]}" )" >/dev/null 2>&1 && pwd )"

COLOR_RED="\033[0;31m"
COLOR_GREEN="\033[0;32m"
COLOR_OFF="\033[0m"

BUILD_DIR=$SCRIPT_ROOT/third_party
PLATFORM="linux"
INSTALL_DIR=$BUILD_DIR/install/$PLATFORM
CLEANUP=false
DEEP_CLEANUP=false
TOOL_CHAIN=""
ANDROID_TOOLCHAIN_DIR=""
MMACOSX_VERSION_MIN=11.0
MIOS_VERSION_MIN=12.0
ANDROID_API=21
EXTRA_CMAKE_FLAGS=""

NPROC=4
if command -v nproc >/dev/null 2>&1; then
    NPROC=$(nproc)
elif command -v sysctl >/dev/null 2>&1; then
    NPROC=$(sysctl -n hw.ncpu 2>/dev/null || echo 4)
fi

usage() {
cat 1>&2 <<EOF

Usage ${0##*/} [-h|?] [--platform PLATFORM] [--cleanup] [--deep-cleanup]
  --platform PLATFORM   (optional): specify build platform (linux/android/mac/ios, default: linux)
  --cleanup             (optional): remove build files
  --deep-cleanup        (optional): remove build files + source code
  -h|?                              Show this help message
EOF
}

parse_arguments() {
  while [ "$#" -gt 0 ]; do
    case $1 in
      --platform)
        if [[ -z "${2:-}" || "$2" =~ ^-- ]]; then
          echo -e "${COLOR_RED}Error: --platform requires an argument (linux/android/mac/ios)${COLOR_OFF}"
          exit 1
        fi
        case "$2" in
          linux|android|mac|ios)
            PLATFORM="$2"
            INSTALL_DIR=$BUILD_DIR/install/$PLATFORM
            shift
            ;;
          *)
            echo -e "${COLOR_RED}Error: unsupported platform '$2' (choose from linux/android/mac/ios)${COLOR_OFF}"
            exit 1
            ;;
        esac
        ;;
      --cleanup)
        CLEANUP=true
        ;;
      --deep-cleanup)
        CLEANUP=true
        DEEP_CLEANUP=true
        ;;
      -h | --help | *)
        usage
        exit 0
        ;;
    esac
    shift
  done
}

parse_arguments "$@"

detect_platform() {
  if [ "$PLATFORM" = "linux" ]; then
    EXTRA_CMAKE_FLAGS="$EXTRA_CMAKE_FLAGS -DCMAKE_POSITION_INDEPENDENT_CODE=ON"
    echo -e "${COLOR_GREEN}Detected platform: Linux${COLOR_OFF}"
  elif [ "$PLATFORM" = "android" ]; then
    if [ -z "${ANDROID_NDK_HOME:-}" ]; then
      echo -e "${COLOR_RED}Error: ANDROID_NDK_HOME environment variable is not set${COLOR_OFF}"
      exit 1
    fi
    echo -e "${COLOR_GREEN}Detected platform: Android${COLOR_OFF}"
  elif [ "$PLATFORM" = "mac" ] || [ "$PLATFORM" = "ios" ]; then
    echo -e "${COLOR_GREEN}Detected platform: $PLATFORM${COLOR_OFF}"
  fi
}

clone_repo() {
  local url=$1
  local dir=$2
  local commit=$3

  if [ ! -d "$dir" ]; then
    echo -e "${COLOR_GREEN} Cloning $url (version: $commit)${COLOR_OFF}"
    if git clone --depth 1 --branch "$commit" "$url" "$dir" 2>/dev/null; then
      echo -e "${COLOR_GREEN}Successfully cloned $commit directly${COLOR_OFF}"
    else
      echo -e "${COLOR_GREEN}Tag/branch not found, trying commit hash...${COLOR_OFF}"
      git clone --depth 1 "$url" "$dir"
      pushd "$dir" >/dev/null
      git fetch --depth 1 origin "$commit" 2>/dev/null || true
      git -c advice.detachedHead=false checkout "$commit"
      popd >/dev/null
    fi
  else
    echo -e "${COLOR_GREEN} Repository $dir already exists${COLOR_OFF}"
  fi
}

cleanup() {
  if [ -d "$INSTALL_DIR" ]; then
    echo -e "${COLOR_GREEN} Cleaning up install directory${COLOR_OFF}"
    rm -rf "$INSTALL_DIR"
  fi
}

detect_platform

if [ "$PLATFORM" = "android" ]; then
  if [ "$(uname -s)" = "Linux" ]; then
    ANDROID_TOOLCHAIN_DIR="${ANDROID_NDK_HOME}/toolchains/llvm/prebuilt/linux-x86_64"
  elif [ "$(uname -s)" = "Darwin" ]; then
    ANDROID_TOOLCHAIN_DIR="${ANDROID_NDK_HOME}/toolchains/llvm/prebuilt/darwin-x86_64"
  else
    echo -e "${COLOR_RED}Error: Unsupported operating system ($(uname -s))${COLOR_OFF}"
    exit 1
  fi
  TOOL_CHAIN="-DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake"
  EXTRA_CMAKE_FLAGS="-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-${ANDROID_API}"
elif [ "$PLATFORM" = "mac" ] || [ "$PLATFORM" = "ios" ]; then
  if [ ! -d "${BUILD_DIR}/ios-cmake" ]; then
    COMMIT="4.5.0"
    clone_repo https://github.com/leetal/ios-cmake.git ${BUILD_DIR}/ios-cmake $COMMIT
  fi
  if [ "$PLATFORM" = "mac" ]; then
    TOOL_CHAIN="-DCMAKE_TOOLCHAIN_FILE=${BUILD_DIR}/ios-cmake/ios.toolchain.cmake -DPLATFORM=MAC_ARM64"
  elif [ "$PLATFORM" = "ios" ]; then
    TOOL_CHAIN="-DCMAKE_TOOLCHAIN_FILE=${BUILD_DIR}/ios-cmake/ios.toolchain.cmake -DPLATFORM=OS64"
  fi
fi


if [ "$CLEANUP" = "true" ]; then
  echo -e "${COLOR_GREEN} Cleaning up...${COLOR_OFF}"
  cleanup
fi

install_abseil_cpp() {
  echo -e "${COLOR_GREEN} Building abseil-cpp${COLOR_OFF}"

  BUILD_PATH=$BUILD_DIR/abseil-cpp/build/$PLATFORM

  if [ "$DEEP_CLEANUP" = "true" ] && [ -d "${BUILD_DIR}/abseil-cpp" ]; then
    rm -rf "$BUILD_DIR/abseil-cpp"
  elif [ "$CLEANUP" = "true" ]; then
    rm -rf "$BUILD_PATH"
  fi

  if [ ! -d "${BUILD_DIR}/abseil-cpp" ]; then
    local COMMIT="20250814.1"
    clone_repo https://github.com/abseil/abseil-cpp.git "$BUILD_DIR/abseil-cpp" "$COMMIT"
  fi

  if [ -d "$INSTALL_DIR/abseil-cpp/lib" ] && [ -n "$(ls "$INSTALL_DIR/abseil-cpp/lib/libabsl_"* 2>/dev/null || true)" ]; then
    echo -e "${COLOR_GREEN}abseil-cpp is already installed${COLOR_OFF}"
    return 0
  fi

  pushd "$BUILD_DIR/abseil-cpp" >/dev/null
  rm -rf "$BUILD_PATH" && mkdir -p "$BUILD_PATH"

  cmake -S . -B "$BUILD_PATH" $TOOL_CHAIN \
                            $EXTRA_CMAKE_FLAGS \
                            -DCMAKE_INSTALL_PREFIX="$INSTALL_DIR/abseil-cpp" \
                            -DABSL_PROPAGATE_CXX_STD=ON \
                            -DCMAKE_CXX_STANDARD=20
  cmake --build "$BUILD_PATH" --parallel "$NPROC"
  cmake --install "$BUILD_PATH"

  rm -rf "$BUILD_PATH"
  popd >/dev/null

  echo -e "${COLOR_GREEN}abseil-cpp is installed${COLOR_OFF}"
}

install_opus() {
  echo -e "${COLOR_GREEN} Building opus${COLOR_OFF}"

  BUILD_PATH=$BUILD_DIR/opus/build/$PLATFORM

  if [ "$DEEP_CLEANUP" = "true" ] && [ -d "${BUILD_DIR}/opus" ]; then
    rm -rf "$BUILD_DIR/opus"
  elif [ "$CLEANUP" = "true" ]; then
    rm -rf "$BUILD_PATH"
  fi

  if [ ! -d "${BUILD_DIR}/opus" ]; then
    local COMMIT="v1.6"
    clone_repo https://github.com/xiph/opus.git "$BUILD_DIR/opus" "$COMMIT"
  fi

  if [ -f "$INSTALL_DIR/opus/lib/libopus.a" ]; then
    echo -e "${COLOR_GREEN}opus is already installed${COLOR_OFF}"
    return 0
  fi

  pushd "$BUILD_DIR/opus" >/dev/null
  rm -rf "$BUILD_PATH" && mkdir -p "$BUILD_PATH"

  cmake -S . -B "$BUILD_PATH" $TOOL_CHAIN \
                            $EXTRA_CMAKE_FLAGS \
                            -DCMAKE_INSTALL_PREFIX="$INSTALL_DIR/opus" \
                            -DCMAKE_CXX_STANDARD=20
  cmake --build "$BUILD_PATH" --parallel "$NPROC"
  cmake --install "$BUILD_PATH"

  rm -rf "$BUILD_PATH"
  popd >/dev/null

  echo -e "${COLOR_GREEN}opus is installed${COLOR_OFF}"
}

install_aom() {
  echo -e "${COLOR_GREEN} Building aom${COLOR_OFF}"

  BUILD_PATH=$BUILD_DIR/aom/build/$PLATFORM

  if [ "$DEEP_CLEANUP" = "true" ] && [ -d "${BUILD_DIR}/aom" ]; then
    rm -rf "$BUILD_DIR/aom"
  elif [ "$CLEANUP" = "true" ]; then
    rm -rf "$BUILD_PATH"
  fi

  if [ ! -d "${BUILD_DIR}/aom" ]; then
    local COMMIT="v3.13.1"
    clone_repo https://github.com/libsdl-org/aom.git "$BUILD_DIR/aom" "$COMMIT"
  fi

  if [ -f "$INSTALL_DIR/aom/lib/libaom.a" ]; then
    echo -e "${COLOR_GREEN}aom is already installed${COLOR_OFF}"
    return 0
  fi

  pushd "$BUILD_DIR/aom" >/dev/null
  rm -rf "$BUILD_PATH" && mkdir -p "$BUILD_PATH"

  cmake -S . -B "$BUILD_PATH" $TOOL_CHAIN \
                            $EXTRA_CMAKE_FLAGS \
                            -DCMAKE_INSTALL_PREFIX="$INSTALL_DIR/aom" \
                            -DENABLE_TESTS=OFF \
                            -DENABLE_EXAMPLES=OFF \
                            -DENABLE_TOOLS=OFF \
                            -DENABLE_DOCS=OFF \
                            -DCONFIG_LIBYUV=0 \
                            -DCMAKE_CXX_STANDARD=20 \
                            -DCMAKE_CXX_STANDARD_REQUIRED=ON \
                            -DCMAKE_C_STANDARD=99
  cmake --build "$BUILD_PATH" --parallel "$NPROC"
  cmake --install "$BUILD_PATH"

  rm -rf "$BUILD_PATH"
  popd >/dev/null

  echo -e "${COLOR_GREEN}aom is installed${COLOR_OFF}"
}

install_libjpeg_turbo() {
  echo -e "${COLOR_GREEN} Building libjpeg-turbo${COLOR_OFF}"

  BUILD_PATH=$BUILD_DIR/libjpeg-turbo/build/$PLATFORM

  if [ "$DEEP_CLEANUP" = "true" ] && [ -d "${BUILD_DIR}/libjpeg-turbo" ]; then
    rm -rf "$BUILD_DIR/libjpeg-turbo"
  elif [ "$CLEANUP" = "true" ]; then
    rm -rf "$BUILD_PATH"
  fi

  if [ ! -d "${BUILD_DIR}/libjpeg-turbo" ]; then
    local COMMIT="3.1.3"
    clone_repo https://github.com/libjpeg-turbo/libjpeg-turbo.git "$BUILD_DIR/libjpeg-turbo" "$COMMIT"
  fi

  if [ -f "$INSTALL_DIR/libjpeg-turbo/lib/libjpeg.a" ]; then
    echo -e "${COLOR_GREEN}libjpeg-turbo is already installed${COLOR_OFF}"
    return 0
  fi

  pushd "$BUILD_DIR/libjpeg-turbo" >/dev/null
  rm -rf "$BUILD_PATH" && mkdir -p "$BUILD_PATH"

  cmake -S . -B "$BUILD_PATH" $TOOL_CHAIN \
                            $EXTRA_CMAKE_FLAGS \
                            -DCMAKE_INSTALL_PREFIX="$INSTALL_DIR/libjpeg-turbo" \
                            -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
                            -DWITH_SIMD=OFF \
                            -DWITH_TESTS=OFF \
                            -DBUILD_PROGRAMS=OFF \
                            -DENABLE_SHARED=OFF \
                            -DENABLE_STATIC=ON \
                            -DWITH_ARITH_ENC=OFF \
                            -DWITH_ARITH_DEC=OFF \
                            -DWITH_TURBOJPEG=OFF \
                            -DCMAKE_CXX_STANDARD=20
  cmake --build "$BUILD_PATH" --parallel "$NPROC"
  cmake --install "$BUILD_PATH"

  rm -rf "$BUILD_PATH"
  popd >/dev/null

  echo -e "${COLOR_GREEN}libjpeg-turbo is installed${COLOR_OFF}"
}

install_libyuv() {
  echo -e "${COLOR_GREEN} Building libyuv${COLOR_OFF}"

  BUILD_PATH=$BUILD_DIR/libyuv/build/$PLATFORM

  if [ "$DEEP_CLEANUP" = "true" ] && [ -d "${BUILD_DIR}/libyuv" ]; then
    rm -rf "$BUILD_DIR/libyuv"
  elif [ "$CLEANUP" = "true" ]; then
    rm -rf "$BUILD_PATH"
  fi

  if [ ! -d "${BUILD_DIR}/libyuv" ]; then
    local COMMIT="deeb764"
    echo -e "${COLOR_GREEN} Cloning libyuv (commit: $COMMIT)${COLOR_OFF}"
    git clone https://github.com/lemenkov/libyuv.git "$BUILD_DIR/libyuv"
    pushd "$BUILD_DIR/libyuv" >/dev/null
    git -c advice.detachedHead=false checkout "$COMMIT"
    popd >/dev/null
  fi

  if [ -f "$INSTALL_DIR/libyuv/lib/libyuv.a" ]; then
    echo -e "${COLOR_GREEN}libyuv is already installed${COLOR_OFF}"
    return 0
  fi

  pushd "$BUILD_DIR/libyuv" >/dev/null
  rm -rf "$BUILD_PATH" && mkdir -p "$BUILD_PATH"

  cmake -S . -B "$BUILD_PATH" $TOOL_CHAIN \
                            $EXTRA_CMAKE_FLAGS \
                            -DCMAKE_INSTALL_PREFIX="$INSTALL_DIR/libyuv" \
                            -DJPEG_INCLUDE_DIR="$INSTALL_DIR/libjpeg-turbo/include" \
                            -DJPEG_LIBRARY="$INSTALL_DIR/libjpeg-turbo/lib/libjpeg.a" \
                            -DCMAKE_CXX_STANDARD=20
  cmake --build "$BUILD_PATH" --parallel "$NPROC"
  cmake --install "$BUILD_PATH"

  rm -rf "$BUILD_PATH"
  popd >/dev/null

  echo -e "${COLOR_GREEN}libyuv is installed${COLOR_OFF}"
}

install_protobuf() {
  echo -e "${COLOR_GREEN} Building protobuf${COLOR_OFF}"

  BUILD_PATH=$BUILD_DIR/protobuf/build_/$PLATFORM

  if [ "$DEEP_CLEANUP" = "true" ] && [ -d "${BUILD_DIR}/protobuf" ]; then
    rm -rf "$BUILD_DIR/protobuf"
  elif [ "$CLEANUP" = "true" ]; then
    rm -rf "$BUILD_PATH"
  fi

  if [ ! -d "${BUILD_DIR}/protobuf" ]; then
    local COMMIT="v21.12"
    clone_repo https://github.com/protocolbuffers/protobuf.git "$BUILD_DIR/protobuf" "$COMMIT"
  fi

  if [ -f "$INSTALL_DIR/protobuf/lib/libprotobuf.a" ]; then
    echo -e "${COLOR_GREEN}protobuf is already installed${COLOR_OFF}"
    return 0
  fi

  pushd "$BUILD_DIR/protobuf" >/dev/null

  BUILD_BIN=$BUILD_DIR/protobuf/build_/bin
  rm -rf "$BUILD_BIN" && mkdir -p "$BUILD_BIN"

  echo -e "${COLOR_GREEN} Building protoc binary${COLOR_OFF}"
  cmake -S . -B "$BUILD_BIN" \
                        -Dprotobuf_BUILD_TESTS=OFF \
                        -Dprotobuf_BUILD_CONFORMANCE=OFF \
                        -Dprotobuf_BUILD_EXAMPLES=OFF \
                        -Dprotobuf_BUILD_PROTOC_BINARIES=ON \
                        -Dprotobuf_BUILD_LIBPROTOC=ON
  cmake --build "$BUILD_BIN" --target protoc --parallel "$NPROC"

  rm -rf "$BUILD_DIR/install/bin" && mkdir -p "$BUILD_DIR/install/bin"
  cp -f "$BUILD_BIN/protoc" "$BUILD_DIR/install/bin/"
  rm -rf "$BUILD_BIN"

  # Build library
  rm -rf "$BUILD_PATH" && mkdir -p "$BUILD_PATH"

  echo -e "${COLOR_GREEN} Building protobuf library${COLOR_OFF}"
  cmake -S . -B "$BUILD_PATH" $TOOL_CHAIN \
                            $EXTRA_CMAKE_FLAGS \
                            -DCMAKE_INSTALL_PREFIX="$INSTALL_DIR/protobuf" \
                            -Dprotobuf_BUILD_TESTS=OFF \
                            -Dprotobuf_BUILD_CONFORMANCE=OFF \
                            -Dprotobuf_BUILD_EXAMPLES=OFF \
                            -Dprotobuf_BUILD_PROTOC_BINARIES=OFF \
                            -DCMAKE_CXX_STANDARD=20
  cmake --build "$BUILD_PATH" --parallel "$NPROC"
  cmake --install "$BUILD_PATH"

  rm -rf "$BUILD_PATH"
  popd >/dev/null

  echo -e "${COLOR_GREEN}protobuf is installed${COLOR_OFF}"
}

install_dav1d() {
  echo -e "${COLOR_GREEN} Building dav1d${COLOR_OFF}"

  BUILD_PATH=$BUILD_DIR/dav1d/build/$PLATFORM

  if [ "$DEEP_CLEANUP" = "true" ] && [ -d "${BUILD_DIR}/dav1d" ]; then
    rm -rf "$BUILD_DIR/dav1d"
  elif [ "$CLEANUP" = "true" ]; then
    rm -rf "$BUILD_PATH"
  fi

  if [ ! -d "${BUILD_DIR}/dav1d" ]; then
    local COMMIT="1.5.3"
    clone_repo https://github.com/videolan/dav1d.git "$BUILD_DIR/dav1d" "$COMMIT"
  fi

  local LIST_LIBS
  if [ "${PLATFORM}" = "linux" ]; then
    LIST_LIBS=$(ls "$INSTALL_DIR/dav1d/lib/x86_64-linux-gnu/libdav1d.a" 2>/dev/null || true)
  else
    LIST_LIBS=$(ls "$INSTALL_DIR/dav1d/lib/libdav1d.a" 2>/dev/null || true)
  fi
  if [ -n "$LIST_LIBS" ]; then
    echo -e "${COLOR_GREEN}dav1d is already installed${COLOR_OFF}"
    return 0
  fi

  local CROSS_FILE=""
  if [ "$PLATFORM" = "ios" ]; then
    CROSS_FILE="--cross-file=${BUILD_DIR}/dav1d/package/crossfiles/arm64-iPhoneOS.meson"
  elif [ "$PLATFORM" = "android" ]; then
    CROSS_FILE="--cross-file=${BUILD_DIR}/dav1d/package/crossfiles/aarch64-android.meson"
  fi

  pushd "$BUILD_DIR/dav1d" >/dev/null
  rm -rf "$BUILD_PATH" && mkdir -p "$BUILD_PATH"

  meson setup "$BUILD_PATH" . --prefix="$INSTALL_DIR/dav1d" $CROSS_FILE \
                              --default-library=static \
                              -Db_staticpic=true \
                              -Dtestdata_tests=false \
                              -Denable_docs=false \
                              -Dcpp_std=c++20
  ninja -C "$BUILD_PATH"
  ninja -C "$BUILD_PATH" install

  rm -rf "$BUILD_PATH"
  popd >/dev/null

  echo -e "${COLOR_GREEN}dav1d is installed${COLOR_OFF}"
}

install_openh264() {
  echo -e "${COLOR_GREEN} Building openh264${COLOR_OFF}"

  if [ "$DEEP_CLEANUP" = "true" ] && [ -d "${BUILD_DIR}/openh264" ]; then
    rm -rf "$BUILD_DIR/openh264"
  fi

  if [ ! -d "${BUILD_DIR}/openh264" ]; then
    local COMMIT="v2.6.0"
    clone_repo https://github.com/cisco/openh264.git "$BUILD_DIR/openh264" "$COMMIT"
  fi

  if [ -f "$INSTALL_DIR/openh264/lib/libopenh264.a" ]; then
    echo -e "${COLOR_GREEN}openh264 is already installed${COLOR_OFF}"
    return 0
  fi

  local CONFIG_OPTIONS="PREFIX=$INSTALL_DIR/openh264"

  if [ "$PLATFORM" = "linux" ]; then
    CONFIG_OPTIONS="$CONFIG_OPTIONS CFLAGS=\"-fPIC\" CXXFLAGS=\"-fPIC\""
  elif [ "$PLATFORM" = "android" ]; then
    CONFIG_OPTIONS="$CONFIG_OPTIONS OS=android ARCH=arm64 NDKROOT=$ANDROID_NDK_HOME TARGET=android-${ANDROID_API} NDKLEVEL=$ANDROID_API"
  elif [ "$PLATFORM" = "ios" ]; then
    CONFIG_OPTIONS="$CONFIG_OPTIONS OS=ios ARCH=arm64 SDK_MIN=$MIOS_VERSION_MIN"
  elif [ "$PLATFORM" = "mac" ]; then
    CONFIG_OPTIONS="$CONFIG_OPTIONS ARCH=arm64 SDK_MIN=$MMACOSX_VERSION_MIN"
  fi

  pushd "$BUILD_DIR/openh264" >/dev/null

  echo -e "${COLOR_GREEN} Building with config: $CONFIG_OPTIONS${COLOR_OFF}"
  make $CONFIG_OPTIONS -j"$NPROC" || true
  make $CONFIG_OPTIONS install-headers install-shared install-static || make $CONFIG_OPTIONS install
  make clean

  popd >/dev/null

  echo -e "${COLOR_GREEN}openh264 is installed${COLOR_OFF}"
}

install_ffmpeg() {
  echo -e "${COLOR_GREEN} Building ffmpeg${COLOR_OFF}"

  BUILD_PATH=$BUILD_DIR/ffmpeg/build/$PLATFORM

  if [ "$DEEP_CLEANUP" = "true" ] && [ -d "${BUILD_DIR}/ffmpeg" ]; then
    rm -rf "$BUILD_DIR/ffmpeg"
  elif [ "$CLEANUP" = "true" ]; then
    rm -rf "$BUILD_PATH"
  fi

  if [ ! -d "${BUILD_DIR}/ffmpeg" ]; then
    local COMMIT="n5.1.6"
    clone_repo https://github.com/FFmpeg/FFmpeg.git "$BUILD_DIR/ffmpeg" "$COMMIT"
  fi

  if [ -d "$INSTALL_DIR/ffmpeg/lib" ] && [ -n "$(ls "$INSTALL_DIR/ffmpeg/lib/libav"* 2>/dev/null || true)" ]; then
    echo -e "${COLOR_GREEN}ffmpeg is already installed${COLOR_OFF}"
    return 0
  fi

  local CONFIG_OPTIONS=(
    --prefix="${INSTALL_DIR}/ffmpeg"
    --disable-debug
    --disable-programs
    --enable-small
    --disable-x86asm
    --disable-asm
    --disable-gpl
    --disable-shared
    --enable-static
    --disable-iconv
    --disable-avdevice
    --disable-everything
    --disable-filters
    --disable-muxers
    --disable-demuxers
    --disable-decoders
    --disable-vulkan
    --disable-hwaccels
    --disable-v4l2-m2m
    --disable-linux-perf
    --enable-decoder=h264
    --disable-doc
  )

  if [ "$PLATFORM" = "android" ]; then
    CONFIG_OPTIONS+=(
      --enable-cross-compile
      --target-os=android
      --arch=aarch64
      --cpu=armv8-a
      --disable-asm
      --disable-neon
      --sysroot="${ANDROID_TOOLCHAIN_DIR}/sysroot"
      --ar="${ANDROID_TOOLCHAIN_DIR}/bin/llvm-ar"
      --ranlib="${ANDROID_TOOLCHAIN_DIR}/bin/llvm-ranlib"
      --strip="${ANDROID_TOOLCHAIN_DIR}/bin/llvm-strip"
      --nm="${ANDROID_TOOLCHAIN_DIR}/bin/llvm-nm"
      --cc="${ANDROID_TOOLCHAIN_DIR}/bin/aarch64-linux-android${ANDROID_API}-clang"
      --ld="${ANDROID_TOOLCHAIN_DIR}/bin/aarch64-linux-android${ANDROID_API}-clang"
      --extra-cflags="-fPIC"
    )
  elif [ "$PLATFORM" = "linux" ]; then
    CONFIG_OPTIONS+=(
      --extra-cflags="-fPIC"
      --extra-cxxflags="-fPIC"
    )
  elif [ "$PLATFORM" = "ios" ]; then
    local IOS_SDK_PATH=$(xcrun --sdk iphoneos --show-sdk-path | tr -d '\n')
    local IOS_CLANG_PATH=$(xcrun --sdk iphoneos -f clang | tr -d '\n')
    local IOS_FLAGS="-arch arm64 -isysroot ${IOS_SDK_PATH} -mios-version-min=${MIOS_VERSION_MIN}"

    CONFIG_OPTIONS+=(
      --arch=aarch64
      --enable-neon
      --target-os=darwin
      --enable-cross-compile
      --cc="${IOS_CLANG_PATH}"
      --cxx="${IOS_CLANG_PATH}++"
      --sysroot="${IOS_SDK_PATH}"
      --extra-cflags="${IOS_FLAGS}"
      --extra-cxxflags="${IOS_FLAGS}"
      --extra-ldflags="${IOS_FLAGS}"
    )
  elif [ "$PLATFORM" = "mac" ]; then
    local MACOS_SDK_PATH=$(xcrun --show-sdk-path | tr -d '\n')
    local MAC_FLAGS="-arch arm64 -fPIC -isysroot ${MACOS_SDK_PATH} -mmacosx-version-min=${MMACOSX_VERSION_MIN}"

    CONFIG_OPTIONS+=(
      --enable-cross-compile
      --arch=aarch64
      --target-os=darwin
      --enable-neon
      --disable-asm
      --cc=clang
      --cxx=clang++
      --ar=ar
      --ranlib=ranlib
      --strip=strip
      --extra-cflags="${MAC_FLAGS}"
      --extra-cxxflags="${MAC_FLAGS}"
      --extra-ldflags="${MAC_FLAGS}"
    )
  fi

  pushd "$BUILD_DIR/ffmpeg" >/dev/null
  mkdir -p "$BUILD_PATH"
  pushd "$BUILD_PATH" >/dev/null

  echo -e "${COLOR_GREEN} Configuring ffmpeg${COLOR_OFF}"
  ../../configure "${CONFIG_OPTIONS[@]}"

  echo -e "${COLOR_GREEN} Building ffmpeg${COLOR_OFF}"
  make -j"$NPROC" -s V=0
  make install

  popd >/dev/null
  popd >/dev/null
  rm -rf "$BUILD_PATH"

  echo -e "${COLOR_GREEN}ffmpeg is installed${COLOR_OFF}"
}

install_libvpx() {
  echo -e "${COLOR_GREEN} Building libvpx${COLOR_OFF}"

  BUILD_PATH=$BUILD_DIR/libvpx/build/$PLATFORM

  if [ "$DEEP_CLEANUP" = "true" ] && [ -d "${BUILD_DIR}/libvpx" ]; then
    rm -rf "$BUILD_DIR/libvpx"
  elif [ "$CLEANUP" = "true" ]; then
    rm -rf "$BUILD_PATH"
  fi

  if [ ! -d "${BUILD_DIR}/libvpx" ]; then
    local COMMIT="v1.15.2"
    clone_repo https://github.com/webmproject/libvpx.git "$BUILD_DIR/libvpx" "$COMMIT"
  fi

  if [ -f "$INSTALL_DIR/libvpx/lib/libvpx.a" ]; then
    echo -e "${COLOR_GREEN}libvpx is already installed${COLOR_OFF}"
    return 0
  fi

  pushd "$BUILD_DIR/libvpx" >/dev/null
  rm -rf "$BUILD_PATH" && mkdir -p "$BUILD_PATH"
  pushd "$BUILD_PATH" >/dev/null

  local CONFIG_OPTIONS="--prefix=${INSTALL_DIR}/libvpx
                    --disable-examples
                    --disable-tools
                    --disable-docs
                    --disable-unit-tests
                    --enable-static
                    --disable-shared"

  if [ "$PLATFORM" = "android" ]; then
    CONFIG_OPTIONS="${CONFIG_OPTIONS} --target=arm64-android-gcc
                                      --disable-runtime-cpu-detect"

    AR=${ANDROID_TOOLCHAIN_DIR}/bin/llvm-ar \
    RANLIB=${ANDROID_TOOLCHAIN_DIR}/bin/llvm-ranlib \
    STRIP=${ANDROID_TOOLCHAIN_DIR}/bin/llvm-strip \
    LD=${ANDROID_TOOLCHAIN_DIR}/bin/aarch64-linux-android${ANDROID_API}-clang \
    CC=${ANDROID_TOOLCHAIN_DIR}/bin/aarch64-linux-android${ANDROID_API}-clang \
    CXX=${ANDROID_TOOLCHAIN_DIR}/bin/aarch64-linux-android${ANDROID_API}-clang++ \
    CFLAGS="--target=aarch64-linux-android${ANDROID_API} --sysroot=${ANDROID_TOOLCHAIN_DIR}/sysroot -fPIC" \
    CXXFLAGS="--target=aarch64-linux-android${ANDROID_API} --sysroot=${ANDROID_TOOLCHAIN_DIR}/sysroot -fPIC" \
    LDFLAGS="--target=aarch64-linux-android${ANDROID_API} --sysroot=${ANDROID_TOOLCHAIN_DIR}/sysroot" \
    ../../configure ${CONFIG_OPTIONS}
  elif [ "$PLATFORM" = "ios" ]; then
    local IOS_SDK_PATH=$(xcrun -sdk iphoneos --show-sdk-path | tr -d '\n')
    local IOS_CLANG_PATH=$(xcrun -sdk iphoneos -f clang | tr -d '\n')

    CONFIG_OPTIONS="${CONFIG_OPTIONS} --target=arm64-darwin-gcc"

    CC=${IOS_CLANG_PATH} \
    CXX=${IOS_CLANG_PATH}++ \
    CFLAGS="-arch arm64 -mios-version-min=10.0 -isysroot ${IOS_SDK_PATH} -mios-version-min=${MIOS_VERSION_MIN}" \
    CXXFLAGS="-arch arm64 -mios-version-min=10.0 -isysroot ${IOS_SDK_PATH} -mios-version-min=${MIOS_VERSION_MIN}" \
    ../../configure ${CONFIG_OPTIONS}
  elif [ "$PLATFORM" = "mac" ]; then
    local MACOS_SDK_PATH=$(xcrun --show-sdk-path | tr -d '\n')

    CC=clang \
    CXX=clang++ \
    CFLAGS="-arch arm64 -isysroot ${MACOS_SDK_PATH} -mmacosx-version-min=${MMACOSX_VERSION_MIN}" \
    CXXFLAGS="-arch arm64 -isysroot ${MACOS_SDK_PATH} -mmacosx-version-min=${MMACOSX_VERSION_MIN}" \
    ../../configure ${CONFIG_OPTIONS}
  elif [ "$PLATFORM" = "linux" ]; then
    CFLAGS="-fPIC" CXXFLAGS="-fPIC" ../../configure ${CONFIG_OPTIONS}
  else
    ../../configure ${CONFIG_OPTIONS}
  fi

  echo -e "${COLOR_GREEN} Building libvpx${COLOR_OFF}"
  make -j"$NPROC"
  make install

  popd >/dev/null
  popd >/dev/null
  rm -rf "$BUILD_PATH"

  echo -e "${COLOR_GREEN}libvpx is installed${COLOR_OFF}"
}

install_spdlog() {
  echo -e "${COLOR_GREEN} Building spdlog${COLOR_OFF}"

  local SPDLOG_DIR=$SCRIPT_ROOT/examples/third_party/spdlog
  if [ ! -d "$SPDLOG_DIR" ]; then
    local COMMIT="v1.16.0"
    clone_repo https://github.com/gabime/spdlog.git "$SPDLOG_DIR" "$COMMIT"
  else
    echo -e "${COLOR_GREEN}spdlog is already available${COLOR_OFF}"
  fi

  echo -e "${COLOR_GREEN}spdlog is installed${COLOR_OFF}"
}

echo -e "${COLOR_GREEN} Starting dependency installation for platform: $PLATFORM${COLOR_OFF}"

install_abseil_cpp
install_opus
install_aom
install_libjpeg_turbo
install_libyuv
install_protobuf
install_dav1d
install_openh264
install_ffmpeg
install_libvpx

if [ "$PLATFORM" = "linux" ]; then
  install_spdlog
fi

echo -e "${COLOR_GREEN}[ SUCCESS ] All dependencies installed successfully${COLOR_OFF}"