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

#include <gtest/gtest.h>
#include <vector>

namespace OHOS {
namespace HDI {
namespace FaceAuth {
using namespace testing;
using namespace testing::ext;

class DoubleLinkedListTest : public testing::Test {
public:
    static void SetUpTestCase() {};
    static void TearDownTestCase() {};
    void SetUp() {};
    void TearDown() {};
};

/* ==================== Init Tests ==================== */

/**
 * @tc.name: DoubleLinkedListTest_InitNode_001
 * @tc.desc: Test InitDoubleLinkedListNode sets prev/next to self
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, InitNode_001, TestSize.Level0)
{
    DoubleLinkedList node;
    node.prev = nullptr;
    node.next = nullptr;
    InitDoubleLinkedListNode(&node);
    ASSERT_EQ(node.prev, &node);
    ASSERT_EQ(node.next, &node);
}

/**
 * @tc.name: DoubleLinkedListTest_InitNode_Null_001
 * @tc.desc: Test InitDoubleLinkedListNode with null should not crash
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, InitNode_Null_001, TestSize.Level0)
{
    InitDoubleLinkedListNode(nullptr);
}

/* ==================== AddNodeAfter Tests ==================== */

/**
 * @tc.name: DoubleLinkedListTest_AddNodeAfterHead_001
 * @tc.desc: Test AddNodeAfterDoubleLinkedListHead adds node right after head
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, AddNodeAfterHead_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);

    DoubleLinkedList node1;
    InitDoubleLinkedListNode(&node1);
    AddNodeAfterDoubleLinkedListHead(&head, &node1);

    ASSERT_EQ(head.next, &node1);
    ASSERT_EQ(node1.prev, &head);
    ASSERT_EQ(node1.next, &head);
    ASSERT_EQ(head.prev, &node1);
}

/**
 * @tc.name: DoubleLinkedListTest_AddNodeAfterHead_Multiple_001
 * @tc.desc: Test adding multiple nodes after head (stack order)
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, AddNodeAfterHead_Multiple_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);

    DoubleLinkedList node1, node2, node3;
    InitDoubleLinkedListNode(&node1);
    InitDoubleLinkedListNode(&node2);
    InitDoubleLinkedListNode(&node3);

    AddNodeAfterDoubleLinkedListHead(&head, &node1);
    AddNodeAfterDoubleLinkedListHead(&head, &node2);
    AddNodeAfterDoubleLinkedListHead(&head, &node3);

    /* Order should be: head -> node3 -> node2 -> node1 -> head */
    ASSERT_EQ(head.next, &node3);
    ASSERT_EQ(node3.next, &node2);
    ASSERT_EQ(node2.next, &node1);
    ASSERT_EQ(node1.next, &head);
}

/**
 * @tc.name: DoubleLinkedListTest_AddNodeAfterHead_Null_001
 * @tc.desc: Test AddNodeAfterDoubleLinkedListHead with null params
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, AddNodeAfterHead_Null_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);
    DoubleLinkedList node;
    InitDoubleLinkedListNode(&node);

    AddNodeAfterDoubleLinkedListHead(nullptr, &node);
    AddNodeAfterDoubleLinkedListHead(&head, nullptr);
    /* head should still be self-referencing */
    ASSERT_EQ(head.next, &head);
}

/* ==================== AddNodeAtTail Tests ==================== */

/**
 * @tc.name: DoubleLinkedListTest_AddNodeAtTail_001
 * @tc.desc: Test AddNodeAtDoubleLinkedListTail adds node at end
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, AddNodeAtTail_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);

    DoubleLinkedList node1;
    InitDoubleLinkedListNode(&node1);
    AddNodeAtDoubleLinkedListTail(&head, &node1);

    ASSERT_EQ(head.prev, &node1);
    ASSERT_EQ(node1.next, &head);
    ASSERT_EQ(node1.prev, &head);
    ASSERT_EQ(head.next, &node1);
}

/**
 * @tc.name: DoubleLinkedListTest_AddNodeAtTail_Multiple_001
 * @tc.desc: Test adding multiple nodes at tail (queue order)
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, AddNodeAtTail_Multiple_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);

    DoubleLinkedList node1, node2, node3;
    InitDoubleLinkedListNode(&node1);
    InitDoubleLinkedListNode(&node2);
    InitDoubleLinkedListNode(&node3);

    AddNodeAtDoubleLinkedListTail(&head, &node1);
    AddNodeAtDoubleLinkedListTail(&head, &node2);
    AddNodeAtDoubleLinkedListTail(&head, &node3);

    /* Order should be: head -> node1 -> node2 -> node3 -> head */
    ASSERT_EQ(head.next, &node1);
    ASSERT_EQ(node1.next, &node2);
    ASSERT_EQ(node2.next, &node3);
    ASSERT_EQ(node3.next, &head);
    ASSERT_EQ(head.prev, &node3);
}

/**
 * @tc.name: DoubleLinkedListTest_AddNodeAtTail_Null_001
 * @tc.desc: Test AddNodeAtDoubleLinkedListTail with null params
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, AddNodeAtTail_Null_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);
    DoubleLinkedList node;
    InitDoubleLinkedListNode(&node);

    AddNodeAtDoubleLinkedListTail(nullptr, &node);
    AddNodeAtDoubleLinkedListTail(&head, nullptr);
    ASSERT_EQ(head.next, &head);
}

/* ==================== RemoveNode Tests ==================== */

/**
 * @tc.name: DoubleLinkedListTest_RemoveNode_001
 * @tc.desc: Test RemoveDoubleLinkedListNode removes middle node
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, RemoveNode_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);

    DoubleLinkedList node1, node2, node3;
    InitDoubleLinkedListNode(&node1);
    InitDoubleLinkedListNode(&node2);
    InitDoubleLinkedListNode(&node3);

    AddNodeAtDoubleLinkedListTail(&head, &node1);
    AddNodeAtDoubleLinkedListTail(&head, &node2);
    AddNodeAtDoubleLinkedListTail(&head, &node3);

    /* Remove middle node */
    RemoveDoubleLinkedListNode(&node2);

    ASSERT_EQ(head.next, &node1);
    ASSERT_EQ(node1.next, &node3);
    ASSERT_EQ(node3.prev, &node1);
    ASSERT_EQ(node2.prev, nullptr);
    ASSERT_EQ(node2.next, nullptr);
}

/**
 * @tc.name: DoubleLinkedListTest_RemoveNode_Null_001
 * @tc.desc: Test RemoveDoubleLinkedListNode with null should not crash
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, RemoveNode_Null_001, TestSize.Level0)
{
    RemoveDoubleLinkedListNode(nullptr);
}

/**
 * @tc.name: DoubleLinkedListTest_RemoveFirstNode_001
 * @tc.desc: Test removing the first node after head
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, RemoveFirstNode_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);

    DoubleLinkedList node1, node2;
    InitDoubleLinkedListNode(&node1);
    InitDoubleLinkedListNode(&node2);

    AddNodeAtDoubleLinkedListTail(&head, &node1);
    AddNodeAtDoubleLinkedListTail(&head, &node2);

    RemoveDoubleLinkedListNode(&node1);

    ASSERT_EQ(head.next, &node2);
    ASSERT_EQ(node2.prev, &head);
}

/* ==================== Iterator Tests ==================== */

/**
 * @tc.name: DoubleLinkedListTest_Iterator_Empty_001
 * @tc.desc: Test iterator on empty list has no elements
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, Iterator_Empty_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);

    DoubleLinkedListIterator iter;
    DoubleLinkedListIteratorInit(&iter, &head);
    ASSERT_FALSE(DoubleLinkedListIteratorHasNext(&iter));
}

/**
 * @tc.name: DoubleLinkedListTest_Iterator_MultipleNodes_001
 * @tc.desc: Test iterator traverses all nodes in order
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, Iterator_MultipleNodes_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);

    DoubleLinkedList node1, node2, node3;
    InitDoubleLinkedListNode(&node1);
    InitDoubleLinkedListNode(&node2);
    InitDoubleLinkedListNode(&node3);

    AddNodeAtDoubleLinkedListTail(&head, &node1);
    AddNodeAtDoubleLinkedListTail(&head, &node2);
    AddNodeAtDoubleLinkedListTail(&head, &node3);

    DoubleLinkedListIterator iter;
    DoubleLinkedListIteratorInit(&iter, &head);

    std::vector<DoubleLinkedList *> visited;
    while (DoubleLinkedListIteratorHasNext(&iter)) {
        visited.push_back(DoubleLinkedListIteratorGet(&iter));
        DoubleLinkedListIteratorNext(&iter);
    }

    ASSERT_EQ(visited.size(), 3u);
    ASSERT_EQ(visited[0], &node1);
    ASSERT_EQ(visited[1], &node2);
    ASSERT_EQ(visited[2], &node3);
}

/**
 * @tc.name: DoubleLinkedListTest_Iterator_Null_001
 * @tc.desc: Test iterator functions with null params
 * @tc.type: FUNC
 */
HWTEST_F(DoubleLinkedListTest, Iterator_Null_001, TestSize.Level0)
{
    DoubleLinkedList head;
    InitDoubleLinkedListNode(&head);

    DoubleLinkedListIterator iter;
    DoubleLinkedListIteratorInit(nullptr, &head);
    DoubleLinkedListIteratorInit(&iter, nullptr);

    ASSERT_FALSE(DoubleLinkedListIteratorHasNext(nullptr));
    ASSERT_EQ(DoubleLinkedListIteratorGet(nullptr), nullptr);
    DoubleLinkedListIteratorNext(nullptr);
}

} // namespace FaceAuth
} // namespace HDI
} // namespace OHOS
