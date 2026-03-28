#ifndef EXAMPLES_PULL_PLAIN_PEER_CONNECTION_H_
#define EXAMPLES_PULL_PLAIN_PEER_CONNECTION_H_

#include "api/audio_codecs/audio_decoder_factory.h"
#include "api/test/video/function_video_decoder_factory.h"
#include "plain_peer_connection.h"
#include "test/fake_videorenderer.h"

namespace plain {

class PullPlainPeerConnection : public PlainPeerConnection,
                                webrtc::RtpPacketSinkInterface {
 public:
  PullPlainPeerConnection(PlainPeerConnectionDepencies& deps);
  ~PullPlainPeerConnection();

  void Call(Params* params) override;
  void Hangup() override;

  void OnRtpPacket(const webrtc::RtpPacketReceived& packet) override;

 private:
  void OnPacketReceived(webrtc::CopyOnWriteBuffer packet) override;
  void SetupVideo();
  void SetupAudio();
  void SetReceiveUlpFecConfig(
      webrtc::VideoReceiveStreamInterface::Config* receive_config);
  void SetRemoteRenderer();

  void CreateVideoReceiveStreams();
  void CreateFlexfecStream();

  void CreateAudioReceiveStream();

 private:
  std::vector<webrtc::VideoReceiveStreamInterface::Config>
      video_receive_configs_;
  std::vector<webrtc::VideoReceiveStreamInterface*> video_receive_streams_;
  std::unique_ptr<webrtc::FlexfecReceiveStream::Config> flexfec_receive_config_;
  webrtc::FlexfecReceiveStream* flexfec_receive_stream_;

  std::unique_ptr<webrtc::VideoDecoderFactory> video_decoder_factory_;
  webrtc::test::FunctionVideoDecoderFactory fake_decoder_factory_;
  std::vector<std::shared_ptr<webrtc::VideoSinkInterface<webrtc::VideoFrame>>>
      remote_video_renderers_;
  webrtc::test::FakeVideoRenderer fake_renderer_;

  webrtc::AudioReceiveStreamInterface::Config audio_receive_config_;
  webrtc::AudioReceiveStreamInterface* audio_receive_stream_;
  std::unique_ptr<webrtc::NetEqFactory> neteq_factory;
  webrtc::scoped_refptr<webrtc::AudioDecoderFactory> audio_decoder_factory_;
};

}  // namespace plain

#endif