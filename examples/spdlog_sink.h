#ifndef EXAMPLES_SPDLOG_SINK_H_
#define EXAMPLES_SPDLOG_SINK_H_

#include "rtc_base/logging.h"
#include "spdlog/common.h"

namespace plain {

class SpdlogSink : public webrtc::LogSink {
 public:
  SpdlogSink(std::string path,
             spdlog::level ::level_enum level = spdlog::level::trace,
             bool truncate = false,
             bool console = true);
  ~SpdlogSink();
  SpdlogSink(const SpdlogSink&) = delete;
  SpdlogSink& operator=(const SpdlogSink&) = delete;

  void OnLogMessage(const std::string& message,
                    webrtc::LoggingSeverity severity) override;
  void OnLogMessage(const std::string& msg,
                    webrtc::LoggingSeverity severity,
                    const char* tag) override;
  void OnLogMessage(const std::string& message) override;
};

}  // namespace plain

#endif  // SPDLOG_SINK_H_