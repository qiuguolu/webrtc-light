#ifndef EXAMPLES_PLAIN_PEER_CONNECTION_H_
#define EXAMPLES_PLAIN_PEER_CONNECTION_H_

#include <stdint.h>

#include "api/environment/environment.h"
#include "api/scoped_refptr.h"
#include "api/task_queue/task_queue_base.h"
#include "api/transport/bitrate_settings.h"
#include "api/video_codecs/video_codec.h"
#include "api/video_codecs/video_decoder_factory.h"
#include "call/call.h"
#include "direct_transport.h"
#include "video/config/video_encoder_config.h"

namespace plain {

struct PlainPeerConnectionDepencies {
  PlainPeerConnectionDepencies(webrtc::Environment env) : env(env) {}
  webrtc::Environment& env;
  webrtc::Thread* worker_thread;
  webrtc::Thread* network_thread;
  std::unique_ptr<webrtc::VideoBitrateAllocatorFactory>
      video_bitrate_allocator_factory;

  webrtc::scoped_refptr<webrtc::AudioDeviceModule> adm;
  std::unique_ptr<webrtc::AudioProcessingBuilderInterface>
      audio_processing_builder;
  webrtc::scoped_refptr<webrtc::AudioMixer> audio_mixer;
  std::unique_ptr<webrtc::NetEqFactory> neteq_factory;
  webrtc::scoped_refptr<webrtc::AudioEncoderFactory> audio_encoder_factory;
  webrtc::scoped_refptr<webrtc::AudioDecoderFactory> audio_decoder_factory;

  std::unique_ptr<webrtc::VideoEncoderFactory> video_encoder_factory;
  std::unique_ptr<webrtc::VideoDecoderFactory> video_decoder_factory;
  std::shared_ptr<webrtc::VideoSinkInterface<webrtc::VideoFrame>>
      local_video_renderer_;
  std::vector<std::shared_ptr<webrtc::VideoSinkInterface<webrtc::VideoFrame>>>
      remote_video_renderers_;
  std::shared_ptr<webrtc::VideoSourceInterface<webrtc::VideoFrame>>
      video_capturer_;

  std::unique_ptr<webrtc::FecControllerFactoryInterface> fec_controller_factory;

  std::unique_ptr<webrtc::NetworkStatePredictorFactoryInterface>
      network_state_predictor_factory;
  std::unique_ptr<webrtc::NetworkControllerFactoryInterface>
      network_controller_factory;
};

class PlainPeerConnection {
 public:
  struct Params {
    struct CallConfig {
      bool send_side_bwe = false;
      bool generic_descriptor = false;
      bool dependency_descriptor = false;
      webrtc::BitrateConstraints call_bitrate_config;
    } call;

    struct Video {
      bool enabled = true;
      size_t width = 640;
      size_t height = 480;
      int fps = 15;
      int min_bitrate_bps = 50;
      int target_bitrate_bps = 800;
      int max_bitrate_bps = 800;
      bool suspend_below_min_bitrate = false;
      std::string codec = "H264";
      int num_temporal_layers = 1;
      int min_transmit_bps = 0;
      bool ulpfec = false;
      bool flexfec = false;
      bool automatic_scaling = false;
      size_t capture_device_index = 0;
      webrtc::CodecParameterMap sdp_params;
      int num_streams = 0;
    } video;

    struct Audio {
      bool enabled = false;
      bool sync_video = false;
      bool dtx = false;
      std::optional<std::string> ana_config;
    } audio;

    struct SS {
      std::vector<webrtc::VideoStream> streams;
      size_t selected_stream = 0;
      int num_spatial_layers = 0;
      webrtc::InterLayerPredMode inter_layer_pred =
          webrtc::InterLayerPredMode::kOn;
      std::vector<webrtc::SpatialLayer> spatial_layers;
      bool infer_streams = false;
      std::optional<webrtc::ScalabilityMode> scalability_mode;
    } ss;

    struct Network {
      std::string ip = "";
      uint16_t port = 9000;
    } network;
  };

 public:
  static webrtc::VideoStream DefaultVideoStream(const Params& params);
  static const std::map<uint8_t, webrtc::MediaType> payload_type_map_;

 public:
  PlainPeerConnection(PlainPeerConnectionDepencies& deps);
  virtual ~PlainPeerConnection() {};
  PlainPeerConnection(const PlainPeerConnection&) = delete;
  PlainPeerConnection& operator=(const PlainPeerConnection&) = delete;

  virtual void Call(Params* params) = 0;
  virtual void Hangup() = 0;

 protected:
  void CheckParams();
  void FillScalabilitySettings();
  bool CreateTransport(DirectTransport::Direction direction);
  void SubscribeTransport();
  void UnsubscribeTransport();
  void SetEventLog(std::string rtc_event_log_name);
  webrtc::TaskQueueBase* task_queue() { return task_queue_.get(); }
  void InitializeAudioDevice(webrtc::CallConfig* call_config);
  void ProcessReceivedRtpPacket(webrtc::RtpPacketReceived packet);

  virtual void OnPacketReceived(webrtc::CopyOnWriteBuffer packet) = 0;

 private:
  void RegisterRtpExtension();
  void OnReadyToSend(bool ready);

 protected:
  class Demuxer {
   public:
    explicit Demuxer(
        const std::map<uint8_t, webrtc::MediaType>& payload_type_map);
    ~Demuxer() = default;

    Demuxer(const Demuxer&) = delete;
    Demuxer& operator=(const Demuxer&) = delete;

    webrtc::MediaType GetMediaType(const uint8_t* packet_data,
                                   size_t packet_length) const;
    const std::map<uint8_t, webrtc::MediaType> payload_type_map_;
  };

 protected:
  webrtc::Environment& env_;
  webrtc::Thread* worker_thread_;
  webrtc::Thread* network_thread_;
  std::unique_ptr<webrtc::Call> call_;
  Params params_;

  std::unique_ptr<webrtc::TaskQueueBase, webrtc::TaskQueueDeleter> task_queue_;

  std::unique_ptr<DirectTransport> transport_;
  std::unique_ptr<webrtc::VideoBitrateAllocatorFactory>
      bitrate_allocator_factory_;

  std::unique_ptr<webrtc::NetworkStatePredictorFactoryInterface>
      network_state_predictor_factory_;
  std::unique_ptr<webrtc::NetworkControllerFactoryInterface>
      network_controller_factory_;

  webrtc::scoped_refptr<webrtc::AudioDeviceModule> audio_device_;
  webrtc::scoped_refptr<webrtc::AudioProcessing> audio_processing_;
  webrtc::scoped_refptr<webrtc::AudioMixer> audio_mixer_;

  webrtc::RtpHeaderExtensionMap rtp_extension_map_;
  Demuxer demuxer_;
  webrtc::SocketAddress local_address_;
  webrtc::SocketAddress remote_address_;
};

}  // namespace plain

#endif  // PLAIN_PEER_CONNECTION_H_