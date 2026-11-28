#include "file_watch.h"

#include <filesystem>
#include <system_error>

namespace ma {
namespace {

struct Stamp {
  bool ok = false;
  bool exists = false;
  long long modified = 0;
  unsigned long long size = 0;
};

Stamp readStamp(const std::string& path) {
  if (path.empty()) return {};
  std::error_code ec;
  const std::filesystem::path fsPath = std::filesystem::u8path(path);

  const bool exists = std::filesystem::exists(fsPath, ec);
  if (ec) return {};
  if (!exists) {
    Stamp missing;
    missing.ok = true;
    return missing;
  }

  const auto modified = std::filesystem::last_write_time(fsPath, ec);
  if (ec) return {};
  const auto size = std::filesystem::file_size(fsPath, ec);
  if (ec) return {};

  Stamp stamp;
  stamp.ok = true;
  stamp.exists = true;
  stamp.modified = static_cast<long long>(modified.time_since_epoch().count());
  stamp.size = static_cast<unsigned long long>(size);
  return stamp;
}

}  // namespace

void FileMonitor::watch(const std::string& path) {
  path_ = path;
  exists_ = false;
  modified_ = 0;
  size_ = 0;
  nextCheck_ = 0;
  if (path_.empty()) return;

  const Stamp stamp = readStamp(path_);
  if (!stamp.ok) return;
  exists_ = stamp.exists;
  modified_ = stamp.modified;
  size_ = stamp.size;
}

void FileMonitor::stop() {
  path_.clear();
  exists_ = false;
  modified_ = 0;
  size_ = 0;
  nextCheck_ = 0;
}

FileMonitor::Change FileMonitor::poll(double now, bool force) {
  if (path_.empty()) return Change::None;
  if (!force && now < nextCheck_) return Change::None;
  nextCheck_ = now + 0.7;

  const Stamp stamp = readStamp(path_);
  if (!stamp.ok) return Change::None;

  Change change = Change::None;
  if (stamp.exists != exists_) {
    change = stamp.exists ? Change::Modified : Change::Removed;
  } else if (stamp.exists &&
             (stamp.modified != modified_ || stamp.size != size_)) {
    change = Change::Modified;
  }

  exists_ = stamp.exists;
  modified_ = stamp.modified;
  size_ = stamp.size;
  return change;
}

}  // namespace ma
