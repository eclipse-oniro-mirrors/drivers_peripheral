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

#include "double_linked_list.h"
#include <stddef.h>

void InitDoubleLinkedListNode(DoubleLinkedList *node)
{
    if (node == NULL) {
        return;
    }
    node->prev = node;
    node->next = node;
}

void AddNodeAfterDoubleLinkedListHead(DoubleLinkedList *head, DoubleLinkedList *node)
{
    if (head == NULL || node == NULL) {
        return;
    }
    if (head->next == NULL) {
        head->next = head;
    }
    head->next->prev = node;
    node->next = head->next;
    head->next = node;
    node->prev = head;
}

void AddNodeAtDoubleLinkedListTail(DoubleLinkedList *head, DoubleLinkedList *node)
{
    if (head == NULL || node == NULL) {
        return;
    }
    if (head->prev == NULL) {
        head->prev = head;
    }
    head->prev->next = node;
    node->prev = head->prev;
    head->prev = node;
    node->next = head;
}

void RemoveDoubleLinkedListNode(DoubleLinkedList *node)
{
    if (node == NULL) {
        return;
    }
    if (node->next != NULL) {
        node->next->prev = node->prev;
    }
    if (node->prev != NULL) {
        node->prev->next = node->next;
    }
    node->prev = NULL;
    node->next = NULL;
}

void DoubleLinkedListIteratorInit(DoubleLinkedListIterator *iter, DoubleLinkedList *head)
{
    if (iter == NULL || head == NULL) {
        return;
    }
    iter->head = head;
    iter->curr = head->next;
    if (iter->curr != head) {
        iter->tmp = *iter->curr;
    }
}

bool DoubleLinkedListIteratorHasNext(const DoubleLinkedListIterator *iter)
{
    if (iter == NULL || iter->head == NULL) {
        return false;
    }
    return iter->curr != iter->head;
}

DoubleLinkedList *DoubleLinkedListIteratorGet(const DoubleLinkedListIterator *iter)
{
    if (iter == NULL) {
        return NULL;
    }
    return iter->curr;
}

void DoubleLinkedListIteratorNext(DoubleLinkedListIterator *iter)
{
    if (iter == NULL || iter->head == NULL || iter->curr == iter->head) {
        return;
    }
    iter->curr = iter->tmp.next;
    if (iter->curr != iter->head) {
        iter->tmp = *iter->curr;
    }
}
