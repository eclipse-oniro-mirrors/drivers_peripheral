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

#include "task_queue.h"
#include <algorithm>

namespace OHOS::HDI::FaceAuth {

TaskQueue::TaskQueue()
{
    running_.store(true, std::memory_order_release);
    thread_ = std::thread(&TaskQueue::WorkInThread, this);
}

TaskQueue::~TaskQueue()
{
    {
        std::lock_guard lock(mutex_);
        running_.store(false, std::memory_order_release);
    }
    hasTaskToDo_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
}

bool TaskQueue::AddTask(uint64_t id, TaskFunc taskFunc)
{
    std::lock_guard lock(mutex_);
    auto ok = std::all_of(tasks_.begin(), tasks_.end(), [id](const Task& t) {
        return t.id != id;
    });
    if (ok) {
        Task task = {id, taskFunc};
        tasks_.emplace_back(task);
        hasTaskToDo_.notify_one();
    }
    return ok;
}

void TaskQueue::RemoveTask(uint64_t id)
{
    std::lock_guard lock(mutex_);
    auto iter = std::remove_if(
        tasks_.begin(), tasks_.end(),
        [id](const Task &t) {
            return t.id == id;
        });
    tasks_.erase(iter, tasks_.end());
}

TaskQueue::TaskFunc TaskQueue::ScheduleTask()
{
    std::unique_lock lock(mutex_);
    if (tasks_.empty() && running_.load(std::memory_order_acquire)) {
        hasTaskToDo_.wait(lock, [this] { return !tasks_.empty() || !running_.load(std::memory_order_acquire); });
    }
    if (tasks_.empty() || !running_.load(std::memory_order_acquire)) {
        tasks_.clear();
        return nullptr;
    }
    auto task = tasks_.front();
    tasks_.pop_front();
    return task.taskFunc;
}

void TaskQueue::WorkInThread()
{
    while (running_.load(std::memory_order_acquire)) {
        auto taskFunc = ScheduleTask();
        if (taskFunc) {
            taskFunc();
        }
    }
}
} // namespace OHOS::HDI::FaceAuth
