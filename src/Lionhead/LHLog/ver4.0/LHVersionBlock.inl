unsigned long LHVersion::ChecksumBlock(uint8_t* block, uint16_t length)
{
	srand(LH_VERSION_CRYPT_SEED);
	unsigned long checksum = 0;
	for (uint16_t i = 0; i < length; i++)
	{
		checksum += block[i] + rand();
		srand(checksum);
	}
	return checksum;
}

#if !defined(VERSION_BW1W120) && !defined(VERSION_BW1W130)
#include "LHVersionValidation.inl"
#endif

void LHVersion::DecryptBlock(uint8_t* block, uint16_t length)
{
	srand(LH_VERSION_CRYPT_SEED);
	uint8_t* data = block;
	for (uint16_t i = 0; i < length; i++)
	{
		uint8_t key = rand();
		*data++ -= key;
	}
}

void LHVersion::EncryptBlock(uint8_t* block, uint16_t length)
{
	srand(LH_VERSION_CRYPT_SEED);
	uint8_t* data = block;
	for (uint16_t i = 0; i < length; i++)
	{
		uint8_t key = rand();
		*data++ += key;
	}
}
