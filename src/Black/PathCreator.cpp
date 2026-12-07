#include "PathCreator.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

#include <LHALL/Released/Headers/LHReleasedOSFile.h>
#include <Lionhead/LHFile/ver3.0/LHDir.h>
#include <Lionhead/LHLib/ver5.0/LHWin.h>
#include <Lionhead/LHLog/ver4.0/LHRegistry.h>
#include <Lionhead/LHMultiplayer/ver4.0/LHNetUtils.h>

#include "ColourConstants.h" /* For White */

PathCreator::PathCreator()
{
	DevBlack = "\\dev\\black";
	profiles = "Profiles";
	SavedGames = "Saved Games";
	pictures = "Pictures";
	current = "Current";
	field_0x16 = "20";

	CurrentProfileKey = ProfileNameToKey(LHNetGetCurrentUsedProfile());
	char          gameDirectory[256];
	unsigned long size = sizeof(gameDirectory);
	strcpy(field_0x11c, CurrentProfileKey);

	LHRegistrySetCurrentKey(LH_REG_KEY_TYPE_USER);
	if (RegistryRetrieveString("Software\\Lionhead Studios Ltd\\Black & White", "GameDir", gameDirectory, &size) ==
	    LH_OK)
	{
#ifdef VERSION_BW1WCI
		sprintf(GameDir, "%s\\CreatureIsle", gameDirectory);
#else
		sprintf(GameDir, "%s", gameDirectory);
#endif
	}
	else
	{
		sprintf(GameDir, "%s", DevBlack);
	}
}

PathCreator::~PathCreator() {}

void PathCreator::UpdateCurrentProfile()
{
	CurrentProfileKey = ProfileNameToKey(LHNetGetCurrentUsedProfile());
	strcpy(field_0x11c, CurrentProfileKey);
}

void PathCreator::GetProfilePath(char* path)
{
	sprintf(path, ".\\%s", profiles);
}

void PathCreator::GetCurrentUserPath(char* path)
{
	char profilePath[256];
	GetProfilePath(profilePath);
	sprintf(path, "%s\\%s", profilePath, field_0x11c);
}

void PathCreator::GetSaveGamePath(char* path)
{
	char userPath[256];
	GetCurrentUserPath(userPath);
	sprintf(path, "%s\\%s", userPath, SavedGames);
}

void PathCreator::GetSaveGamePicturesPath(char* path)
{
	char savePath[256];
	GetSaveGamePath(savePath);
	sprintf(path, "%s\\%s", savePath, pictures);
}

void PathCreator::GetCurrentGamePath(char* path)
{
	char userPath[256];
	GetCurrentUserPath(userPath);
	sprintf(path, "%s\\%s", userPath, current);
}

void PathCreator::GetAutoSavePath(char* path)
{
	char savePath[256];
	GetSaveGamePath(savePath);
	sprintf(path, "%s\\%s", savePath, field_0x16);
}

bool32_t PathCreator::CheckPathExists(char* path)
{
	LHReleasedOSFile file;
	LHDir            dir;
	if (file.DirFindFirst(path, &dir, FILE_ATTRIBUTE_DIRECTORY) != LH_FILE_RESULT_OK)
	{
		return false;
	}
	file.DirFindEnd(&dir);
	return true;
}

bool32_t PathCreator::CheckFileExists(char* path)
{
	return LHOSFile::Exists(path) == LH_FILE_RESULT_OK;
}

bool32_t PathCreator::CreateDir(char* path)
{
	return CreateDirectoryA(path, NULL);
}

bool32_t PathCreator::DeleteDir(char* path)
{
	WIN32_FIND_DATAA findData;
	char             pattern[MAX_PATH];
	char             filePath[MAX_PATH];
	sprintf(pattern, "%s\\*.*", path);
	HANDLE search = FindFirstFileA(pattern, &findData);
	do
	{
		if (strcmp(findData.cFileName, ".") && strcmp(findData.cFileName, ".."))
		{
			if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			{
				DeleteDir(findData.cFileName);
			}
			else
			{
				sprintf(filePath, "%s\\%s", path, findData.cFileName);
				DeleteFileA(filePath);
			}
		}
	} while (FindNextFileA(search, &findData));
	FindClose(search);
	RemoveDirectoryA(path);
	return true;
}

bool32_t PathCreator::CreateFilledFile(char* path, unsigned int byteCount)
{
	LHReleasedOSFile file;
	unsigned char*   data = NEW(189) unsigned char[byteCount];
	memset(data, 0xFF, byteCount);
	if (file.Open(path, LH_FILE_NEW) != LH_FILE_RESULT_OK)
	{
		return false;
	}
	unsigned int written;
	file.Write(data, byteCount, &written);
	if (written != byteCount)
	{
		return false;
	}
	file.Close();
	delete[] data;
	return true;
}

bool32_t PathCreator::CheckGameDirectory()
{
	char directory[MAX_PATH];
	GetCurrentDirectoryA(sizeof(directory), directory);
	return _stricmp(directory, GameDir) == 0;
}

bool32_t PathCreator::CheckProfilePath()
{
	char path[256];
	GetProfilePath(path);
	return CheckPathExists(path);
}

bool32_t PathCreator::CheckCurrentUserPath()
{
	char path[256];
	GetCurrentUserPath(path);
	return CheckPathExists(path);
}

bool32_t PathCreator::CheckSaveGameDirectory()
{
	char path[256];
	GetSaveGamePath(path);
	return CheckPathExists(path);
}

bool32_t PathCreator::CheckSaveGamePicturesPath()
{
	char path[256];
	GetSaveGamePicturesPath(path);
	return CheckPathExists(path);
}

bool32_t PathCreator::CheckCurrentGameDirectory()
{
	char path[256];
	GetCurrentGamePath(path);
	return CheckPathExists(path);
}

bool32_t PathCreator::CheckCurrentAutoSavePath()
{
	char path[256];
	GetAutoSavePath(path);
	return CheckPathExists(path);
}

bool32_t PathCreator::CheckSaveGamePaths()
{
	if (!CheckGameDirectory())
	{
		return false;
	}
	if (!CheckProfilePath())
	{
		return false;
	}
	if (!CheckCurrentUserPath())
	{
		return false;
	}
	if (!CheckSaveGameDirectory())
	{
		return false;
	}
	if (!CheckSaveGamePicturesPath())
	{
		return false;
	}
	if (!CheckCurrentGameDirectory())
	{
		return false;
	}
	return CheckCurrentAutoSavePath() != false;
}

bool32_t PathCreator::CheckAndRecreateSaveGamePaths()
{
	char path[MAX_PATH];
	if (!CheckGameDirectory())
	{
		SetCurrentDirectoryA(GameDir);
	}
	if (!CheckProfilePath())
	{
		GetProfilePath(path);
		CreateDir(path);
	}
	if (!CheckCurrentUserPath())
	{
		GetCurrentUserPath(path);
		CreateDir(path);
	}
	if (!CheckSaveGameDirectory())
	{
		GetSaveGamePath(path);
		CreateDir(path);
	}
	if (!CheckSaveGamePicturesPath())
	{
		GetSaveGamePicturesPath(path);
		CreateDir(path);
	}
	if (!CheckCurrentGameDirectory())
	{
		GetCurrentGamePath(path);
		CreateDir(path);
	}
	if (!CheckCurrentAutoSavePath())
	{
		GetAutoSavePath(path);
		CreateDir(path);
	}
	return true;
}
