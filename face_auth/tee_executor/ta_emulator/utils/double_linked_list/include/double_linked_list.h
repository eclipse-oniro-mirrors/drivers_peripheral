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

#ifndef DOUBLE_LINKED_LIST_H
#define DOUBLE_LINKED_LIST_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DoubleLinkedListNode {
    struct DoubleLinkedListNode *prev;
    struct DoubleLinkedListNode *next;
} DoubleLinkedList;

void InitDoubleLinkedListNode(DoubleLinkedList *node);
void AddNodeAfterDoubleLinkedListHead(DoubleLinkedList *head, DoubleLinkedList *node);
void AddNodeAtDoubleLinkedListTail(DoubleLinkedList *head, DoubleLinkedList *node);
void RemoveDoubleLinkedListNode(DoubleLinkedList *node);

typedef struct DoubleLinkedListIterator {
    DoubleLinkedList *head;
    DoubleLinkedList *curr;
    DoubleLinkedList tmp;
} DoubleLinkedListIterator;

void DoubleLinkedListIteratorInit(DoubleLinkedListIterator *iter, DoubleLinkedList *head);
bool DoubleLinkedListIteratorHasNext(const DoubleLinkedListIterator *iter);
DoubleLinkedList *DoubleLinkedListIteratorGet(const DoubleLinkedListIterator *iter);
void DoubleLinkedListIteratorNext(DoubleLinkedListIterator *iter);

#ifdef __cplusplus
}
#endif
#endif /* DOUBLE_LINKED_LIST_H */
