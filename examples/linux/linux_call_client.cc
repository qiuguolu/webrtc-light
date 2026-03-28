#include "linux_call_client.h"

#include <memory>

#include "absl/flags/flag.h"
#include "api/audio/audio_device.h"
#include "api/audio/create_audio_device_module.h"
#include "api/audio_codecs/builtin_audio_decoder_factory.h"
#include "api/audio_codecs/builtin_audio_encoder_factory.h"
#include "api/environment/environment_factory.h"
#include "api/field_trials.h"
#include "api/video_codecs/builtin_video_decoder_factory.h"
#include "api/video_codecs/builtin_video_encoder_factory.h"
#include "api/video_codecs/video_codec.h"
#include "plain_peer_connection.h"
#include "pull_plain_peer_connection.h"
#include "push_plain_peer_connection.h"
#include "rtc_base/logging.h"
#include "rtc_base/strings/string_builder.h"
#include "rtc_base/thread.h"
#include "test/vcm_capturer.h"
#include "test/video_renderer.h"

ABSL_FLAG(int, width, 640, "Video width.");

ABSL_FLAG(int, height, 480, "Video height.");

ABSL_FLAG(int, fps, 30, "Frames per second.");

ABSL_FLAG(int, capture_device_index, 0, "Capture device to select");

ABSL_FLAG(int, min_bitrate, 50, "Call and stream min bitrate in kbps.");

ABSL_FLAG(int, start_bitrate, 300, "Call start bitrate in kbps.");

ABSL_FLAG(int, target_bitrate, 800, "Stream target bitrate in kbps.");

ABSL_FLAG(int, max_bitrate, 800, "Call and stream max bitrate in kbps.");

ABSL_FLAG(bool,
          suspend_below_min_bitrate,
          false,
          "Suspends video below the configured min bitrate.");

ABSL_FLAG(int,
          inter_layer_pred,
          2,
          "Inter-layer prediction mode. "
          "0 - enabled, 1 - disabled, 2 - enabled only for key pictures.");

ABSL_FLAG(std::string, codec, "VP8", "Video codec to use.");

ABSL_FLAG(std::string,
          rtc_event_log_name,
          "",
          "Filename for rtc event log. Two files "
          "with \"_send\" and \"_recv\" suffixes will be created.");

ABSL_FLAG(int,
          selected_stream,
          0,
          "ID of the stream to show. "
          "Set to the number of streams to show them all.");

ABSL_FLAG(int, num_streams, 1, "Number of streams to show.");

ABSL_FLAG(int,
          num_temporal_layers,
          1,
          "Number of temporal layers. Set to 1-4 to override.");

ABSL_FLAG(int, num_spatial_layers, 1, "Number of spatial layers to use.");

ABSL_FLAG(std::string,
          stream0,
          "",
          "Comma separated values describing VideoStream for stream #0.");

ABSL_FLAG(std::string,
          stream1,
          "",
          "Comma separated values describing VideoStream for stream #1.");

ABSL_FLAG(std::string,
          sl0,
          "",
          "Comma separated values describing SpatialLayer for layer #0.");

ABSL_FLAG(std::string,
          sl1,
          "",
          "Comma separated values describing SpatialLayer for layer #1.");

ABSL_FLAG(std::string,
          sl2,
          "",
          "Comma separated values describing SpatialLayer for layer #2.");

ABSL_FLAG(bool, send_side_bwe, true, "Use send-side bandwidth estimation");

ABSL_FLAG(bool, generic_descriptor, false, "Use the generic frame descriptor.");

ABSL_FLAG(bool, dependency_descriptor, false, "Use the dependency descriptor.");

ABSL_FLAG(bool, use_ulpfec, false, "Use RED+ULPFEC forward error correction.");

ABSL_FLAG(bool, use_flexfec, false, "Use FlexFEC forward error correction.");

ABSL_FLAG(bool, audio, false, "Add audio stream");

ABSL_FLAG(bool,
          audio_video_sync,
          false,
          "Sync audio and video stream (no effect if"
          " audio is false)");

ABSL_FLAG(bool,
          audio_dtx,
          false,
          "Enable audio DTX (no effect if audio is false)");

ABSL_FLAG(bool, video, true, "Add video stream");

ABSL_FLAG(std::string, ip, "127.0.0.1", "pull client ip");

ABSL_FLAG(uint16_t, port, 9000, "pull client port");

ABSL_FLAG(std::string,
          force_fieldtrials,
          "",
          "Field trials control experimental feature code which can be forced. "
          "E.g. running with --force_fieldtrials=WebRTC-FooFeature/Enable/"
          " will assign the group Enable to field trial WebRTC-FooFeature.");

namespace plain {
using namespace webrtc;

size_t Width() {
  return static_cast<size_t>(absl::GetFlag(FLAGS_width));
}

size_t Height() {
  return static_cast<size_t>(absl::GetFlag(FLAGS_height));
}

int Fps() {
  return absl::GetFlag(FLAGS_fps);
}

size_t GetCaptureDevice() {
  return static_cast<size_t>(absl::GetFlag(FLAGS_capture_device_index));
}

int MinBitrateKbps() {
  return absl::GetFlag(FLAGS_min_bitrate);
}

int StartBitrateKbps() {
  return absl::GetFlag(FLAGS_start_bitrate);
}

int TargetBitrateKbps() {
  return absl::GetFlag(FLAGS_target_bitrate);
}

int MaxBitrateKbps() {
  return absl::GetFlag(FLAGS_max_bitrate);
}

int NumTemporalLayers() {
  return absl::GetFlag(FLAGS_num_temporal_layers);
}

InterLayerPredMode InterLayerPred() {
  if (absl::GetFlag(FLAGS_inter_layer_pred) == 0) {
    return InterLayerPredMode::kOn;
  } else if (absl::GetFlag(FLAGS_inter_layer_pred) == 1) {
    return InterLayerPredMode::kOff;
  } else {
    RTC_DCHECK_EQ(absl::GetFlag(FLAGS_inter_layer_pred), 2);
    return InterLayerPredMode::kOnKeyPic;
  }
}

std::string CodecName() {
  return absl::GetFlag(FLAGS_codec);
}

int NumStreams() {
  return absl::GetFlag(FLAGS_num_streams);
}

int SelectedStream() {
  return absl::GetFlag(FLAGS_selected_stream);
}

int NumSpatialLayers() {
  return absl::GetFlag(FLAGS_num_spatial_layers);
}

std::string Stream0() {
  return absl::GetFlag(FLAGS_stream0);
}

std::string Stream1() {
  return absl::GetFlag(FLAGS_stream1);
}

std::string SL0() {
  return absl::GetFlag(FLAGS_sl0);
}

std::string SL1() {
  return absl::GetFlag(FLAGS_sl1);
}

std::string SL2() {
  return absl::GetFlag(FLAGS_sl2);
}

std::string IP() {
  return absl::GetFlag(FLAGS_ip);
}

uint16_t Port() {
  return absl::GetFlag(FLAGS_port);
}

std::vector<int> LinuxCallClient::ParseCSV(const std::string& str) {
  std::vector<int> result;
  if (str.empty())
    return result;

  const char* p = str.c_str();
  int value = -1;
  int pos;
  while (*p) {
    if (*p == ',') {
      result.push_back(value);
      value = -1;
      ++p;
      continue;
    }
    RTC_CHECK_EQ(sscanf(p, "%d%n", &value, &pos), 1)
        << "Unexpected non-number value.";
    p += pos;
  }
  result.push_back(value);
  return result;
}

void LinuxCallClient::ParseScalabilitySettings(
    PlainPeerConnection::Params* params,
    int num_streams,
    size_t selected_stream,
    const std::vector<std::string>& stream_descriptors,
    const std::vector<std::string>& sl_descriptors,
    int num_spatial_layers,
    InterLayerPredMode inter_layer_pred) {
  if (!params->ss.infer_streams) {
    RTC_CHECK(params->ss.streams.empty());
    for (const auto& descriptor : stream_descriptors) {
      if (descriptor.empty())
        continue;

      VideoStream stream = PlainPeerConnection::DefaultVideoStream(*params);

      std::vector<int> v = ParseCSV(descriptor);
      if (v[0] != -1)
        stream.width = static_cast<size_t>(v[0]);
      if (v[1] != -1)
        stream.height = static_cast<size_t>(v[1]);
      if (v[2] != -1)
        stream.max_framerate = v[2];
      if (v[3] != -1)
        stream.min_bitrate_bps = v[3];
      if (v[4] != -1)
        stream.target_bitrate_bps = v[4];
      if (v[5] != -1)
        stream.max_bitrate_bps = v[5];
      if (v.size() > 6 && v[6] != -1)
        stream.max_qp = v[6];

      if (v.size() > 7 && v[7] != -1) {
        stream.num_temporal_layers = v[7];
      } else {
        RTC_CHECK_LE(params->video.num_temporal_layers, 2);
      }

      params->ss.streams.push_back(stream);
    }
  }

  params->ss.num_spatial_layers = std::max(1, num_spatial_layers);
  params->ss.selected_stream = selected_stream;
  params->ss.inter_layer_pred = inter_layer_pred;

  RTC_CHECK(params->ss.spatial_layers.empty());

  for (const auto& descriptor : sl_descriptors) {
    if (descriptor.empty())
      continue;

    SpatialLayer sl;
    std::vector<int> v = ParseCSV(descriptor);
    RTC_CHECK_EQ(v.size(), 8);

    SpatialLayer layer = {0};
    layer.width = v[0];
    layer.height = v[1];
    layer.maxFramerate = v[2];
    layer.numberOfTemporalLayers = v[3];
    layer.maxBitrate = v[4];
    layer.minBitrate = v[5];
    layer.targetBitrate = v[6];
    layer.qpMax = v[7];
    layer.active = true;

    params->ss.spatial_layers.push_back(layer);
  }
}

LinuxCallClient::LinuxCallClient()
    : env_(CreateEnvironment(std::make_unique<FieldTrials>(
          absl::GetFlag(FLAGS_force_fieldtrials)))),
      worker_thread_(Thread::Create()),
      network_thread_(Thread::CreateWithSocketServer()) {
  worker_thread_->Start();
}

LinuxCallClient::~LinuxCallClient() {
  RTC_LOG(LS_INFO) << __FUNCTION__;
}

void LinuxCallClient::Run(Role role) {
  BitrateConstraints call_bitrate_config;
  call_bitrate_config.min_bitrate_bps = MinBitrateKbps() * 1000;
  call_bitrate_config.start_bitrate_bps = StartBitrateKbps() * 1000;
  call_bitrate_config.max_bitrate_bps = -1;

  params_.call.send_side_bwe = absl::GetFlag(FLAGS_send_side_bwe);
  params_.call.generic_descriptor = absl::GetFlag(FLAGS_generic_descriptor);
  params_.call.dependency_descriptor =
      absl::GetFlag(FLAGS_dependency_descriptor);
  params_.call.call_bitrate_config = call_bitrate_config;

  params_.video.enabled = absl::GetFlag(FLAGS_video);
  params_.video.width = Width();
  params_.video.height = Height();
  params_.video.fps = Fps();
  params_.video.min_bitrate_bps = MinBitrateKbps() * 1000;
  params_.video.target_bitrate_bps = TargetBitrateKbps() * 1000;
  params_.video.max_bitrate_bps = MaxBitrateKbps() * 1000;
  params_.video.suspend_below_min_bitrate =
      absl::GetFlag(FLAGS_suspend_below_min_bitrate);
  params_.video.codec = CodecName();
  params_.video.num_temporal_layers = NumTemporalLayers();
  params_.video.min_transmit_bps = 0;
  params_.video.ulpfec = absl::GetFlag(FLAGS_use_ulpfec);
  params_.video.flexfec = absl::GetFlag(FLAGS_use_flexfec);
  params_.video.automatic_scaling = NumStreams() < 2;
  params_.video.capture_device_index = GetCaptureDevice();
  params_.video.num_streams = NumStreams();
  params_.audio.enabled = absl::GetFlag(FLAGS_audio);
  params_.audio.sync_video = absl::GetFlag(FLAGS_audio_video_sync);
  params_.audio.dtx = absl::GetFlag(FLAGS_audio_dtx);

  params_.network.ip = IP();
  params_.network.port = Port();

  if (NumStreams() > 1 && Stream0().empty() && Stream1().empty()) {
    params_.ss.infer_streams = true;
  }

  std::vector<std::string> stream_descriptors;
  stream_descriptors.push_back(Stream0());
  stream_descriptors.push_back(Stream1());

  std::vector<std::string> SL_descriptors;
  SL_descriptors.push_back(SL0());
  SL_descriptors.push_back(SL1());
  SL_descriptors.push_back(SL2());

  ParseScalabilitySettings(&params_, NumStreams(), SelectedStream(),
                           stream_descriptors, SL_descriptors,
                           NumSpatialLayers(), InterLayerPred());

  PlainPeerConnectionDepencies deps(env_);

  deps.worker_thread = worker_thread_.get();
  deps.network_thread = network_thread_.get();

  if (params_.audio.enabled) {
    deps.adm =
        CreateAudioDeviceModule(env_, AudioDeviceModule::kPlatformDefaultAudio);
  }

  if (role == Role::kPush) {
    if (params_.video.enabled) {
      auto capturer = test::VcmCapturer::Create(
          params_.video.width, params_.video.height, params_.video.fps,
          params_.video.capture_device_index);
      if (!capturer) {
        RTC_LOG(LS_ERROR) << "vcm capturer create error";
        return;
      }

      deps.video_encoder_factory = CreateBuiltinVideoEncoderFactory();
      deps.local_video_renderer_.reset(test::VideoRenderer::Create(
          "PushClient", params_.video.width, params_.video.height));
      deps.video_capturer_.reset(capturer);
    }

    if (params_.audio.enabled) {
      deps.audio_encoder_factory = CreateBuiltinAudioEncoderFactory();
    }

    plain_peer_connection_ = std::make_unique<PushPlainPeerConnection>(deps);
  }

  if (role == Role::kPull) {
    if (params_.video.enabled) {
      deps.video_decoder_factory = CreateBuiltinVideoDecoderFactory();

      bool decode_all_receive_streams = SelectedStream() == NumStreams();
      if (decode_all_receive_streams) {
        for (size_t stream_id = 0; stream_id < NumStreams(); stream_id++) {
          StringBuilder oss;
          oss << "PullClient - Stream #" << static_cast<int>(stream_id);
          deps.remote_video_renderers_.emplace_back(test::VideoRenderer::Create(
              oss.str().c_str(), params_.video.width, params_.video.height));
        }
      } else {
        StringBuilder oss;
        oss << "PullClient - Stream #" << params_.ss.selected_stream;
        deps.remote_video_renderers_.emplace_back(test::VideoRenderer::Create(
            oss.str().c_str(), params_.video.width, params_.video.height));
      }
    }

    if (params_.audio.enabled) {
      deps.audio_decoder_factory = CreateBuiltinAudioDecoderFactory();
    }

    plain_peer_connection_ = std::make_unique<PullPlainPeerConnection>(deps);
  }

  plain_peer_connection_->Call(&params_);
  PressEnterToContinue();
  plain_peer_connection_->Hangup();
}

void LinuxCallClient::PressEnterToContinue() {
  RTC_LOG(LS_INFO) << ">> Press ENTER to continue ...";
  while (getc(stdin) != '\n' && !feof(stdin))
    ;
}

}  // namespace plain