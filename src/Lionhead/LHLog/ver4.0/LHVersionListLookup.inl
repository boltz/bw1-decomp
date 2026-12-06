// BW1W120 10008230 BW1M119 null
#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
template <> LHVersion* LHLinkedList<LHVersion*>::GetAtPosition(long position)
#else
T GetAtPosition(long position)
#endif
{
	Node* t_node = GetNodeAtPosition(position);
	LH_ASSERT_CORRECTIVE_AT(700, LH_TEMPLATE_FILEPATH, t_node, "No node at position", return 0;);
	return t_node->Data;
}
