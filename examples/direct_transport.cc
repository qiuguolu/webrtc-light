#include "direct_transport.h"

#include <memory>

#include "api/array_view.h"
#include "rtc_base/async_packet_socket.h"
#include "rtc_base/async_udp_socket.h"
#include "rtc_base/copy_on_write_buffer.h"
#include "rtc_base/logging.h"
#include "rtc_base/network/received_packet.h"
#include "rtc_base/thread.h"

using namespace webrtc;

namespace plain {

DirectTransport::DirectTransport(webrtc::Environment& env,
                                 Direction direction,
                                 Thread* network_thread,
                                 SocketAddress local_address,
                                 SocketAddress remote_address)
    : env_(env),
      direction_(direction),
      network_thread_(network_thread),
      local_address_(local_address),
      remote_address_(remote_address) {}

DirectTransport::~DirectTransport() {
  network_thread_->BlockingCall([&] {
    if (!socket_) {
      return;
    }

    socket_->DeregisterReceivedPacketCallback();
    socket_->UnsubscribeSentPacket(this);

    if (direction_ == Direction::kSendOnly) {
      socket_->UnsubscribeReadyToSend(this);
    }
  });

  network_thread_->Stop();
}

bool DirectTransport::Init() {
  network_thread_->Start();

  return network_thread_->BlockingCall([&] {
    socket_ = AsyncUDPSocket::Create(env_, local_address_,
                                     *network_thread_->socketserver());
    if (!socket_) {
      RTC_LOG(LS_ERROR) << "Socket creation failed";
      return false;
    }

    socket_->RegisterReceivedPacketCallback(
        [&](AsyncPacketSocket* socket, const ReceivedIpPacket& packet) {
          OnReadPacket(socket, packet);
        });

    socket_->SubscribeSentPacket(
        this, [this](AsyncPacketSocket* socket, const SentPacketInfo& info) {
          OnSentPacket(socket, info);
        });

    if (direction_ == Direction::kSendOnly) {
      socket_->SubscribeReadyToSend(
          this, [this](AsyncPacketSocket* socket) { OnReadyToSend(socket); });
    }
    return true;
  });
}

bool DirectTransport::SendRtp(ArrayView<const uint8_t> packet,
                              const PacketOptions& options) {
  return SendPacket(packet);
}

bool DirectTransport::SendRtcp(ArrayView<const uint8_t> packet,
                               const PacketOptions& options) {
  return SendPacket(packet);
}

void DirectTransport::SubscribePacketReceived(
    const void* tag,
    absl::AnyInvocable<void(webrtc::CopyOnWriteBuffer)> callback) {
  network_thread_->BlockingCall([&] {
    callback_list_packet_received_.AddReceiver(tag, std::move(callback));
  });
}

void DirectTransport::UnsubscribePacketReceived(const void* tag) {
  network_thread_->BlockingCall(
      [&] { callback_list_packet_received_.RemoveReceivers(tag); });
}

void DirectTransport::SubscribeReadyToSend(
    const void* tag,
    absl::AnyInvocable<void(bool)> callback) {
  network_thread_->BlockingCall([&] {
    callback_list_ready_to_send_.AddReceiver(tag, std::move(callback));
    if (ready_to_send_) {
      callback_list_ready_to_send_.Send(true);
    }
  });
}

void DirectTransport::UnsubscribeReadyToSend(const void* tag) {
  network_thread_->BlockingCall(
      [&] { callback_list_ready_to_send_.RemoveReceivers(tag); });
}

void DirectTransport::SubscribeSentPacket(
    const void* tag,
    absl::AnyInvocable<void(const webrtc::SentPacketInfo&)> callback) {
  network_thread_->BlockingCall([&] {
    callback_list_sent_packet_.AddReceiver(tag, std::move(callback));
  });
}

void DirectTransport::UnsubscribeSentPacket(const void* tag) {
  network_thread_->BlockingCall(
      [&] { callback_list_sent_packet_.RemoveReceivers(tag); });
}

bool DirectTransport::SendPacket(webrtc::ArrayView<const uint8_t> packet) {
  // RTC_LOG(LS_INFO) << "DirectTransport::SendPacket(), packet size = "
  //                  << packet.size()
  //                  << ", remote : " << remote_address_.ToString();

  CopyOnWriteBuffer packet_copy(packet.data(), packet.size());
  network_thread_->PostTask([this, packet_copy = std::move(packet_copy)] {
    if (!socket_->SendTo(packet_copy.data(), packet_copy.size(),
                         remote_address_, AsyncSocketPacketOptions())) {
      RTC_LOG(LS_ERROR) << "Failed to send a packet";
    }
  });
  return true;
}

void DirectTransport::OnReadPacket(AsyncPacketSocket* socket,
                                   const ReceivedIpPacket& received_packet) {
  remote_address_ = received_packet.source_address();
  if (!ready_to_send_ && direction_ == Direction::kRecvOnly) {
    ready_to_send_ = true;
    callback_list_ready_to_send_.Send(true);
  }

  CopyOnWriteBuffer payload(received_packet.payload());
  callback_list_packet_received_.Send(payload);
}

void DirectTransport::OnReadyToSend(AsyncPacketSocket* socket) {
  if (!ready_to_send_) {
    ready_to_send_ = true;
    callback_list_ready_to_send_.Send(true);
  }
}

void DirectTransport::OnSentPacket(webrtc::AsyncPacketSocket* socket,
                                   const webrtc::SentPacketInfo& sent_packet) {
  callback_list_sent_packet_.Send(sent_packet);
}

}  // namespace plain