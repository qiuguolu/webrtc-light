#ifndef EXAMPLES_PUSH_PLAIN_PEER_CONNECTION_H_
#define EXAMPLES_PUSH_PLAIN_PEER_CONNECTION_H_

#include <memory>

#include "api/audio_codecs/audio_encoder_factory.h"
#include "api/video/video_frame.h"
#include "api/video/video_sink_interface.h"
#include "plain_peer_connection.h"

namespace plain {

class PushPlainPeerConnection : public PlainPeerConnection {
 public:
  PushPlainPeerConnection(PlainPeerConnectionDepencies& deps);
  ~PushPlainPeerConnection();

  void Call(Params* params) override;
  void Hangup() override;

 private:
  void OnPacketReceived(webrtc::CopyOnWriteBuffer packet) override;
  void SetupVideo();
  void SetupAudio();
  void CreateVideoSendStream();
  void ConnectVideoSourcesToStream();
  void CreateAudioSendStream();
  void SetSendFecConfig(std::vector<uint32_t> video_send_ssrcs);

 private:
  webrtc::VideoEncoderConfig video_encoder_config_;
  std::unique_ptr<webrtc::VideoSendStream::Config> video_send_config_;
  webrtc::VideoSendStream* video_send_stream_;

  std::shared_ptr<webrtc::VideoSourceInterface<webrtc::VideoFrame>>
      video_capturer_;
  std::shared_ptr<webrtc::VideoSinkInterface<webrtc::VideoFrame>>
      local_video_renderer_;
  std::unique_ptr<webrtc::VideoEncoderFactory> video_encoder_factory_;
  std::unique_ptr<webrtc::FecControllerFactoryInterface>
      fec_controller_factory_;

  webrtc::AudioSendStream::Config audio_send_config_;
  webrtc::AudioSendStream* audio_send_stream_;
  webrtc::scoped_refptr<webrtc::AudioEncoderFactory> audio_encoder_factory_;
};

}  // namespace plain

#endif