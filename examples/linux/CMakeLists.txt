cmake_minimum_required(VERSION 3.16)

project(plain_peer_connection LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(${PROJECT_NAME}
	${PROJECT_SOURCE_DIR}/main.cc
	${PROJECT_SOURCE_DIR}/linux_call_client.cc
	${PROJECT_SOURCE_DIR}/../direct_transport.cc
	${PROJECT_SOURCE_DIR}/../plain_peer_connection.cc
	${PROJECT_SOURCE_DIR}/../pull_plain_peer_connection.cc
	${PROJECT_SOURCE_DIR}/../push_plain_peer_connection.cc
	${PROJECT_SOURCE_DIR}/../spdlog_sink.cc
)

add_subdirectory(../third_party/spdlog ${CMAKE_CURRENT_BINARY_DIR}/spdlog)
add_subdirectory(../../ ${CMAKE_CURRENT_BINARY_DIR}/webrtc-light)

target_include_directories(${PROJECT_NAME} PRIVATE 
	${PROJECT_SOURCE_DIR}/../
	${PROJECT_SOURCE_DIR}/../../
	${PROJECT_SOURCE_DIR}/../../third_party/abseil-cpp
	${PROJECT_SOURCE_DIR}/third_party/spdlog/include
)

target_compile_options(${PROJECT_NAME} PRIVATE "-w" "-g")

target_compile_definitions(${PROJECT_NAME} PRIVATE
	RTC_DAV1D_IN_INTERNAL_DECODER_FACTORY
	RTC_ENABLE_VP9
	RTC_USE_LIBAOM_AV1_ENCODER
	SPDLOG_ACTIVE_LEVEL=0
	SPDLOG_COMPILED_LIB
	WEBRTC_LINUX
	WEBRTC_POSIX
	WEBRTC_USE_H264
)

set(LIB_PATH ${PROJECT_SOURCE_DIR}/../../third_party/install/linux)
target_link_libraries(${PROJECT_NAME} PRIVATE
    ${LIB_PATH}/aom/lib/libaom.a
    ${LIB_PATH}/dav1d/lib/x86_64-linux-gnu/libdav1d.a
    ${LIB_PATH}/ffmpeg/lib/libavcodec.a
    ${LIB_PATH}/ffmpeg/lib/libavutil.a
    ${LIB_PATH}/ffmpeg/lib/libswscale.a
    ${LIB_PATH}/libvpx/lib/libvpx.a
    ${LIB_PATH}/libyuv/lib/libyuv.a
    ${LIB_PATH}/libjpeg-turbo/lib/libjpeg.a
    ${LIB_PATH}/openh264/lib/libopenh264.a
    ${LIB_PATH}/opus/lib/libopus.a
    ${LIB_PATH}/protobuf/lib/libprotobuf.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_parse.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_usage.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_usage_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_marshalling.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_commandlineflag.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_commandlineflag_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_private_handle_accessor.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_reflection.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_config.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_flags_program_name.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_synchronization.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_graphcycles_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_kernel_timeout_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_malloc_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_time.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_time_zone.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_hash.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_city.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_raw_hash_set.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_hashtablez_sampler.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_stacktrace.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_symbolize.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_debugging_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_demangle_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_demangle_rust.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_decode_rust_punycode.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_utf8_for_code_point.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_spinlock_wait.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_base.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_str_format_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_strings.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_strings_internal.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_throw_delegate.a
    ${LIB_PATH}/abseil-cpp/lib/libabsl_raw_logging_internal.a
)

target_link_libraries(${PROJECT_NAME}  PRIVATE
	webrtc-light
	dl
	spdlog
	pthread
	GL
	GLX
	X11
)