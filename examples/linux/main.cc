#include "absl/flags/flag.h"
#include "absl/flags/parse.h"
#include "absl/flags/usage.h"
#include "linux_call_client.h"
#include "spdlog_sink.h"

ABSL_FLAG(std::string, role, "push", "push or pull");

plain::LinuxCallClient::Role Role() {
  if (absl::GetFlag(FLAGS_role) == "pull") {
    return plain::LinuxCallClient::Role::kPull;
  }
  return plain::LinuxCallClient::Role::kPush;
}

int main(int argc, char** argv) {
  std::string program = std::string(argv[0]);
  absl::SetProgramUsageMessage(
      "Usage: " + program +
      " --role=push or pull --ip=\"0.0.0.0\" --port=9000");
  absl::ParseCommandLine(argc, argv);

  auto spdlog_sink = plain::SpdlogSink(program + ".log");
  auto client = plain::LinuxCallClient();
  client.Run(Role());

  return 0;
}
