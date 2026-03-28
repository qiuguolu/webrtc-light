#ifndef EXAMPLES_DIRECT_TRANSPORT_H_
#define EXAMPLES_DIRECT_TRANSPORT_H_

#include <cstdint>
#include <memory>

#include "api/array_view.h"
#include "api/call/transport.h"
#include "api/rtp_parameters.h"
#include "rtc_base/async_udp_socket.h"
#include "rtc_base/copy_on_write_buffer.h"
#include "rtc_base/socket_address.h"
#include "rtc_base/thread.h"

namespace plain {

using RtpHeaderExtensions = std::vector<webrtc::RtpExtension>;

class DirectTransport : public webrtc::Transport {
 public:
  enum class Direction {
    kSendOnly,
    kRecvOnly,
  };

 public:
  DirectTransport(webrtc::Environment& env,
                  Direction direction,
                  webrtc::Thread* network_thread,
                  webrtc::SocketAddress local_address,
                  webrtc::SocketAddress remote_address);
  ~DirectTransport();
  DirectTransport(const DirectTransport&) = delete;
  DirectTransport& operator=(const DirectTransport&) = delete;

  bool Init();
  bool SendRtp(webrtc::ArrayView<const uint8_t> packet,
               const webrtc::PacketOptions& options) override;
  bool SendRtcp(webrtc::ArrayView<const uint8_t> packet,
                const webrtc::PacketOptions& options) override;

  void SubscribePacketReceived(
      const void* tag,
      absl::AnyInvocable<void(webrtc::CopyOnWriteBuffer)> callback);
  void UnsubscribePacketReceived(const void* tag);

  void SubscribeReadyToSend(const void* tag,
                            absl::AnyInvocable<void(bool)> callback);
  void UnsubscribeReadyToSend(const void* tag);

  void SubscribeSentPacket(
      const void* tag,
      absl::AnyInvocable<void(const webrtc::SentPacketInfo&)> callback);
  void UnsubscribeSentPacket(const void* tag);

 private:
  void OnReadyToSend(webrtc::AsyncPacketSocket* socket);
  void OnReadPacket(webrtc::AsyncPacketSocket* socket,
                    const webrtc::ReceivedIpPacket& packet);
  void OnSentPacket(webrtc::AsyncPacketSocket* socket,
                    const webrtc::SentPacketInfo& sent_packet);
  bool SendPacket(webrtc::ArrayView<const uint8_t> packet);

 private:
  webrtc::Environment& env_;
  const Direction direction_;
  bool ready_to_send_ = false;
  webrtc::Thread* network_thread_;
  std::unique_ptr<webrtc::AsyncUDPSocket> socket_;
  webrtc::SocketAddress local_address_;
  webrtc::SocketAddress remote_address_;
  webrtc::CallbackList<webrtc::CopyOnWriteBuffer>
      callback_list_packet_received_;
  webrtc::CallbackList<bool> callback_list_ready_to_send_;
  webrtc::CallbackList<const webrtc::SentPacketInfo&>
      callback_list_sent_packet_;
};

}  // namespace plain

#endif