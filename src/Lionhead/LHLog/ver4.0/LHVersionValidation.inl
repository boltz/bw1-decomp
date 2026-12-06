LHVersion::VALIDATION LHVersion::ValidateBlock()
{
	VALIDATION validation;
	if (!strcmp(LH_VERSION_START_TAG, Block->StartTag))
	{
		validation = VALIDATION_PLAIN;
	}
	else if (!strcmp(LH_VERSION_ENCRYPTED_TAG, Block->StartTag))
	{
		validation = VALIDATION_ENCRYPTED;
		DecryptBlock((uint8_t*)Block->Build, sizeof(LHVersionBlock) - sizeof(Block->StartTag));
		strcpy(Block->StartTag, LH_VERSION_START_TAG);
		unsigned long checksum = ChecksumBlock((uint8_t*)Block, Block->Checksum - Block->StartTag);
		unsigned long stored;
		memcpy(&stored, Block->Checksum, sizeof(stored));
		if (stored != checksum)
		{
			validation = VALIDATION_INVALID;
		}
	}
	else
	{
		validation = VALIDATION_INVALID;
	}

	if (strcmp(LH_VERSION_END_TAG, Block->EndTag))
	{
		validation = VALIDATION_INVALID;
	}
	return validation;
}
