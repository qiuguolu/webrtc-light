#include "plain_peer_connection.h"

#include <memory>

#include "api/audio/builtin_audio_processing_builder.h"
#include "api/environment/environment.h"
#include "api/make_ref_counted.h"
#include "api/media_types.h"
#include "api/rtp_headers.h"
#include "api/rtp_parameters.h"
#include "api/task_queue/task_queue_factory.h"
#include "api/video/builtin_video_bitrate_allocator_factory.h"
#include "api/video_codecs/video_codec.h"
#include "api/video_codecs/video_encoder.h"
#include "direct_transport.h"
#include "media/base/media_constants.h"
#include "media/engine/adm_helpers.h"
#include "media_constants.h"
#include "modules/audio_mixer/audio_mixer_impl.h"
#include "modules/rtp_rtcp/source/rtp_util.h"
#include "rtc_base/checks.h"
#include "rtc_base/copy_on_write_buffer.h"
#include "video/config/encoder_stream_factory.h"

namespace plain {

using namespace webrtc;

const std::map<uint8_t, MediaType> PlainPeerConnection::payload_type_map_ = {
    {MediaConstants::kVideoSendPayloadType, MediaType::VIDEO},
    {MediaConstants::kFakeVideoSendPayloadType, MediaType::VIDEO},
    {MediaConstants::kSendRtxPayloadType, MediaType::VIDEO},
    {MediaConstants::kPayloadTypeVP8, MediaType::VIDEO},
    {MediaConstants::kPayloadTypeVP9, MediaType::VIDEO},
    {MediaConstants::kPayloadTypeH264, MediaType::VIDEO},
    {MediaConstants::kPayloadTypeGeneric, MediaType::VIDEO},
    {MediaConstants::kRedPayloadType, MediaType::VIDEO},
    {MediaConstants::kRtxRedPayloadType, MediaType::VIDEO},
    {MediaConstants::kUlpfecPayloadType, MediaType::VIDEO},
    {MediaConstants::kFlexfecPayloadType, MediaType::VIDEO},
    {MediaConstants::kAudioSendPayloadType, MediaType::AUDIO}};

PlainPeerConnection::Demuxer::Demuxer(
    const std::map<uint8_t, MediaType>& payload_type_map)
    : payload_type_map_(payload_type_map) {}

MediaType PlainPeerConnection::Demuxer::GetMediaType(
    const uint8_t* packet_data,
    const size_t packet_length) const {
  if (IsRtpPacket(MakeArrayView(packet_data, packet_length))) {
    RTC_CHECK_GE(packet_length, 2);
    const uint8_t payload_type = packet_data[1] & 0x7f;
    std::map<uint8_t, MediaType>::const_iterator it =
        payload_type_map_.find(payload_type);
    RTC_CHECK(it != payload_type_map_.end())
        << "payload type " << static_cast<int>(payload_type) << " unknown.";
    return it->second;
  }
  return MediaType::ANY;
}

PlainPeerConnection::PlainPeerConnection(PlainPeerConnectionDepencies& deps)
    : env_(deps.env),
      worker_thread_(deps.worker_thread),
      network_thread_(deps.network_thread),
      call_(nullptr),
      task_queue_(env_.task_queue_factory().CreateTaskQueue(
          "PlainPeerConnection",
          TaskQueueFactory::Priority::NORMAL)),
      transport_(nullptr),
      bitrate_allocator_factory_(
          deps.video_bitrate_allocator_factory
              ? std::move(deps.video_bitrate_allocator_factory)
              : CreateBuiltinVideoBitrateAllocatorFactory()),
      network_state_predictor_factory_(
          std::move(deps.network_state_predictor_factory)),
      network_controller_factory_(std::move(deps.network_controller_factory)),
      audio_device_(std::move(deps.adm)),
      audio_processing_(deps.audio_processing_builder
                            ? deps.audio_processing_builder->Build(env_)
                            : BuiltinAudioProcessingBuilder().Build(env_)),
      audio_mixer_(std::move(deps.audio_mixer)),
      demuxer_(payload_type_map_) {
  RegisterRtpExtension();
}

VideoStream PlainPeerConnection::DefaultVideoStream(const Params& params) {
  VideoStream stream;
  stream.width = params.video.width;
  stream.height = params.video.height;
  stream.max_framerate = params.video.fps;
  stream.min_bitrate_bps = params.video.min_bitrate_bps;
  stream.target_bitrate_bps = params.video.target_bitrate_bps;
  stream.max_bitrate_bps = params.video.max_bitrate_bps;
  stream.max_qp = kDefaultVideoMaxQpVpx;
  stream.num_temporal_layers = params.video.num_temporal_layers;
  stream.active = true;

  return stream;
}

void PlainPeerConnection::CheckParams() {
  if (!params_.video.enabled)
    return;

  if (params_.ss.streams.empty())
    params_.ss.streams.push_back(DefaultVideoStream(params_));

  if (params_.ss.num_spatial_layers == 0)
    params_.ss.num_spatial_layers = 1;

  RTC_CHECK_GE(params_.video.max_bitrate_bps, params_.video.target_bitrate_bps);
  RTC_CHECK_GE(params_.video.target_bitrate_bps, params_.video.min_bitrate_bps);
  RTC_CHECK_LT(params_.ss.selected_stream, params_.ss.streams.size());

  for (const VideoStream& stream : params_.ss.streams) {
    RTC_CHECK_GE(stream.min_bitrate_bps, 0);
    RTC_CHECK_GE(stream.target_bitrate_bps, stream.min_bitrate_bps);
    RTC_CHECK_GE(stream.max_bitrate_bps, stream.target_bitrate_bps);
  }

  RTC_CHECK_GE(params_.ss.num_spatial_layers, 1);
  RTC_CHECK(params_.ss.spatial_layers.empty() ||
            params_.ss.spatial_layers.size() ==
                static_cast<size_t>(params_.ss.num_spatial_layers));

  if (params_.video.codec == "VP8") {
    RTC_CHECK_EQ(params_.ss.num_spatial_layers, 1);
  } else if (params_.video.codec == "VP9") {
    RTC_CHECK_EQ(params_.ss.streams.size(), 1);
  }
}

void PlainPeerConnection::FillScalabilitySettings() {
  VideoEncoder::EncoderInfo encoder_info;
  VideoEncoderConfig encoder_config;
  encoder_config.codec_type = PayloadStringToCodecType(params_.video.codec);
  encoder_config.content_type = VideoEncoderConfig::ContentType::kRealtimeVideo;
  encoder_config.max_bitrate_bps = params_.video.max_bitrate_bps;
  encoder_config.number_of_streams = params_.video.num_streams;
  encoder_config.spatial_layers = params_.ss.spatial_layers;
  encoder_config.simulcast_layers =
      std::vector<VideoStream>(params_.video.num_streams);

  encoder_config.video_stream_factory =
      make_ref_counted<EncoderStreamFactory>(encoder_info);

  params_.ss.streams =
      encoder_config.video_stream_factory->CreateEncoderStreams(
          env_.field_trials(), params_.video.width, params_.video.height,
          encoder_config);
}

bool PlainPeerConnection::CreateTransport(
    DirectTransport::Direction direction) {
  transport_ = std::make_unique<DirectTransport>(
      env_, direction, network_thread_, local_address_, remote_address_);
  return transport_->Init();
}

void PlainPeerConnection::SubscribeTransport() {
  RTC_CHECK(transport_);

  transport_->SubscribePacketReceived(
      this, [this](CopyOnWriteBuffer packet) { OnPacketReceived(packet); });

  transport_->SubscribeReadyToSend(
      this, [this](bool ready) { OnReadyToSend(ready); });
  transport_->SubscribeSentPacket(this,
                                  [this](const webrtc::SentPacketInfo& packet) {
                                    call_->OnSentPacket(packet);
                                  });

  if (params_.video.enabled) {
    call_->SignalChannelNetworkState(MediaType::VIDEO, kNetworkUp);
  }
}

void PlainPeerConnection::UnsubscribeTransport() {
  RTC_CHECK(transport_);

  transport_->UnsubscribePacketReceived(this);
  transport_->UnsubscribeReadyToSend(this);
  transport_->UnsubscribeSentPacket(this);
}

void PlainPeerConnection::InitializeAudioDevice(CallConfig* call_config) {
  RTC_CHECK(audio_device_);
  RTC_CHECK(call_config);

  AudioState::Config audio_state_config;

  audio_state_config.audio_device_module = audio_device_;
  audio_state_config.audio_processing = audio_processing_;

  if (audio_mixer_) {
    audio_state_config.audio_mixer = audio_mixer_;
  } else {
    audio_state_config.audio_mixer = AudioMixerImpl::Create();
  }

  call_config->audio_state = AudioState::Create(audio_state_config);
  adm_helpers::Init(audio_device_.get());

  RTC_CHECK(audio_device_->RegisterAudioCallback(
                call_config->audio_state->audio_transport()) == 0);
}

void PlainPeerConnection::RegisterRtpExtension() {
  rtp_extension_map_ = RtpHeaderExtensionMap(std::vector<webrtc::RtpExtension>(
      {RtpExtension(RtpExtension::kTransportSequenceNumberUri,
                    MediaConstants::kTransportSequenceNumberExtensionId),
       RtpExtension(RtpExtension::kAbsSendTimeUri,
                    MediaConstants::kAbsSendTimeExtensionId),
       RtpExtension(RtpExtension::kGenericFrameDescriptorUri00,
                    MediaConstants::kGenericFrameDescriptorExtensionId00),
       RtpExtension(RtpExtension::kDependencyDescriptorUri,
                    kRtpExtensionDependencyDescriptor),
       RtpExtension(RtpExtension::kVideoContentTypeUri,
                    MediaConstants::kVideoContentTypeExtensionId),
       RtpExtension(RtpExtension::kVideoTimingUri,
                    MediaConstants::kVideoTimingExtensionId)}));
}

void PlainPeerConnection::OnReadyToSend(bool ready) {
  RTC_CHECK(call_);
  RTC_LOG(LS_VERBOSE) << "OnReadyToSend: " << (ready ? "Ready." : "Not ready.");

  if (params_.video.enabled) {
    call_->SignalChannelNetworkState(MediaType::VIDEO,
                                     ready ? kNetworkUp : kNetworkDown);
  }

  if (params_.audio.enabled) {
    call_->SignalChannelNetworkState(MediaType::AUDIO,
                                     ready ? kNetworkUp : kNetworkDown);
  }
}
}  // namespace plain