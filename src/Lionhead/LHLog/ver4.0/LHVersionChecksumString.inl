void LHVersion::SetModuleChecksumString(char* string)
{
	ModuleChecksumString = (char*)malloc(strlen(string) + 1);
	if (ModuleChecksumString)
	{
		strcpy(ModuleChecksumString, string);
	}
	else
	{
		LH_LOG_ERROR_AT(348, SOURCE_DIRECTORY "LHVersion.cpp", LH_LOG_CODE_NO_MEMORY, LH_LOG_NO_MEMORY_TEXT);
		ModuleChecksum = LH_VERSION_INVALID_CHECKSUM;
	}
}
