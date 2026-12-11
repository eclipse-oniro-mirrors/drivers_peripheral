/*
 * Copyright (c) 2026 Hunan OpenValley Digital Industry Development Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "sync_semaphore.h"

#include <chrono>

namespace OHOS::HDI::FingerprintAuth {

SyncSemaphore::SyncSemaphore(int32_t value)
{
    count_ = value > 0 ? value : 0;
}

SyncSemaphore::Status SyncSemaphore::Wait(uint64_t timeoutMs)
{
    std::unique_lock<std::mutex> lock(mutex_);
    uint32_t gen = generation_;
    if (count_ <= 0) {
        ++waitingThreads_;
        bool ready = cv_.wait_for(lock, std::chrono::milliseconds(timeoutMs),
            [this, gen] { return count_ > 0 || generation_ != gen; });
        --waitingThreads_;
        if (!ready) {
            return TIMEOUT;
        }
        if (generation_ != gen) {
            return CANCELED;
        }
    }
    --count_;
    return OK;
}

void SyncSemaphore::Wait()
{
    std::unique_lock<std::mutex> lock(mutex_);
    uint32_t gen = generation_;
    if (count_ <= 0) {
        ++waitingThreads_;
        cv_.wait(lock, [this, gen] { return count_ > 0 || generation_ != gen; });
        --waitingThreads_;
        if (generation_ != gen) {
            return;
        }
    }
    --count_;
}

void SyncSemaphore::Post()
{
    std::lock_guard<std::mutex> lock(mutex_);
    ++count_;
    if (waitingThreads_ > 0) {
        cv_.notify_one();
    }
}

void SyncSemaphore::Clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    count_ = 0;
    ++generation_;
    cv_.notify_all();
}

} // namespace OHOS::HDI::FingerprintAuth
