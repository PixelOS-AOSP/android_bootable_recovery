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

#include "fuse_adb_provider.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include <android-base/stringprintf.h>

#include "adb.h"
#include "adb_io.h"

// 1 MiB with the 64 KiB blocks that adb uses.
static constexpr uint32_t kMaxPendingBlocks = 16;

bool FuseAdbDataProvider::RequestBlocks(uint32_t max_pending_blocks) const {
  // Refill in batches, as every write turns into a separate USB transfer.
  if (pending_blocks_ > max_pending_blocks / 2) {
    return true;
  }

  std::string requests;
  while (pending_blocks_ < max_pending_blocks) {
    uint32_t block = next_block_ + pending_blocks_;
    // The host aborts the sideload if it's asked for a block past the end of the file.
    if (pending_blocks_ > 0 && static_cast<uint64_t>(block) * fuse_block_size_ >= file_size_) {
      break;
    }
    android::base::StringAppendF(&requests, "%08u", block);
    ++pending_blocks_;
  }

  if (!WriteFdExactly(fd_, requests)) {
    fprintf(stderr, "failed to write to adb host: %s\n", strerror(errno));
    failed_ = true;
    return false;
  }
  return true;
}

bool FuseAdbDataProvider::DiscardPendingBlocks() const {
  std::vector<uint8_t> buffer(pending_blocks_ > 0 ? fuse_block_size_ : 0);
  while (pending_blocks_ > 0) {
    uint64_t offset = static_cast<uint64_t>(next_block_) * fuse_block_size_;
    size_t size = std::min<uint64_t>(fuse_block_size_, file_size_ - offset);
    if (!ReadFdExactly(fd_, buffer.data(), size)) {
      fprintf(stderr, "failed to read from adb host: %s\n", strerror(errno));
      failed_ = true;
      return false;
    }
    ++next_block_;
    --pending_blocks_;
  }
  return true;
}

bool FuseAdbDataProvider::ReadBlockAlignedData(uint8_t* buffer, uint32_t fetch_size,
                                               uint32_t start_block) const {
  if (failed_) {
    return false;
  }

  const bool sequential = start_block == next_block_;
  if (!sequential) {
    if (!DiscardPendingBlocks()) {
      return false;
    }
    next_block_ = start_block;
  }

  if (!RequestBlocks(sequential ? kMaxPendingBlocks : 1)) {
    return false;
  }

  if (!ReadFdExactly(fd_, buffer, fetch_size)) {
    fprintf(stderr, "failed to read from adb host: %s\n", strerror(errno));
    failed_ = true;
    return false;
  }

  ++next_block_;
  --pending_blocks_;
  return true;
}

void FuseAdbDataProvider::Close() {
  if (!failed_) {
    DiscardPendingBlocks();
  }
}
