#include "spdlog_sink.h"

#include <memory>
#include <vector>

#include "spdlog/sinks/basic_file_sink.h"
#include "spdlog/sinks/stdout_color_sinks.h"
#include "spdlog/spdlog.h"

namespace plain {

using namespace webrtc;

SpdlogSink::SpdlogSink(std::string path,
                       spdlog::level ::level_enum level,
                       bool truncate,
                       bool console) {
  std::vector<std::shared_ptr<spdlog::sinks::sink>> vs;

  auto file_sink =
      std::make_shared<spdlog::sinks::basic_file_sink_mt>(path, truncate);
  file_sink->set_level(level);
  vs.push_back(file_sink);

  if (console) {
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console_sink->set_level(level);
    vs.push_back(console_sink);
  }

  auto logger = std::make_shared<spdlog::logger>("", vs.begin(), vs.end());
  auto& register_instance = spdlog::details::registry::instance();
  register_instance.set_default_logger(logger);
  spdlog::set_level(level);

  LogMessage::SetLogToStderr(false);
  LogMessage::LogToDebug(LoggingSeverity::LS_INFO);
  LogMessage::LogThreads();

  LogMessage::AddLogToStream(this, LoggingSeverity::LS_INFO);
}

SpdlogSink::~SpdlogSink() {
  RTC_LOG(LS_INFO) << __FUNCTION__;
  LogMessage::RemoveLogToStream(this);
}

void SpdlogSink::OnLogMessage(const std::string& message,
                              LoggingSeverity severity) {
  std::string_view msg;
  if (message.length() > 0) {
    msg = std::string_view(message).substr(0, message.length() - 1);
  }

  switch (severity) {
    case LoggingSeverity::LS_VERBOSE: {
      spdlog::debug("{}", msg);
      break;
    }
    case LoggingSeverity::LS_INFO: {
      spdlog::info("{}", msg);
      break;
    }
    case LoggingSeverity::LS_WARNING: {
      spdlog::warn("{}", msg);
      break;
    }
    case LoggingSeverity::LS_ERROR: {
      spdlog::error("{}", msg);
      break;
    }
    case LoggingSeverity::LS_NONE: {
      spdlog::error("NONE: {}", msg);
      break;
    }
    default: {
      RTC_CHECK_NOTREACHED();
    }
  }
}

void SpdlogSink::OnLogMessage(const std::string& msg,
                              LoggingSeverity severity,
                              const char* tag) {
  spdlog::error("Should not happen, msg: {}, tag: {}", msg, tag);
}

void SpdlogSink::OnLogMessage(const std::string& message) {
  spdlog::error("Should not happen, msg: {}", message);
}

}  // namespace plain