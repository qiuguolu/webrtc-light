#include "push_plain_peer_connection.h"

#include "api/audio_codecs/builtin_audio_encoder_factory.h"
#include "api/make_ref_counted.h"
#include "api/rtp_parameters.h"
#include "api/video/video_source_interface.h"
#include "api/video_codecs/builtin_video_encoder_factory.h"
#include "api/video_codecs/video_codec.h"
#include "api/video_codecs/video_encoder.h"
#include "call/audio_send_stream.h"
#include "direct_transport.h"
#include "media/base/rtp_utils.h"
#include "media_constants.h"
#include "plain_peer_connection.h"
#include "rtc_base/checks.h"

namespace plain {

using namespace webrtc;

constexpr int kOpusMinBitrateBps = 6000;
constexpr int kOpusBitrateFbBps = 32000;

PushPlainPeerConnection::PushPlainPeerConnection(
    PlainPeerConnectionDepencies& deps)
    : PlainPeerConnection(deps),
      video_send_config_(nullptr),
      video_send_stream_(nullptr),
      video_capturer_(std::move(deps.video_capturer_)),
      local_video_renderer_(std::move(deps.local_video_renderer_)),
      video_encoder_factory_(deps.video_encoder_factory
                                 ? std::move(deps.video_encoder_factory)
                                 : CreateBuiltinVideoEncoderFactory()),
      fec_controller_factory_(std::move(deps.fec_controller_factory)),
      audio_send_config_(nullptr),
      audio_send_stream_(nullptr),
      audio_encoder_factory_(deps.audio_encoder_factory
                                 ? std::move(deps.audio_encoder_factory)
                                 : CreateBuiltinAudioEncoderFactory()) {}

PushPlainPeerConnection::~PushPlainPeerConnection() {
  RTC_LOG(LS_INFO) << __FUNCTION__;
}

void PushPlainPeerConnection::Call(Params* params) {
  worker_thread_->BlockingCall([&] {
    params_ = *params;
    if (params_.ss.streams.empty() && params_.ss.infer_streams) {
      FillScalabilitySettings();
    }
    CheckParams();

    remote_address_ = SocketAddress(params_.network.ip, params_.network.port);
    local_address_ = SocketAddress(GetAnyIP(remote_address_.family()), 0);

    CallConfig send_config(env_);
    send_config.network_task_queue_ = network_thread_;
    send_config.network_state_predictor_factory =
        network_state_predictor_factory_.get();
    send_config.network_controller_factory = network_controller_factory_.get();
    send_config.bitrate_config = params_.call.call_bitrate_config;

    if (params_.audio.enabled) {
      InitializeAudioDevice(&send_config);
    }

    call_ = Call::Create(std::move(send_config));

    if (!CreateTransport(DirectTransport::Direction::kSendOnly))
      return;
    SubscribeTransport();

    if (params_.video.enabled) {
      video_capturer_->AddOrUpdateSink(local_video_renderer_.get(),
                                       VideoSinkWants());
      SetupVideo();
      CreateVideoSendStream();
      ConnectVideoSourcesToStream();
    }

    if (params_.audio.enabled) {
      SetupAudio();
      CreateAudioSendStream();
    }

    if (video_send_stream_) {
      video_send_stream_->Start();
    }

    if (audio_send_stream_) {
      audio_send_stream_->Start();
    }
  });
}

void PushPlainPeerConnection::Hangup() {
  worker_thread_->BlockingCall([&] {
    if (video_send_stream_) {
      video_send_stream_->Stop();
      call_->DestroyVideoSendStream(video_send_stream_);
      video_send_stream_ = nullptr;
    }

    if (audio_send_stream_) {
      audio_send_stream_->Stop();
      call_->DestroyAudioSendStream(audio_send_stream_);
      audio_send_stream_ = nullptr;
    }

    if (transport_) {
      UnsubscribeTransport();
      transport_.reset();
    }

    if (call_) {
      call_.reset();
    }
  });
}

void PushPlainPeerConnection::SetupVideo() {
  video_send_config_ =
      std::make_unique<VideoSendStream::Config>(transport_.get());
  video_send_config_->rtp.extmap_allow_mixed = true;

  int num_video_substreams = params_.ss.streams.size();
  RTC_CHECK_GT(num_video_substreams, 0);

  for (size_t i = 0; i < num_video_substreams; ++i) {
    video_send_config_->rtp.ssrcs.push_back(MediaConstants::kVideoSendSsrcs[i]);
  }

  int payload_type;
  if (params_.video.codec == "H264") {
    payload_type = MediaConstants::kPayloadTypeH264;
  } else if (params_.video.codec == "VP8") {
    payload_type = MediaConstants::kPayloadTypeVP8;
  } else if (params_.video.codec == "VP9") {
    payload_type = MediaConstants::kPayloadTypeVP9;
  } else {
  }

  video_send_config_->encoder_settings.encoder_factory =
      video_encoder_factory_.get();
  video_send_config_->encoder_settings.bitrate_allocator_factory =
      bitrate_allocator_factory_.get();

  video_send_config_->rtp.payload_name = params_.video.codec;
  video_send_config_->rtp.payload_type = payload_type;
  video_send_config_->rtp.nack.rtp_history_ms =
      MediaConstants::kNackRtpHistoryMs;

  video_send_config_->rtp.rtx.payload_type =
      MediaConstants::kSendRtxPayloadType;
  for (size_t i = 0; i < num_video_substreams; ++i) {
    video_send_config_->rtp.rtx.ssrcs.push_back(
        MediaConstants::kSendRtxSsrcs[i]);
  }

  video_send_config_->rtp.extensions.clear();

  if (params_.call.send_side_bwe) {
    video_send_config_->rtp.extensions.emplace_back(
        RtpExtension::kTransportSequenceNumberUri,
        MediaConstants::kTransportSequenceNumberExtensionId);
  } else {
    video_send_config_->rtp.extensions.emplace_back(
        RtpExtension::kAbsSendTimeUri, MediaConstants::kAbsSendTimeExtensionId);
  }

  if (params_.call.generic_descriptor) {
    video_send_config_->rtp.extensions.emplace_back(
        RtpExtension::kGenericFrameDescriptorUri00,
        MediaConstants::kGenericFrameDescriptorExtensionId00);
  }

  if (params_.call.dependency_descriptor) {
    video_send_config_->rtp.extensions.emplace_back(
        RtpExtension::kDependencyDescriptorUri,
        MediaConstants::kRtpExtensionDependencyDescriptor);
  }

  video_send_config_->rtp.extensions.emplace_back(
      RtpExtension::kVideoContentTypeUri,
      MediaConstants::kVideoContentTypeExtensionId);
  video_send_config_->rtp.extensions.emplace_back(
      RtpExtension::kVideoTimingUri, MediaConstants::kVideoTimingExtensionId);

  video_encoder_config_.video_format.name = params_.video.codec;
  video_encoder_config_.video_format.parameters = params_.video.sdp_params;
  video_encoder_config_.codec_type =
      PayloadStringToCodecType(params_.video.codec);
  video_encoder_config_.min_transmit_bitrate_bps =
      params_.video.min_transmit_bps;
  video_send_config_->suspend_below_min_bitrate =
      params_.video.suspend_below_min_bitrate;
  video_encoder_config_.number_of_streams = params_.ss.streams.size();

  video_encoder_config_.max_bitrate_bps = 0;
  for (size_t i = 0; i < params_.ss.streams.size(); ++i) {
    video_encoder_config_.max_bitrate_bps +=
        params_.ss.streams[i].max_bitrate_bps;
  }

  video_encoder_config_.simulcast_layers =
      std::vector<VideoStream>(params_.ss.streams.size());
  if (!params_.ss.infer_streams) {
    video_encoder_config_.simulcast_layers = params_.ss.streams;
  }

  video_encoder_config_.spatial_layers = params_.ss.spatial_layers;

  video_encoder_config_.frame_drop_enabled = true;

  if (params_.ss.num_spatial_layers > 1) {
    RTC_CHECK(params_.video.codec == "VP9");
    VideoCodecVP9 vp9_settings = VideoEncoder::GetDefaultVp9Settings();
    vp9_settings.numberOfTemporalLayers =
        static_cast<unsigned char>(params_.video.num_temporal_layers);
    vp9_settings.numberOfSpatialLayers =
        static_cast<unsigned char>(params_.ss.num_spatial_layers);
    vp9_settings.interLayerPred = params_.ss.inter_layer_pred;
    vp9_settings.automaticResizeOn = false;

    video_encoder_config_.encoder_specific_settings =
        make_ref_counted<VideoEncoderConfig::Vp9EncoderSpecificSettings>(
            vp9_settings);
    RTC_DCHECK_EQ(video_encoder_config_.simulcast_layers.size(), 1);
    video_encoder_config_.simulcast_layers[0].min_bitrate_bps = 0;
  } else if (params_.video.automatic_scaling) {
    if (params_.video.codec == "VP8") {
      VideoCodecVP8 vp8_settings = VideoEncoder::GetDefaultVp8Settings();
      vp8_settings.automaticResizeOn = true;
      video_encoder_config_.encoder_specific_settings =
          make_ref_counted<VideoEncoderConfig::Vp8EncoderSpecificSettings>(
              vp8_settings);
    } else if (params_.video.codec == "VP9") {
      VideoCodecVP9 vp9_settings = VideoEncoder::GetDefaultVp9Settings();
      vp9_settings.automaticResizeOn = params_.ss.num_spatial_layers == 1;
      video_encoder_config_.encoder_specific_settings =
          make_ref_counted<VideoEncoderConfig::Vp9EncoderSpecificSettings>(
              vp9_settings);
    } else if (params_.video.codec == "H264") {
      // Quality scaling is always on for H.264.
    } else if (params_.video.codec == "AV1") {
    } else {
      RTC_DCHECK_NOTREACHED() << "Automatic scaling not supported for codec "
                              << params_.video.codec;
    }
  } else {
    if (params_.video.codec == "VP8") {
      VideoCodecVP8 vp8_settings = VideoEncoder::GetDefaultVp8Settings();
      vp8_settings.automaticResizeOn = false;
      video_encoder_config_.encoder_specific_settings =
          make_ref_counted<VideoEncoderConfig::Vp8EncoderSpecificSettings>(
              vp8_settings);
    } else if (params_.video.codec == "VP9") {
      VideoCodecVP9 vp9_settings = VideoEncoder::GetDefaultVp9Settings();
      vp9_settings.automaticResizeOn = false;
      video_encoder_config_.encoder_specific_settings =
          make_ref_counted<VideoEncoderConfig::Vp9EncoderSpecificSettings>(
              vp9_settings);
    } else if (params_.video.codec == "H264") {
      video_encoder_config_.encoder_specific_settings = nullptr;
    }
  }

  bool decode_all_receive_streams =
      params_.ss.selected_stream == params_.ss.streams.size();

  if (params_.video.flexfec) {
    if (decode_all_receive_streams) {
      SetSendFecConfig(video_send_config_->rtp.ssrcs);
    } else {
      SetSendFecConfig(
          {MediaConstants::kVideoSendSsrcs[params_.ss.selected_stream]});
    }
  }

  if (params_.video.ulpfec) {
    video_send_config_->rtp.ulpfec.red_payload_type =
        MediaConstants::kRedPayloadType;
    video_send_config_->rtp.ulpfec.ulpfec_payload_type =
        MediaConstants::kUlpfecPayloadType;
    video_send_config_->rtp.ulpfec.red_rtx_payload_type =
        MediaConstants::kRtxRedPayloadType;
  }
}

void PushPlainPeerConnection::CreateVideoSendStream() {
  RTC_DCHECK(video_send_stream_ == nullptr);

  video_send_stream_ = call_->CreateVideoSendStream(
      video_send_config_->Copy(), video_encoder_config_.Copy());
}

void PushPlainPeerConnection::ConnectVideoSourcesToStream() {
  DegradationPreference degradation_preference =
      DegradationPreference::MAINTAIN_FRAMERATE;
  video_send_stream_->SetSource(video_capturer_.get(), degradation_preference);
}

void PushPlainPeerConnection::SetupAudio() {
  AudioSendStream::Config audio_send_config(transport_.get());
  audio_send_config.rtp.ssrc = MediaConstants::kAudioSendSsrc;
  audio_send_config.rtp.extensions.clear();
  audio_send_config.send_codec_spec = AudioSendStream::Config::SendCodecSpec(
      MediaConstants::kAudioSendPayloadType,
      {"OPUS",
       48000,
       2,
       {{"usedtx", (params_.audio.dtx ? "1" : "0")}, {"stereo", "1"}}});

  if (params_.call.send_side_bwe) {
    audio_send_config.rtp.extensions.push_back(
        RtpExtension(RtpExtension::kTransportSequenceNumberUri,
                     MediaConstants::kTransportSequenceNumberExtensionId));
    audio_send_config.min_bitrate_bps = kOpusMinBitrateBps;
    audio_send_config.max_bitrate_bps = kOpusBitrateFbBps;
    audio_send_config.audio_network_adaptor_config = params_.audio.ana_config;
  }

  audio_send_config.encoder_factory = audio_encoder_factory_;

  audio_send_config_ = audio_send_config;
}

void PushPlainPeerConnection::CreateAudioSendStream() {
  RTC_CHECK(audio_send_stream_ == nullptr);
  audio_send_stream_ = call_->CreateAudioSendStream(audio_send_config_);
}

void PushPlainPeerConnection::SetSendFecConfig(
    std::vector<uint32_t> video_send_ssrcs) {
  video_send_config_->rtp.flexfec.payload_type =
      MediaConstants::kFlexfecPayloadType;
  video_send_config_->rtp.flexfec.ssrc = MediaConstants::kFlexfecSendSsrc;
  video_send_config_->rtp.flexfec.protected_media_ssrcs = video_send_ssrcs;
}

void PushPlainPeerConnection::OnPacketReceived(
    webrtc::CopyOnWriteBuffer packet) {
  RtpPacketType packet_type = InferRtpPacketType(
      ArrayView<const uint8_t>(packet.data(), packet.size()));
  if (packet_type == RtpPacketType::kUnknown) {
    RTC_LOG(LS_WARNING) << "Dropping packet with unknown type, size="
                        << packet.size();
    return;
  }

  if (!IsValidRtpPacketSize(packet_type, packet.size())) {
    RTC_LOG(LS_ERROR) << "Dropping incoming"
                      << RtpPacketTypeToString(packet_type)
                      << " packet: wrong size=" << packet.size();
    return;
  }

  if (packet_type == RtpPacketType::kRtcp) {
    if (!call_) {
      RTC_LOG(LS_ERROR) << "Call not initialized, dropping RTCP packet";
      return;
    }
    call_->Receiver()->DeliverRtcpPacket(packet);
    return;
  } else {
    RTC_LOG(LS_ERROR) << "Dropping incoming RTP packet";
  }
}

}  // namespace plain