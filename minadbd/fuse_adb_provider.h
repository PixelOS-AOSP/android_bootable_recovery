/*
 * Copyright (C) 2014 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include <stdint.h>

#include "fuse_provider.h"

// This class reads data from adb server.
class FuseAdbDataProvider : public FuseDataProvider {
 public:
  FuseAdbDataProvider(int fd, uint64_t file_size, uint32_t block_size)
      : FuseDataProvider(file_size, block_size), fd_(fd) {}

  bool ReadBlockAlignedData(uint8_t* buffer, uint32_t fetch_size,
                            uint32_t start_block) const override;

  bool Valid() const override {
    return fd_ != -1;
  }

  // Reads out the blocks that are still in flight, so that the host is ready for the next command.
  void Close() override;

 private:
  bool RequestBlocks(uint32_t max_pending_blocks) const;
  bool DiscardPendingBlocks() const;

  // The underlying source to read data from (i.e. the one that talks to the host).
  int fd_;

  // The host answers requests in order, so the blocks in flight are always the
  // |pending_blocks_| consecutive blocks starting at |next_block_|.
  mutable uint32_t next_block_ = 0;
  mutable uint32_t pending_blocks_ = 0;

  // Set on any I/O error. The blocks in flight are unknown from then on, and waiting for one that
  // the host was never asked for would hang.
  mutable bool failed_ = false;
};
