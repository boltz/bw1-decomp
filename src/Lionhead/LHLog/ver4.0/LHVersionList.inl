// BW1W120 100074f0 BW1M119 0116fef0 (LHCombined Release)
#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
template <> LHLinkedList<LHVersion*>::LHLinkedList()
#else
LHLinkedList()
#endif
{
	Count = 0;
	Head.Set(NULL);
}

// BW1W120 10007500 BW1M119 0116f010 (LHCombined Release)
#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
template <> LHLinkedList<LHVersion*>::~LHLinkedList()
#else
~LHLinkedList()
#endif
{
	LH_ASSERT_AT(563, LH_TEMPLATE_FILEPATH, !Count, "Must Clear List before destructing");
}

// BW1W120 100075f0 BW1M119 null
#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
template <> bool32_t LHLinkedList<LHVersion*>::Add(LHVersion* data)
#else
bool32_t Add(T data)
#endif
{
	if (data)
	{
		Node* node = new Node(data, Head.Get());
		if (node)
		{
			Head.Set(node);
			Count++;
		}
		return true;
	}
	return false;
}

// BW1W120 10007630 BW1M119 null
#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
template <> LHLinkedNode<LHVersion*>* LHLinkedList<LHVersion*>::GetNodeAtPosition(long position)
#else
LHLinkedNode<T>* GetNodeAtPosition(long position)
#endif
{
	LH_ASSERT_CORRECTIVE_AT(679, LH_TEMPLATE_FILEPATH, Count > 0, "Paul: Linked List Count Error", return 0;);
	LH_ASSERT_CORRECTIVE_AT(680, LH_TEMPLATE_FILEPATH, Head.Get(), "Paul: Linked List Has No Head", return 0;);
	LH_ASSERT_CORRECTIVE_AT(681, LH_TEMPLATE_FILEPATH, position < (SLONG)Count,
	                        "Paul: Linked List Position Wanted Less than Count", return 0;);

	Node* t_node = Head.Get();
	for (long i = 0; i < position; i++)
	{
		t_node = t_node->Next.Get();
	}

	LH_ASSERT_AT(691, LH_TEMPLATE_FILEPATH, t_node, "Paul: Linked List Value Returning Is Null");
	return t_node;
}

#if !defined(VERSION_BW1W120) && !defined(VERSION_BW1W130)
#include "LHVersionListLookup.inl"
#endif

// BW1W120 10007a20 BW1M119 0116f090 (LHCombined Release)
#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
template <> void LHLinkedList<LHVersion*>::Remove(LHVersion* data, bool only_first)
#else
void Remove(T data, bool only_first = false)
#endif
{
	bool deleted_one = false;
	LH_ASSERT_AT(795, LH_TEMPLATE_FILEPATH, Count > 0, "Peter: Linked List Count Error");
	LH_ASSERT_AT(796, LH_TEMPLATE_FILEPATH, Head.Get(), "Peter: Linked List No Head Error");

	Node* last_node = NULL;
	Node* next;
	for (Node* node = Head.Get(); node != NULL; node = next)
	{
		next = node->Next.Get();
		if (node->Data == data)
		{
			if (node == Head.Get())
			{
				Head.Set(next);
			}
			else
			{
				LH_ASSERT_AT(810, LH_TEMPLATE_FILEPATH, last_node, "Peter: Damn Richard won the bet");
				last_node->Next.Set(node->Next.Get());
			}
			LH_ASSERT_AT(813, LH_TEMPLATE_FILEPATH, Count, "Peter: Count in linked list wrong");
			Count--;
			deleted_one = true;
			delete node;
			if (only_first)
			{
				return;
			}
		}
		else
		{
			last_node = node;
		}
	}
	LH_ASSERT_AT(827, LH_TEMPLATE_FILEPATH, deleted_one == true, "Peter: Not Found in linked list");
}
