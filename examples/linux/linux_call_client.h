#ifndef EXAMPLES_LINUX_CALL_CLIENT_H_
#define EXAMPLES_LINUX_CALL_CLIENT_H_

#include <memory>
#include <string>
#include <vector>

#include "api/environment/environment.h"
#include "plain_peer_connection.h"
#include "rtc_base/thread.h"

namespace plain {
class LinuxCallClient {
 public:
  enum class Role {
    kPush,
    kPull,
  };

 public:
  static std::vector<int> ParseCSV(const std::string& str);
  void ParseScalabilitySettings(
      PlainPeerConnection::Params* params,
      int num_streams,
      size_t selected_stream,
      const std::vector<std::string>& stream_descriptors,
      const std::vector<std::string>& sl_descriptors,
      int num_spatial_layers,
      webrtc::InterLayerPredMode inter_layer_pred);

 public:
  LinuxCallClient();
  ~LinuxCallClient();
  void Run(Role role);

 private:
  void PressEnterToContinue();

 private:
  webrtc::Environment env_;
  std::unique_ptr<webrtc::Thread> worker_thread_;
  std::unique_ptr<webrtc::Thread> network_thread_;
  PlainPeerConnection::Params params_;
  std::unique_ptr<PlainPeerConnection> plain_peer_connection_;
};
}  // namespace plain
#endif