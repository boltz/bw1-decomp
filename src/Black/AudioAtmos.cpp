#include <string.h>

#include "Audio.h"
#include "AtmosTypeInfo.h"
#include "Game.h"
#include "Global.h"
#include "SoundMap.h"

#include <Lionhead/LHAudio/ver7.0/LH_AudioBank.h>
#include <Lionhead/LHAudio/ver7.0/LH_AudioSystem.h>

#define ATMOS_BANK_DIR          "audio/sfx/atmos/"
#define ATMOS_OCEAN_BANK_PATH   ATMOS_BANK_DIR "ocean.sad"
#define ATMOS_LAKE_BANK_PATH    ATMOS_BANK_DIR "lake.sad"
#define ATMOS_SHORE_BANK_PATH   ATMOS_BANK_DIR "shore.sad"
#define ATMOS_JUNGLE_BANK_PATH  ATMOS_BANK_DIR "jungle.sad"
#define ATMOS_ARCTIC_BANK_PATH  ATMOS_BANK_DIR "arctic.sad"
#define ATMOS_DESERT_BANK_PATH  ATMOS_BANK_DIR "desert.sad"
#define ATMOS_COUNTRY_BANK_PATH ATMOS_BANK_DIR "country.sad"
#define ATMOS_SWAMP_BANK_PATH   ATMOS_BANK_DIR "swamp.sad"
#define ATMOS_STREAM_BANK_PATH  ATMOS_BANK_DIR "stream.sad"
#define ATMOS_HIGH_BANK_PATH    ATMOS_BANK_DIR "high.sad"
#define ATMOS_NIGHT_BANK_PATH   ATMOS_BANK_DIR "night.sad"
#define ATMOS_RAIN_BANK_PATH    ATMOS_BANK_DIR "rain.sad"
#define ATMOS_WIND_BANK_PATH    ATMOS_BANK_DIR "wind.sad"

AtmosTypeInfo AtmosTypeInfo::Types[NUM_ATMOS_TYPES] = {
	{"ATMOS_TYPE_NONE", NULL, false},                              //
	{"ATMOS_TYPE_SEA", ATMOS_OCEAN_BANK_PATH, false},              //
	{"ATMOS_TYPE_STILL_FRESH_WATER", ATMOS_LAKE_BANK_PATH, false}, //
	{"ATMOS_TYPE_COASTAL", ATMOS_SHORE_BANK_PATH, false},          //
	{"ATMOS_TYPE_JUNGLE", ATMOS_JUNGLE_BANK_PATH, true},           //
	{"ATMOS_TYPE_ARCTIC", ATMOS_ARCTIC_BANK_PATH, false},          //
	{"ATMOS_TYPE_DESERT", ATMOS_DESERT_BANK_PATH, true},           //
	{"ATMOS_TYPE_COUNTRYSIDE", ATMOS_COUNTRY_BANK_PATH, true},     //
	{"ATMOS_TYPE_SWAMP", ATMOS_SWAMP_BANK_PATH, true},             //
	{"ATMOS_TYPE_RUNNING_WATER", ATMOS_STREAM_BANK_PATH, false},   //
	{"ATMOS_TYPE_STRATOSPHERE", ATMOS_HIGH_BANK_PATH, false},      //
	{"ATMOS_TYPE_NIGHT", ATMOS_NIGHT_BANK_PATH, true},             //
	{"ATMOS_TYPE_RAIN", ATMOS_RAIN_BANK_PATH, false},              //
	{"ATMOS_TYPE_WIND", ATMOS_WIND_BANK_PATH, false},              //
};

void GAudio::InitAtmos()
{
	AtmosBanksLoaded = false;
	LoadAtmosSoundBanks();
	memset(AtmosTargetVolumes, 0, sizeof(AtmosTargetVolumes));
	memset(AtmosVolumes, 0, sizeof(AtmosVolumes));
}

void GAudio::LoadAtmosSoundBanks()
{
	if (!AtmosBanksLoaded)
	{
		for (unsigned int i = 0; i < NUM_ATMOS_TYPES; i++)
		{
			if (AtmosTypeInfo::Types[i].Filename != NULL)
			{
				AtmosBanks[i] = AudioSystem->LHBankRegister(AtmosTypeInfo::Types[i].Filename, LH_BANK_MODE_HEAP);
			}
			else
			{
				AtmosBanks[i] = NULL;
			}
		}
		AtmosBanksLoaded = true;
	}
}

void GAudio::ReleaseAtmosSoundBanks()
{
	if (AtmosBanksLoaded == true)
	{
		for (int i = 0; i < NUM_ATMOS_TYPES; i++)
		{
			if (AtmosBanks[i] != NULL)
			{
				AudioSystem->LHBankRelease(AtmosBanks[i]);
				AtmosBanks[i] = NULL;
			}
		}
		AtmosBanksLoaded = false;
	}
}

void GAudio::ProcessAtmosBanks()
{
	for (int i = 0; i < NUM_ATMOS_TYPES; i++)
	{
		if (Alignment > ATMOS_ALIGNMENT_GROUP_THRESHOLD)
		{
			AudioSystem->LHAtmosSetGroup(AtmosBanks[i], ATMOS_ALIGNMENT_GROUP_ABOVE_THRESHOLD);
		}
		else
		{
			AudioSystem->LHAtmosSetGroup(AtmosBanks[i], ATMOS_ALIGNMENT_GROUP_AT_OR_BELOW_THRESHOLD);
		}
		float step;
		if (AtmosVolumes[i] > ATMOS_VOLUME_FAST_MAX || AtmosVolumes[i] <= ATMOS_VOLUME_FAST_MIN)
		{
			step = ATMOS_VOLUME_STEP_SLOW;
		}
		else
		{
			step = ATMOS_VOLUME_STEP_FAST;
		}
		AtmosVolumes[i] = GetAtmosVolume(i) < GetAtmosTargetVolume(i)
		                      ? min(GetAtmosTargetVolume(i), GetAtmosVolume(i) + step)
		                      : max(GetAtmosTargetVolume(i), GetAtmosVolume(i) - step);
		float volume = AtmosVolumes[i];
		long  sentVolume = (long)(volume * LH_SAMPLE_VOLUME_MAX);
		AudioSystem->LHAtmosSetBankVolume(AtmosBanks[i], sentVolume);
		GGlobal::Global.debug.SetMessage(ATMOS_DEBUG_CATEGORY, "%s Vol=%3.3f Sent=%d Step=%d",
		                                 AtmosTypeInfo::Types[i].Name, volume, sentVolume,
		                                 (int)(step * ATMOS_DEBUG_STEP_PERCENT));
	}
}

void GAudio::CalculateAtmosTargetVolumes()
{
	if (IsInsideCitadel())
	{
		for (int i = 0; i <= NUM_ATMOS_TYPES; i++)
		{
			AtmosTargetVolumes[i] = 0.0f;
		}
	}
	else
	{
		for (int i = 0; i <= NUM_ATMOS_TYPES; i++)
		{
			float volume = GGame::g_game->SoundMap->Volumes[i];
			AtmosTargetVolumes[i] = volume;
		}
	}
}
