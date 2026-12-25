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

#ifndef TASK_QUEUE_H
#define TASK_QUEUE_H

#include <functional>
#include <atomic>
#include <deque>
#include <cstdint>
#include <memory>
#include <thread>
#include <condition_variable>
#include <mutex>

#include "nocopyable.h"

namespace OHOS::HDI::FaceAuth {

class TaskQueue : public NoCopyable {
public:
    using TaskFunc = std::function<void()>;

    TaskQueue();
    ~TaskQueue();

    bool AddTask(uint64_t id, TaskFunc taskFunc);
    void RemoveTask(uint64_t id);

private:
    struct Task {
        uint64_t id;
        TaskFunc taskFunc;
    };

    TaskFunc ScheduleTask();
    void WorkInThread();

    std::atomic_bool running_ = false;
    std::deque<Task> tasks_;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable hasTaskToDo_;
};
} // namespace OHOS::HDI::FaceAuth
#endif /* TASK_QUEUE_H */
