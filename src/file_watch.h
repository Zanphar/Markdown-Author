// Markdown Author — watches the open document for changes made outside the app.
#pragma once

#include <string>

namespace ma {

class FileMonitor {
 public:
  enum class Change { None, Modified, Removed };

  // Start watching path and take its current signature as the baseline.
  void watch(const std::string& path);
  void stop();

  // Returns a change since the baseline and updates it. Polls at most every
  // 700 ms unless force is true.
  Change poll(double now, bool force = false);

 private:
  std::string path_;
  bool exists_ = false;
  long long modified_ = 0;
  unsigned long long size_ = 0;
  double nextCheck_ = 0;
};

}  // namespace ma
