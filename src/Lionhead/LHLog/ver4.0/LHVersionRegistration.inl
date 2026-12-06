LHVersion::LHVersion(LHVersionBlock* block)
{
	CurrentListState = IDC_VERSION_CHANGES;
	if (VersionInfo == NULL)
	{
		VersionInfo = new LHLinkedList<LHVersion*>[LH_VERSION_LIST_COUNT];
	}

	Block = block;
	if (LHLogger::DLLHModule == NULL)
	{
		LHLogger::DLLHModule = GetModuleHandle("LHLogR.dll");
	}

	VALIDATION validation = ValidateBlock();
	if (validation == VALIDATION_INVALID)
	{
		LH_ASSERT_AT(224, SOURCE_DIRECTORY "LHVersion.cpp", !(1),
		             LHSPrintf("Tim: Invalid version block <%s>", block->Name));
		exit(0);
	}

	if (ProcessFields() != LH_OK || FindKey(block->Name) != NULL)
	{
		return;
	}

	if (!_stricmp(LH_VERSION_NONE, block->Recipient))
	{
		block->Recipient[0] = '\0';
	}

	bool32_t hasPassword;
	if (!_stricmp(LH_VERSION_NONE, block->Password))
	{
		hasPassword = false;
		block->Password[0] = '\0';
	}
	else
	{
		hasPassword = true;
	}

	if (!_stricmp(LH_VERSION_NONE, block->Expiry))
	{
		block->Expiry[0] = '\0';
	}

	bool32_t isNewer;
	if (CheckForNewerVersion(&RegistryBlock))
	{
		VersionInfo[LH_VERSION_LIST_CHANGES].Add(this);
		isNewer = true;
	}
	else
	{
		isNewer = false;
	}

#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
	if (CheckForSameVersion(Block, &RegistryBlock))
#else
	if (CheckForSameVersion(&RegistryBlock, Block))
#endif
	{
		Block->Password[0] = '\0';
	}

	if (validation == VALIDATION_PLAIN && Block->Password[0])
	{
		LH_ASSERT_FORCED_AT(272, SOURCE_DIRECTORY "LHVersion.cpp", 0,
		                    "Tim: ***Warning: Unencrypted password block found");
	}

	VersionInfo[LH_VERSION_LIST_ALL].Add(this);

	if (Block->Expiry[0] && !CheckExpiry() && hasPassword)
	{
		ShowCopyrightDialog();
		exit(0);
	}

	if (Block->Password[0] || strlen(Block->Recipient))
	{
		ShowCopyrightDialog();
		if (Declined == true)
		{
			exit(0);
		}
	}

	if (isNewer || hasPassword)
	{
		UpdateRegistry(Block);
	}

	if (ModuleChecksum == 0)
	{
		ComputeModuleChecksum();
	}
}
