cmake_minimum_required(VERSION 3.16)

project(webrtc-light LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(LIB_BASE_PATH ${CMAKE_CURRENT_LIST_DIR}/third_party/install)
if(PLATFORM STREQUAL "MAC_ARM64")
    set(IS_MAC ON)
    set(LIB_PATH ${LIB_BASE_PATH}/mac)
elseif(PLATFORM STREQUAL "OS64")
    set(IS_IOS ON)
    set(LIB_PATH ${LIB_BASE_PATH}/ios)
elseif(ANDROID)
    set(IS_ANDROID ON)
    set(LIB_PATH ${LIB_BASE_PATH}/android)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
    set(IS_LINUX ON)
    set(LIB_PATH ${LIB_BASE_PATH}/linux)
else()
    message(FATAL_ERROR "Unsupported platform")
endif()

set(Protobuf_PROTOC_EXECUTABLE ${CMAKE_CURRENT_LIST_DIR}/third_party/install/bin/protoc)
set(Protobuf_INCLUDE_DIR ${LIB_PATH}/protobuf/include)
set(protobuf_MODULE_COMPATIBLE TRUE)

include(FindProtobuf)

set(proto_files 
	${PROJECT_SOURCE_DIR}/modules/audio_coding/audio_network_adaptor/config.proto
	${PROJECT_SOURCE_DIR}/modules/audio_coding/audio_network_adaptor/debug_dump.proto
)

set(GEN_PROTO_FILES "")
foreach(proto ${proto_files})
    get_filename_component(name ${proto} NAME_WLE)
    get_filename_component(dir  ${proto} DIRECTORY)
    file(RELATIVE_PATH rel_dir ${PROJECT_SOURCE_DIR} ${dir})

    set(PROTO_HDRS "${CMAKE_CURRENT_BINARY_DIR}/${rel_dir}/${name}.pb.h")
    set(PROTO_SRCS "${CMAKE_CURRENT_BINARY_DIR}/${rel_dir}/${name}.pb.cc")

    add_custom_command(
        OUTPUT  ${PROTO_HDRS} ${PROTO_SRCS}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/${rel_dir}"
        COMMAND ${Protobuf_PROTOC_EXECUTABLE} --cpp_out=${CMAKE_CURRENT_BINARY_DIR} -I${PROJECT_SOURCE_DIR} -I${dir} ${proto}
        DEPENDS ${proto} ${Protobuf_PROTOC_EXECUTABLE}
        COMMENT "Generating protobuf: ${name}.proto"
        VERBATIM
    )
    list(APPEND GEN_PROTO_FILES ${PROTO_SRCS} ${PROTO_HDRS})
endforeach()

include(webrtc.cmake)
if(IS_ANDROID)
    add_library(${PROJECT_NAME} SHARED ${webrtc_sources} ${GEN_PROTO_FILES})
else()
    add_library(${PROJECT_NAME} STATIC ${webrtc_sources} ${GEN_PROTO_FILES})
endif()

target_compile_options(${PROJECT_NAME} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>: -fpermissive>
    $<$<CONFIG:Debug>:-Wall -g>
)

if(IS_LINUX AND CMAKE_SYSTEM_PROCESSOR MATCHES "(x86)|(X86)|(amd64)|(AMD64)")
    target_compile_options(${PROJECT_NAME} PRIVATE
        $<$<COMPILE_LANGUAGE:C>:   -mfma -mavx2>
        $<$<COMPILE_LANGUAGE:CXX>: -mfma -mavx2>
    )
endif()

target_compile_definitions(${PROJECT_NAME} PRIVATE
	RTC_DAV1D_IN_INTERNAL_DECODER_FACTORY
	# RTC_DCHECK_IS_ON
	# RTC_DISABLE_TRACE_EVENTS
	RTC_ENABLE_VP9
	RTC_USE_LIBAOM_AV1_ENCODER
	WEBRTC_APM_DEBUG_DUMP=0
	WEBRTC_INCLUDE_INTERNAL_AUDIO_DEVICE
	# WEBRTC_DUMMY_FILE_DEVICES
	WEBRTC_OPUS_SUPPORT_120MS_PTIME=0
	WEBRTC_OPUS_VARIABLE_COMPLEXITY=0
	WEBRTC_POSIX
	WEBRTC_USE_H264
    WEBRTC_USE_BUILTIN_OPUS
    RTC_ENABLE_H265
    WEBRTC_ENABLE_PROTOBUF
)

if(IS_LINUX)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
	    WEBRTC_LINUX
        WEBRTC_ENABLE_LINUX_ALSA
        WEBRTC_ENABLE_LINUX_PULSE
    )
elseif(IS_ANDROID)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        WEBRTC_LINUX
        WEBRTC_ANDROID
        WEBRTC_ARCH_ARM64
        # WEBRTC_AUDIO_DEVICE_INCLUDE_ANDROID_AAUDIO
    )
elseif(IS_MAC)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        WEBRTC_MAC
    )
elseif(IS_IOS)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        WEBRTC_MAC
        WEBRTC_IOS
    )
endif()

target_include_directories(${PROJECT_NAME} PRIVATE
    ${PROJECT_SOURCE_DIR}/
    ${CMAKE_CURRENT_BINARY_DIR}
    ${LIB_PATH}/abseil-cpp/include
    ${LIB_PATH}/aom/include
    ${LIB_PATH}/dav1d/include
    ${LIB_PATH}/ffmpeg/include
    ${LIB_PATH}/libvpx/include
    ${LIB_PATH}/libyuv/include
    ${LIB_PATH}/openh264/include
    ${LIB_PATH}/opus/include
    ${LIB_PATH}/protobuf/include
)

if(IS_ANDROID)
    target_include_directories(${PROJECT_NAME} PRIVATE
		${PROJECT_SOURCE_DIR}/sdk/android/src
		${PROJECT_SOURCE_DIR}/sdk/android/src/third_party/jni_zero
		${ANDROID_NDK}/sources/android/cpufeatures
        ${GENERATED_JNI_DIR}
    )
elseif(IS_MAC OR IS_IOS)
    target_include_directories(${PROJECT_NAME} PRIVATE
        ${PROJECT_SOURCE_DIR}/sdk/objc/
        ${PROJECT_SOURCE_DIR}/sdk/objc/base/
        ${PROJECT_SOURCE_DIR}/sdk/objc/components/video_codec/
        ${PROJECT_SOURCE_DIR}/sdk/objc/native/src/audio/
        ${PROJECT_SOURCE_DIR}/sdk/objc/components/renderer/opengl/
        ${PROJECT_SOURCE_DIR}/sdk/objc/Framework/Classes/Video/
        ${PROJECT_SOURCE_DIR}/modules/third_party/portaudio
    )
endif()

set(DAV1D_LIB_PATH lib)
if(IS_LINUX)
    set(DAV1D_LIB_PATH lib/x86_64-linux-gnu)
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
    ${LIB_PATH}/aom/lib/libaom.a
    ${LIB_PATH}/dav1d/${DAV1D_LIB_PATH}/libdav1d.a
    ${LIB_PATH}/ffmpeg/lib/libavcodec.a
    ${LIB_PATH}/ffmpeg/lib/libavutil.a
    ${LIB_PATH}/ffmpeg/lib/libswscale.a
    ${LIB_PATH}/libvpx/lib/libvpx.a
    ${LIB_PATH}/libyuv/lib/libyuv.a
    ${LIB_PATH}/libjpeg-turbo/lib/libjpeg.a
    ${LIB_PATH}/openh264/lib/libopenh264.a
    ${LIB_PATH}/opus/lib/libopus.a
    ${LIB_PATH}/protobuf/lib/libprotobuf.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_str_format_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_strings.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_strings_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_throw_delegate.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_raw_logging_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_int128.a
)

if(IS_ANDROID)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        android
        # aaudio
        log
        EGL
        GLESv2
        OpenSLES
        libc.a
    )
else()
    target_link_libraries(${PROJECT_NAME} PRIVATE
        pthread
    )
endif()

if(IS_MAC OR IS_IOS)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        "-framework CoreFoundation"
        "-framework CoreGraphics"
        "-framework CoreAudio"
        "-framework CoreVideo"
        "-framework CoreMedia"
        "-framework AudioToolbox"
        "-framework VideoToolbox"
        "-framework AVFoundation"
        "-framework Foundation"
    )

    if(IS_MAC)
        target_link_libraries(${PROJECT_NAME} PRIVATE
            "-framework AppKit"
            "-framework Metal"
            "-framework MetalKit"
        )
    elseif(IS_IOS)
        target_link_libraries(${PROJECT_NAME} PRIVATE
            "-framework UIKit"
            "-framework Metal"
            "-framework OpenGLES"
            "-framework QuartzCore"
            "-framework GLKit"
			"-framework Network"
        )
    endif()
endif()
