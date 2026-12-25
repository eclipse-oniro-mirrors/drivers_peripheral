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

#ifndef FRAMEWORK_TA_SCHEDULE_INFO_H
#define FRAMEWORK_TA_SCHEDULE_INFO_H

#include "common_define.h"

#ifdef __cplusplus
extern "C" {
#endif

void SetScheduleId(uint64_t scheduleId);
uint64_t GetScheduleId(void);

void SetScheduleState(ScheduleState state);
ScheduleState GetScheduleState(void);

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* FRAMEWORK_TA_SCHEDULE_INFO_H */
