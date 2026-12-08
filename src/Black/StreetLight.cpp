#include "StreetLight.h"

#include <stdio.h>
#include <string.h>

#include "Game.h"
#include "Setup.h"

GStreetLight::GStreetLight(const MapCoords& coords) : GameThingWithPos(coords)
{
	GGame::g_game->GameLists.StreetLights.AddToFirst(this);
}

void GStreetLight::ToBeDeleted(bool32_t delete_now)
{
	GGame::g_game->GameLists.StreetLights.Remove(this);
	GameThingWithPos::ToBeDeleted(delete_now);
}

bool32_t GStreetLight::Load(GameOSFile& file)
{
	return GameThingWithPos::Load(file) != false;
}

bool32_t GStreetLight::Save(GameOSFile& file)
{
	return GameThingWithPos::Save(file) != false;
}

uint32_t GStreetLight::SaveObject(LHOSFile& file, const MapCoords& origin)
{
	char command[200];
	char position[100];

	uint32_t saved = CheckAndSetSaved();
	if (saved)
	{
		MapCoords coords = &origin != NULL ? Pos - origin : Pos;
		sprintf(command, GSetup::GetCommandAsText(SCRIPT_FEATURE_COMMANDS_CREATE_STREET_LIGHT),
		        coords.ConvertToText(position));
		GSetup::WriteToFile(this, file, command, strlen(command));
	}
	return saved;
}

void GStreetLight::SaveAllStreetLights(LHOSFile& file, const MapCoords& origin)
{
	for (GStreetLight* light = GGame::g_game->GameLists.StreetLights.Get(); light != NULL;
	     light = GGame::g_game->GameLists.StreetLights.GetNext(light))
	{
		light->SaveObject(file, origin);
	}
}
