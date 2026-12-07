#include "GameArea.h"

#include <stdio.h>
#include <string.h>

#include "Game.h"
#include "Setup.h"

GameArea::GameArea(const MapCoords& coords, float radius)
{
	Pos = coords;
	Radius = radius;
	GGame::g_game->map.Areas.AddToFirst(this);
}

GameArea::~GameArea()
{
	GGame::g_game->map.Areas.Remove(this);
}

bool32_t GameArea::SaveObject(LHOSFile& file, const MapCoords& origin)
{
	char      command[200];
	char      position[100];
	MapCoords coords = &origin != NULL ? Pos - origin : Pos;

	sprintf(command, GSetup::GetCommandAsText(SCRIPT_FEATURE_COMMANDS_CREATE_AREA), coords.ConvertToText(position),
	        Radius);
	GSetup::WriteToFile(this, file, command, strlen(command));
	return true;
}

void GameArea::SaveAll(LHOSFile& file, const MapCoords& origin)
{
	GameArea* area = NULL;
	while ((area = GGame::g_game->map.Areas.GetNext(area)) != NULL)
	{
		area->SaveObject(file, origin);
	}
}
