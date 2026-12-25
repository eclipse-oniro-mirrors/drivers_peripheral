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

#ifndef SYNC_SEMAPHORE_H
#define SYNC_SEMAPHORE_H

#include <condition_variable>
#include <cstdint>
#include <mutex>

#include "nocopyable.h"

namespace OHOS::HDI::FingerprintAuth {

class SyncSemaphore final : public NoCopyable {
public:
    enum Status : int32_t {
        OK = 0,
        TIMEOUT,
        CANCELED,
    };

    explicit SyncSemaphore(int32_t value = 0);

    Status Wait(uint64_t timeoutMs);
    void Wait();
    void Post();
    void Clear();

private:
    int32_t count_ = 0;
    std::mutex mutex_;
    std::condition_variable cv_;
    uint32_t waitingThreads_ = 0;
    uint32_t generation_ = 0;
};

} // namespace OHOS::HDI::FingerprintAuth

#endif // SYNC_SEMAPHORE_H
