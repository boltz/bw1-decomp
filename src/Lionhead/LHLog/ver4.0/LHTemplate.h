#ifndef BW1_DECOMP_LH_TEMPLATE_INCLUDED_H
#define BW1_DECOMP_LH_TEMPLATE_INCLUDED_H

#include <stddef.h> /* For NULL */

#include <re_common.h> /* For bool32_t */

#include "LHAssert.h"

#if defined(VERSION_BW1W110) || defined(VERSION_BW1WCI)
#undef ORIGINAL_LINE
#define ORIGINAL_LINE(line) ((line) - 1)
#elif defined(VERSION_BW1W100)
#undef ORIGINAL_LINE
#define ORIGINAL_LINE(line) ((line) - 18)
#endif

#define LH_TEMPLATE_FILEPATH RELEASED_HEADERS_DIRECTORY "LHTemplate.h"

typedef long SLONG;

template <class T> class LHFastPointer
{
public:
	// BW1W120 inlined BW1M119 0116ee70 (LHCombined Release)
	T* Get() const { return Pointer; }
	// BW1W120 inlined BW1M119 0116fe10 (LHCombined Release)
	void Set(T* pointer) { Pointer = pointer; }

private:
	T* Pointer;
};

template <class T> class LHLinkedNode
{
public:
	// BW1W120 inlined BW1M119 0116fe80 (LHCombined Release)
	LHLinkedNode(T data, LHLinkedNode<T>* next)
	{
		Data = data;
		Next.Set(next);
	}

	LHFastPointer<LHLinkedNode<T> > Next;
	T                               Data; /* 0x4 */
};

template <class T> class LHLinkedList
{
	typedef LHLinkedNode<T> Node;

public:
#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
	LHLinkedList();
	~LHLinkedList();
	bool32_t         Add(T data);
	LHLinkedNode<T>* GetNodeAtPosition(long position);
	T                GetAtPosition(long position);
	void             Remove(T data, bool only_first = false);
#else
#include "LHVersionList.inl"
#endif

	// BW1W120 inlined BW1M119 0116eec0 (LHCombined Release)
	LHLinkedNode<T>* GetStart() const { return Head.Get(); }

	// BW1W120 inlined BW1M119 inlined
	void RemoveAll()
	{
		LHLinkedNode<T>* node;
		while ((node = Head.Get()) != NULL)
		{
			Remove(node->Data);
		}
	}

	LHFastPointer<LHLinkedNode<T> > Head;
	unsigned long                   Count; /* 0x4 */
};

#undef ORIGINAL_LINE
#define ORIGINAL_LINE(line) (line)

#endif /* BW1_DECOMP_LH_TEMPLATE_INCLUDED_H */
