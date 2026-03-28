#include "pull_plain_peer_connection.h"

#include <cstdint>

#include "api/audio_codecs/builtin_audio_decoder_factory.h"
#include "api/video_codecs/builtin_video_decoder_factory.h"
#include "api/video_codecs/sdp_video_format.h"
#include "call/flexfec_receive_stream.h"
#include "call/video_receive_stream.h"
#include "media/base/rtp_utils.h"
#include "media_constants.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"
#include "rtc_base/time_utils.h"
#include "test/fake_decoder.h"

using namespace webrtc;

namespace plain {

constexpr char kSyncGroup[] = "av_sync";

PullPlainPeerConnection::PullPlainPeerConnection(
    PlainPeerConnectionDepencies& deps)
    : PlainPeerConnection(deps),
      flexfec_receive_config_(nullptr),
      flexfec_receive_stream_(nullptr),
      video_decoder_factory_(deps.video_decoder_factory
                                 ? std::move(deps.video_decoder_factory)
                                 : CreateBuiltinVideoDecoderFactory()),
      fake_decoder_factory_(
          []() { return std::make_unique<test::FakeDecoder>(); }),
      remote_video_renderers_(std::move(deps.remote_video_renderers_)),
      audio_receive_stream_(nullptr),
      neteq_factory(std::move(deps.neteq_factory)),
      audio_decoder_factory_(deps.audio_decoder_factory
                                 ? std::move(deps.audio_decoder_factory)
                                 : CreateBuiltinAudioDecoderFactory()) {}
PullPlainPeerConnection::~PullPlainPeerConnection() {
  RTC_LOG(LS_INFO) << __FUNCTION__;
}

void PullPlainPeerConnection::Call(Params* params) {
  worker_thread_->BlockingCall([&] {
    params_ = *params;

    local_address_ = SocketAddress(params_.network.ip, params_.network.port);

    CallConfig recv_config(env_);

    recv_config.network_task_queue_ = network_thread_;

    if (params_.audio.enabled) {
      InitializeAudioDevice(&recv_config);
    }

    call_ = Call::Create(std::move(recv_config));

    if (!CreateTransport(DirectTransport::Direction::kRecvOnly))
      return;
    SubscribeTransport();

    if (params_.video.enabled) {
      SetupVideo();
      SetRemoteRenderer();
      CreateFlexfecStream();
      CreateVideoReceiveStreams();
    }

    if (params_.audio.enabled) {
      SetupAudio();
      CreateAudioReceiveStream();
    }

    for (size_t i = 0; i < video_receive_streams_.size(); i++) {
      video_receive_streams_[i]->Start();
    }

    if (audio_receive_stream_) {
      audio_receive_stream_->Start();
    }
  });
};

void PullPlainPeerConnection::Hangup() {
  worker_thread_->BlockingCall([&] {
    for (auto& video_receive_stream : video_receive_streams_) {
      video_receive_stream->Stop();
      call_->DestroyVideoReceiveStream(video_receive_stream);
    }

    if (audio_receive_stream_) {
      audio_receive_stream_->Stop();
      call_->DestroyAudioReceiveStream(audio_receive_stream_);
    }

    if (transport_) {
      UnsubscribeTransport();
      transport_.reset();
    }

    if (call_) {
      call_.reset();
    }
  });
};

void PullPlainPeerConnection::SetupVideo() {
  VideoReceiveStreamInterface::Config default_config(transport_.get());
  default_config.rtp.local_ssrc = MediaConstants::kReceiverLocalVideoSsrc;
  default_config.rtp.nack.rtp_history_ms = MediaConstants::kNackRtpHistoryMs;
  default_config.rtp.rtcp_xr.receiver_reference_time_report = false;
  default_config.renderer = &fake_renderer_;

  int payload_type;
  if (params_.video.codec == "H264") {
    payload_type = MediaConstants::kPayloadTypeH264;
  } else if (params_.video.codec == "VP8") {
    payload_type = MediaConstants::kPayloadTypeVP8;
  } else if (params_.video.codec == "VP9") {
    payload_type = MediaConstants::kPayloadTypeVP9;
  } else {
  }

  bool decode_all_receive_streams =
      params_.ss.selected_stream == params_.video.num_streams;
  std::optional<int> decode_sub_stream;
  if (!decode_all_receive_streams)
    decode_sub_stream = params_.ss.selected_stream;

  std::vector<uint32_t> recv_ssrcs;

  for (size_t i = 0; i < params_.video.num_streams; ++i) {
    VideoReceiveStreamInterface::Config video_recv_config(
        default_config.Copy());
    video_recv_config.decoders.clear();

    recv_ssrcs.push_back(MediaConstants::kVideoSendSsrcs[i]);

    video_recv_config.rtp.remote_ssrc = MediaConstants::kVideoSendSsrcs[i];
    video_recv_config.rtp.rtx_ssrc = MediaConstants::kSendRtxSsrcs[i];
    video_recv_config.rtp
        .rtx_associated_payload_types[MediaConstants::kSendRtxPayloadType] =
        payload_type;

    VideoReceiveStreamInterface::Decoder decoder;
    decoder.payload_type = payload_type;
    decoder.video_format = SdpVideoFormat(params_.video.codec);

    if (!decode_sub_stream || i == *decode_sub_stream) {
      video_recv_config.decoder_factory = video_decoder_factory_.get();
    } else {
      video_recv_config.decoder_factory = &fake_decoder_factory_;
    }

    video_recv_config.decoders.push_back(decoder);
    video_receive_configs_.emplace_back(std::move(video_recv_config));
  }

  if (params_.video.flexfec) {
    flexfec_receive_config_ =
        std::make_unique<FlexfecReceiveStream::Config>(transport_.get());
    flexfec_receive_config_->payload_type = MediaConstants::kFlexfecPayloadType;
    flexfec_receive_config_->rtp.remote_ssrc = MediaConstants::kFlexfecSendSsrc;
    flexfec_receive_config_->rtp.local_ssrc =
        MediaConstants::kReceiverLocalVideoSsrc;

    if (decode_all_receive_streams) {
      flexfec_receive_config_->protected_media_ssrcs = recv_ssrcs;
    } else {
      flexfec_receive_config_->protected_media_ssrcs = {
          MediaConstants::kVideoSendSsrcs[params_.ss.selected_stream]};
    }

    if (!video_receive_configs_.empty()) {
      video_receive_configs_[0].rtp.protected_by_flexfec = true;
      video_receive_configs_[0].rtp.packet_sink_ = this;
    }
  }

  if (params_.video.ulpfec) {
    if (decode_all_receive_streams) {
      for (auto& receive_config : video_receive_configs_) {
        SetReceiveUlpFecConfig(&receive_config);
      }
    } else {
      SetReceiveUlpFecConfig(
          &video_receive_configs_[params_.ss.selected_stream]);
    }
  }
}

void PullPlainPeerConnection::SetupAudio() {
  audio_receive_config_.rtp.local_ssrc =
      MediaConstants::kReceiverLocalAudioSsrc;
  audio_receive_config_.rtcp_send_transport = transport_.get();
  audio_receive_config_.rtp.remote_ssrc = MediaConstants::kAudioSendSsrc;
  audio_receive_config_.decoder_factory = audio_decoder_factory_.get();
  audio_receive_config_.decoder_map = {{MediaConstants::kAudioSendPayloadType,
                                        {"opus", 48000, 2, {{"stereo", "1"}}}}};
  audio_receive_config_.sync_group = kSyncGroup;
}

void PullPlainPeerConnection::OnRtpPacket(
    const webrtc::RtpPacketReceived& packet) {
  if (flexfec_receive_stream_) {
    flexfec_receive_stream_->OnRtpPacket(packet);
  }
}

void PullPlainPeerConnection::SetReceiveUlpFecConfig(
    VideoReceiveStreamInterface::Config* receive_config) {
  receive_config->rtp.red_payload_type = MediaConstants::kRedPayloadType;
  receive_config->rtp.ulpfec_payload_type = MediaConstants::kUlpfecPayloadType;
  receive_config->rtp
      .rtx_associated_payload_types[MediaConstants::kRtxRedPayloadType] =
      MediaConstants::kRedPayloadType;
}

void PullPlainPeerConnection::SetRemoteRenderer() {
  const size_t selected_stream_id = params_.ss.selected_stream;
  const size_t num_streams = params_.video.num_streams;

  bool decode_all_receive_streams = selected_stream_id == num_streams;
  if (decode_all_receive_streams) {
    RTC_CHECK(remote_video_renderers_.size() == num_streams);

    for (size_t stream_id = 0; stream_id < num_streams; stream_id++) {
      video_receive_configs_[stream_id].renderer =
          remote_video_renderers_[stream_id].get();

      if (params_.audio.enabled && params_.video.enabled) {
        video_receive_configs_[stream_id].sync_group = kSyncGroup;
      }
    }
  } else {
    video_receive_configs_[selected_stream_id].renderer =
        remote_video_renderers_[0].get();
    if (params_.audio.enabled && params_.video.enabled) {
      video_receive_configs_[selected_stream_id].sync_group = kSyncGroup;
    }
  }
}

void PullPlainPeerConnection::CreateVideoReceiveStreams() {
  RTC_DCHECK(video_receive_streams_.empty());

  for (size_t i = 0; i < video_receive_configs_.size(); i++) {
    video_receive_streams_.push_back(
        call_->CreateVideoReceiveStream(video_receive_configs_[i].Copy()));
  }
}

void PullPlainPeerConnection::CreateAudioReceiveStream() {
  audio_receive_stream_ =
      call_->CreateAudioReceiveStream(audio_receive_config_);
}

void PullPlainPeerConnection::CreateFlexfecStream() {
  if (params_.video.flexfec) {
    flexfec_receive_stream_ =
        call_->CreateFlexfecReceiveStream(*flexfec_receive_config_);
  }
}

void PullPlainPeerConnection::OnPacketReceived(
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
  }

  MediaType media_type = demuxer_.GetMediaType(packet.data(), packet.size());

  RtpPacketReceived parsed_packet(&rtp_extension_map_);
  if (!parsed_packet.arrival_time().IsFinite()) {
    parsed_packet.set_arrival_time(Timestamp::Micros(TimeMicros()));
  }

  if (!parsed_packet.Parse(std::move(packet))) {
    RTC_LOG(LS_ERROR) << "Failed to parse the incoming RTP packet before "
                         "demuxing. Drop it.";
    return;
  }

  if (media_type == MediaType::VIDEO) {
    parsed_packet.set_payload_type_frequency(kVideoPayloadTypeFrequency);
  }

  if (!call_) {
    RTC_LOG(LS_ERROR) << "Call not initialized, dropping RTP packet";
    return;
  }

  call_->Receiver()->DeliverRtpPacket(
      media_type, std::move(parsed_packet),
      [](const RtpPacketReceived& packet) { return false; });
}

}  // namespace plain