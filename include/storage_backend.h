#pragma once
#include <cstdint>
#include <cstring>
#include "config.h"

namespace eclarinet {

class StorageBackend {
 public:
  virtual ~StorageBackend() = default;
  virtual bool load(CalibConfig& cfg) = 0;
  virtual bool save(const CalibConfig& cfg) = 0;
};

class InMemoryStorageBackend : public StorageBackend {
 public:
  bool load(CalibConfig& cfg) override {
    if (!has_data_) return false;
    cfg = stored_;
    return true;
  }

  bool save(const CalibConfig& cfg) override {
    stored_ = cfg;
    has_data_ = true;
    ++save_count_;
    return true;
  }

  bool hasData() const { return has_data_; }
  uint32_t saveCount() const { return save_count_; }

 private:
  CalibConfig stored_{};
  bool has_data_ = false;
  uint32_t save_count_ = 0;
};

}  // namespace eclarinet
