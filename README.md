

# Lightweight Implementation Based on WebRTC M145

This project extracts the core code from WebRTC M145 and rebuilds it using the CMake build system. While fully retaining WebRTC's core capabilities, it maximizes the reduction of redundant code to achieve lightweight packaging.

## Key Features

- **CMake Build System**: Modern and cross-platform build configuration
- **Core WebRTC Functionalities**: H264/VP8/VP9/AV1 video codecs, Opus audio encoding, GCC congestion control, JitterBuffer, NetEQ network equalization, 3A audio algorithms (AEC/ANS/AGC), FEC forward error correction
- **No SDP/ICE Support**: Intentionally excludes SDP, ICE, STUN, DTLS, SCTP for lightweight design
- **Extreme Lightweight**: Entire project size is only ~24MB
- **Cross-Platform**: Supports Linux, Android, iOS, and macOS

## Install Dependencies

### Ubuntu

```bash
sudo apt-get install git cmake g++ gcc nasm pkg-config libpulse-dev libasound2-dev ninja-build meson
```

### macOS

```bash
brew install git cmake nasm pkg-config meson ninja
```

## Build

### Android

```bash
./install-deps.sh --platform android
./gradlew assembleDebug
```

### iOS

```bash
./install-deps.sh --platform ios
mkdir build && cd build
cmake ../ -DPLATFORM=OS64 -DCMAKE_TOOLCHAIN_FILE=../third_party/ios-cmake/ios.toolchain.cmake
```

### Linux

```bash
./install-deps.sh --platform linux
mkdir build && cd build
cmake ../
```

### macOS

```bash
./install-deps.sh --platform mac
mkdir build && cd build
cmake ../ -DPLATFORM=MAC_ARM64 -DCMAKE_TOOLCHAIN_FILE=../third_party/ios-cmake/ios.toolchain.cmake
```

## Versions of Dependent Libraries

| Library | Version |
|---------|---------|
| abseil-cpp | 20250814.1 |
| aom | v3.13.1 |
| dav1d | 1.5.3 |
| ffmpeg | n5.1.6 |
| ios-cmake | 4.5.0 |
| libjpeg-turbo | 3.1.3 |
| libvpx | v1.15.2 |
| libyuv | deeb764b |
| openh264 | v2.6.0 |
| opus | v1.6 |
| protobuf | v21.12 |
| spdlog | v1.16.0 |
