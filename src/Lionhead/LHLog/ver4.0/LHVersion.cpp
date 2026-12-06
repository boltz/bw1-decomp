#include <windows.h>
#include <ctype.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "LHVersion.h"
#include "LHLogMacros.h"
#include "LHRegistry.h"
#include "LHTemplate.h"

#define IDD_VERSION          103
#define IDD_COPYRIGHT        104
#define IDC_RESTORE          1016
#define IDC_VERSION_LIST     1027
#define IDC_VERSION_CHANGES  1029
#define IDC_VERSION_ALL      1031
#define IDC_PASSWORD         1033
#define IDC_RECIPIENT        1035
#define IDC_PASSWORD_PROMPT  1036
#define IDC_COPYRIGHT_OK     1037
#define IDC_COPYRIGHT_CANCEL 1038
#define IDC_VERSION_OK       1039
#define IDC_COPYRIGHT_NAME   1039
#define IDC_PASSWORD_NAME    1041

enum LH_VERSION_LIST
{
	LH_VERSION_LIST_CHANGES = 0,
	LH_VERSION_LIST_ALL = 1,
	LH_VERSION_LIST_COUNT = 2,
};

#define LH_VERSION_CRYPT_SEED              0x913
#define LH_VERSION_INVALID_CHECKSUM        (-1)
#define LH_VERSION_REGISTRY_NAME_LENGTH    128
#define LH_VERSION_REGISTRY_DATA_LENGTH    100
#define LH_VERSION_PASSWORD_INPUT_LENGTH   128
#define LH_VERSION_MAJOR_MINOR_TEXT_LENGTH 12
#define LH_VERSION_EXPIRY_FIELDS           3
#define LH_VERSION_EXPIRY_CENTURY_PIVOT    45
#define LH_VERSION_EXPIRY_TWO_DIGIT_LIMIT  100
#define LH_VERSION_EXPIRY_YEAR_1900        1900
#define LH_VERSION_EXPIRY_YEAR_2000        2000
#define LH_VERSION_MAJOR_SHIFT             16

#define LH_VERSION_ENCRYPTED_TAG    "31415927"
#define LH_VERSION_AUTHOR_KEYWORD   "$Author: "
#define LH_VERSION_REVISION_KEYWORD "$Revision: "
#define LH_VERSION_DATE_KEYWORD     "$Date: "
#define LH_VERSION_KEYWORD_END      '$'

#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
int                       LHVersion::VersionDialogRunning = false;
unsigned long             LHVersion::CurrentListState = 0;
LHLinkedList<LHVersion*>* LHVersion::VersionInfo = NULL;
#endif
unsigned long LHVersion::ModuleChecksum = 0;
char*         LHVersion::ModuleChecksumString = NULL;

LH_VERSION_INFO("LHLog", "4", "$Revision: 9 $", "$Author: Ddeptford $", "$Date: 1/16/01 7:39p $", "9/1/99",
                "defaults to HK_LOCAL_MACHINE on registry changes");

#if !defined(VERSION_BW1W120) && !defined(VERSION_BW1W130)
LHLinkedList<LHVersion*>* LHVersion::VersionInfo;
unsigned long             LHVersion::CurrentListState;
int                       LHVersion::VersionDialogRunning;
#endif

static char* RegistryPath = "Software\\Lionhead Studios Ltd\\Black & White\\LHVersion";
static char* LHLogLibraryName = NULL;
#if !defined(VERSION_BW1W120) && !defined(VERSION_BW1W130)
static LHErrorCode* LHLogErrorCodes = NULL;
#endif

#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
// BW1W120 10006300 BW1M119 011707b0 (LHCombined Release)
static bool32_t CheckForSameVersion(LHVersionBlock* block, LHVersionBlock* registry_block);
#else
// BW1W120 10006300 BW1M119 011707b0 (LHCombined Release)
static bool32_t CheckForSameVersion(LHVersionBlock* registry_block, LHVersionBlock* block);
#endif
// BW1W120 100081b0 BW1M119 null
static BOOL CALLBACK CopyrightDialogCallback(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
// BW1W120 10008c50 BW1M119 null
static BOOL CALLBACK VersionDialogCallback(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
// BW1W120 10008c70 BW1M119 null
static void VersionDialogThread(void* argument);

#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
static bool32_t CheckForSameVersion(LHVersionBlock* block, LHVersionBlock* registry_block)
#else
static bool32_t CheckForSameVersion(LHVersionBlock* registry_block, LHVersionBlock* block)
#endif
{
	char    name[LH_VERSION_REGISTRY_NAME_LENGTH];
	uint8_t data[LH_VERSION_REGISTRY_DATA_LENGTH];
	DWORD   nameSize;
	DWORD   dataSize;
	DWORD   type;

	HKEY  key = OpenRegistryKey(LHSPrintf("%s\\%s", RegistryPath, block->Name));
	DWORD index = 0;
	if (key == NULL)
	{
		return false;
	}

	memcpy(registry_block, block, sizeof(LHVersionBlock));
	registry_block->Comments[0] = '\0';
	registry_block->Date[0] = '\0';
	registry_block->Author[0] = '\0';
	registry_block->Minor[0] = '\0';
	registry_block->Major[0] = '\0';

	nameSize = sizeof(name);
	dataSize = sizeof(data);
	while (RegEnumValue(key, index, name, &nameSize, NULL, &type, data, &dataSize) == ERROR_SUCCESS)
	{
		if (type == REG_SZ)
		{
			if (!_stricmp(name, "MajorVersionNumber") && data[0])
			{
				strcpy(registry_block->Major, (char*)data);
			}
			if (!_stricmp(name, "MinorVersionNumber") && data[0])
			{
				strcpy(registry_block->Minor, (char*)data);
			}
			if (!_stricmp(name, "Author") && data[0])
			{
				strcpy(registry_block->Author, (char*)data);
			}
			if (!_stricmp(name, "Date") && data[0])
			{
				strcpy(registry_block->Date, (char*)data);
			}
			if (!_stricmp(name, "Comments") && data[0])
			{
				strcpy(registry_block->Comments, (char*)data);
			}
		}
		index++;
		nameSize = sizeof(name);
		dataSize = sizeof(data);
	}

	return atol(registry_block->Major) == atol(block->Major) && atol(registry_block->Minor) == atol(block->Minor);
}

bool32_t LHVersion::CheckForNewerVersion(LHVersionBlock* registry_block)
{
	char    name[LH_VERSION_REGISTRY_NAME_LENGTH];
	uint8_t data[LH_VERSION_REGISTRY_DATA_LENGTH];
	DWORD   nameSize;
	DWORD   dataSize;
	DWORD   type;

	HKEY  key = OpenRegistryKey(LHSPrintf("%s\\%s", RegistryPath, Block->Name));
	DWORD index = 0;
	if (key == NULL)
	{
		return true;
	}

	memcpy(registry_block, Block, sizeof(LHVersionBlock));
	registry_block->Comments[0] = '\0';
	registry_block->Date[0] = '\0';
	registry_block->Author[0] = '\0';
	registry_block->Minor[0] = '\0';
	registry_block->Major[0] = '\0';

	nameSize = sizeof(name);
	dataSize = sizeof(data);
	while (RegEnumValue(key, index, name, &nameSize, NULL, &type, data, &dataSize) == ERROR_SUCCESS)
	{
		if (type == REG_SZ)
		{
			if (!_stricmp(name, "MajorVersionNumber") && data[0])
			{
				strcpy(registry_block->Major, (char*)data);
			}
			if (!_stricmp(name, "MinorVersionNumber") && data[0])
			{
				strcpy(registry_block->Minor, (char*)data);
			}
			if (!_stricmp(name, "Author") && data[0])
			{
				strcpy(registry_block->Author, (char*)data);
			}
			if (!_stricmp(name, "Date") && data[0])
			{
				strcpy(registry_block->Date, (char*)data);
			}
			if (!_stricmp(name, "Comments") && data[0])
			{
				strcpy(registry_block->Comments, (char*)data);
			}
		}
		index++;
		nameSize = sizeof(name);
		dataSize = sizeof(data);
	}

	return atol(registry_block->Major) == atol(Block->Major) ? atol(registry_block->Minor) < atol(Block->Minor)
	                                                         : atol(registry_block->Major) < atol(Block->Major);
}

LH_RETURN LHVersion::UpdateRegistry(LHVersionBlock* block)
{
	HKEY key = OpenRegistryKey(LHSPrintf("%s\\%s", RegistryPath, Block->Name));
	if (key == NULL)
	{
		key = CreateRegistryKey(LHSPrintf("%s\\%s", RegistryPath, Block->Name));
		if (key == NULL)
		{
			return LH_FAIL;
		}
	}

	if (RegSetValueEx(key, "MajorVersionNumber", 0, REG_SZ, (BYTE*)Block->Major, strlen(Block->Major)) != ERROR_SUCCESS)
		LH_LOG_WIN32_ERROR(154);
	if (RegSetValueEx(key, "MinorVersionNumber", 0, REG_SZ, (BYTE*)Block->Minor, strlen(Block->Minor)) != ERROR_SUCCESS)
		LH_LOG_WIN32_ERROR(155);
	if (RegSetValueEx(key, "Author", 0, REG_SZ, (BYTE*)Block->Author, strlen(Block->Author)) != ERROR_SUCCESS)
		LH_LOG_WIN32_ERROR(156);
	if (RegSetValueEx(key, "Date", 0, REG_SZ, (BYTE*)Block->Date, strlen(Block->Date)) != ERROR_SUCCESS)
		LH_LOG_WIN32_ERROR(157);
	if (RegSetValueEx(key, "Comments", 0, REG_SZ, (BYTE*)Block->Comments, strlen(Block->Comments)) != ERROR_SUCCESS)
		LH_LOG_WIN32_ERROR(158);
	if (RegSetValueEx(key, "MajorVersionNumber", 0, REG_SZ, (BYTE*)Block->Major, strlen(Block->Major)) != ERROR_SUCCESS)
		LH_LOG_WIN32_ERROR(159);

	RegCloseKey(key);
	return LH_OK;
}

#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
#include "LHVersionBlock.inl"
#endif

LH_RETURN LHVersion::ProcessFields()
{
	char* text = Block->Author;
	char* keyword = LH_VERSION_AUTHOR_KEYWORD;
	if (strstr(text, keyword))
	{
		for (; text[strlen(keyword)]; text++)
		{
			*text = text[strlen(keyword)];
		}
		for (text--; isspace(*text) || *text == LH_VERSION_KEYWORD_END; text--)
		{
			*text = '\0';
		}
	}

	text = Block->Minor;
	keyword = LH_VERSION_REVISION_KEYWORD;
	if (strstr(text, keyword))
	{
		for (; text[strlen(keyword)]; text++)
		{
			*text = text[strlen(keyword)];
		}
		for (text--; isspace(*text) || *text == LH_VERSION_KEYWORD_END; text--)
		{
			*text = '\0';
		}
	}

	text = Block->Date;
	keyword = LH_VERSION_DATE_KEYWORD;
	if (strstr(text, keyword))
	{
		for (; text[strlen(keyword)]; text++)
		{
			*text = text[strlen(keyword)];
		}
		for (text--; isspace(*text) || *text == LH_VERSION_KEYWORD_END; text--)
		{
			*text = '\0';
		}
	}

	char terminator;
	if (sscanf(Block->Major, "%u%c", &MajorVersion, &terminator) != 1)
	{
		LH_ASSERT_FAIL(194, "Tim: Major version number is not a valid integer");
		return LH_FAIL;
	}
	if (sscanf(Block->Minor, "%u%c", &MinorVersion, &terminator) != 1)
	{
		LH_ASSERT_FAIL(199, "Tim: Minor version number is not a valid integer");
		return LH_FAIL;
	}
	return LH_OK;
}

#if !defined(VERSION_BW1W120) && !defined(VERSION_BW1W130)
#include "LHVersionRegistration.inl"
#endif

bool32_t LHVersion::CheckExpiry()
{
	int day;
	int month;
	int year;
	if (sscanf(Block->Expiry, "%d/%d/%d", &day, &month, &year) != LH_VERSION_EXPIRY_FIELDS)
	{
		LH_ASSERT_FAIL(305, "Tim: Invalid expiry date specified use dd/mm/yy");
	}

	if (year < LH_VERSION_EXPIRY_CENTURY_PIVOT)
	{
		year += LH_VERSION_EXPIRY_YEAR_2000;
	}
	else if (year < LH_VERSION_EXPIRY_TWO_DIGIT_LIMIT)
	{
		year += LH_VERSION_EXPIRY_YEAR_1900;
	}

	SYSTEMTIME time;
	GetSystemTime(&time);
	if (time.wYear == year)
	{
		if (time.wMonth == month)
		{
			if (time.wDay > day)
			{
				return false;
			}
		}
		else if (time.wMonth > month)
		{
			return false;
		}
	}
	else if (time.wYear > year)
	{
		return false;
	}
	return true;
}

#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
#include "LHVersionChecksumString.inl"
#include "LHVersionCopyrightDialog.inl"
#include "LHVersionValidation.inl"

template <> inline LHLinkedNode<LHVersion*>* LHFastPointer<LHLinkedNode<LHVersion*> >::Get() const
{
	return Pointer;
}

template <> inline void LHFastPointer<LHLinkedNode<LHVersion*> >::Set(LHLinkedNode<LHVersion*>* pointer)
{
	Pointer = pointer;
}

template <> inline LHLinkedNode<LHVersion*>::LHLinkedNode(LHVersion* data, LHLinkedNode<LHVersion*>* next)
{
	Data = data;
	Next.Set(next);
}

#include "LHVersionList.inl"
#endif

void LHVersion::SetModuleChecksumError()
{
	LH_LOG_ERROR(334, LH_LOG_CODE_ERROR, "Could not compute module checksum");
	SetModuleChecksumString("Could not compute module checksum");
	ModuleChecksum = LH_VERSION_INVALID_CHECKSUM;
}

#if !defined(VERSION_BW1W120) && !defined(VERSION_BW1W130)
#include "LHVersionChecksumString.inl"
#endif

void LHVersion::ComputeModuleChecksum()
{
	char filename[MAX_PATH];
	if (!GetModuleFileName(NULL, filename, MAX_PATH))
	{
		SetModuleChecksumError();
		LH_LOG_WIN32_ERROR(367);
		return;
	}

	HANDLE file = CreateFile(filename, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE)
	{
		LH_LOG_WIN32_ERROR(373);
		SetModuleChecksumError();
		return;
	}

	BY_HANDLE_FILE_INFORMATION information;
	if (!GetFileInformationByHandle(file, &information))
	{
		SetModuleChecksumError();
		return;
	}

	DWORD    size = GetFileSize(file, NULL);
	uint8_t* buffer = (uint8_t*)malloc(size);
	DWORD    bytesRead;
	if (!ReadFile(file, buffer, size, &bytesRead, NULL) || bytesRead != size)
	{
		SetModuleChecksumError();
		free(buffer);
		CloseHandle(file);
		return;
	}

	ModuleChecksum = 0;
	for (DWORD i = 0; i < size; i++)
	{
		ModuleChecksum += buffer[i];
	}
	free(buffer);

	FILETIME   localTime;
	SYSTEMTIME systemTime;
	if (!FileTimeToLocalFileTime(&information.ftLastWriteTime, &localTime) ||
	    !FileTimeToSystemTime(&localTime, &systemTime))
	{
		LH_LOG_WIN32_ERROR(402);
		SetModuleChecksumError();
		return;
	}

	SetModuleChecksumString(LHSPrintf("Module:%s Length:%d Date:%d/%d/%d %d:%d:%d Checksum:%08X",
	                                  LHLogger::GetFileName(filename), size, systemTime.wDay, systemTime.wMonth,
	                                  systemTime.wYear, systemTime.wHour, systemTime.wMinute, systemTime.wSecond,
	                                  ModuleChecksum));

	if (!CloseHandle(file))
	{
		LH_LOG_WIN32_ERROR(421);
	}
}

static BOOL CALLBACK CopyrightDialogCallback(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
	static LHVersion* version = NULL;
#else
	static LHVersion* version;
#endif
	if (version == NULL)
	{
		version = (LHVersion*)lparam;
	}
	return version->CopyrightDialogProc(hwnd, msg, wparam, lparam);
}

void LHVersion::ShowCopyrightDialog()
{
	if (DialogBoxParam((HINSTANCE)LHLogger::DLLHModule, MAKEINTRESOURCE(IDD_COPYRIGHT), NULL, CopyrightDialogCallback,
	                   (LPARAM)this) == -1)
	{
		LH_LOG_WIN32_ERROR(437);
	}
}

#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
#include "LHVersionListLookup.inl"
#else
#include "LHVersionCopyrightDialog.inl"
#include "LHVersionBlock.inl"
#endif

LHVersion::~LHVersion()
{
	if (VersionInfo)
	{
		for (uint16_t i = 0; i < LH_VERSION_LIST_COUNT; i++)
		{
			VersionInfo[i].RemoveAll();
		}
		delete[] VersionInfo;
		VersionInfo = NULL;
	}

	if (ModuleChecksumString)
	{
		free(ModuleChecksumString);
		ModuleChecksumString = NULL;
	}
}

LHVersion* LHVersion::FindKey(char* name)
{
	for (LHLinkedNode<LHVersion*>* node = VersionInfo[LH_VERSION_LIST_ALL].GetStart(); node; node = node->Next.Get())
	{
		LHVersion* version = node->Data;
		if (!_stricmp(version->Block->Name, name))
		{
			return version;
		}
	}
	return NULL;
}

#if !defined(VERSION_BW1W120) && !defined(VERSION_BW1W130)
#include "LHVersionDialog.inl"
#endif

void LHVersion::RepopulateList(HWND__* hwnd, unsigned long state)
{
	LHSPrintf                 text;
	LHLinkedNode<LHVersion*>* node;
	if (state == IDC_VERSION_CHANGES)
	{
		node = VersionInfo[LH_VERSION_LIST_CHANGES].GetStart();
	}
	else
	{
		node = VersionInfo[LH_VERSION_LIST_ALL].GetStart();
	}

	SendDlgItemMessage(hwnd, IDC_VERSION_LIST, LB_RESETCONTENT, 0, 0);
	for (; node; node = node->Next.Get())
	{
		LHVersion* version = node->Data;
		text.SetString("%s (", version->Block->Name);
		if (state == IDC_VERSION_CHANGES && version->RegistryBlock.Major[0])
		{
			text.AppendString("%s.%s->", version->RegistryBlock.Major, version->RegistryBlock.Minor);
		}
		text.AppendString("%s.%s-%s)", version->Block->Major, version->Block->Minor, version->Block->Build);
		SendDlgItemMessage(hwnd, IDC_VERSION_LIST, LB_ADDSTRING, 0, (LPARAM)text);
	}
}

int LHVersion::VersionDialogProc(HWND__* hwnd, uint32_t msg, uint32_t wparam, long lparam)
{
	LHSPrintf text;
	switch (msg)
	{
	case WM_INITDIALOG:
		if (CurrentListState == IDC_VERSION_CHANGES)
		{
			SetWindowText(hwnd, "New Version Information");
			CheckDlgButton(hwnd, IDC_VERSION_CHANGES, BST_CHECKED);
			CheckDlgButton(hwnd, IDC_VERSION_ALL, BST_UNCHECKED);
		}
		else
		{
			SetWindowText(hwnd, "Current Version Information");
			CheckDlgButton(hwnd, IDC_VERSION_CHANGES, BST_UNCHECKED);
			CheckDlgButton(hwnd, IDC_VERSION_ALL, BST_CHECKED);
		}
		RepopulateList(hwnd, CurrentListState);
		break;

	case WM_COMMAND:
		switch (LOWORD(wparam))
		{
		case IDC_VERSION_CHANGES:
			SetWindowText(hwnd, "New Version Information");
			CurrentListState = IDC_VERSION_CHANGES;
			RepopulateList(hwnd, IDC_VERSION_CHANGES);
			break;

		case IDC_VERSION_ALL:
			SetWindowText(hwnd, "Current Version Information");
			CurrentListState = IDC_VERSION_ALL;
			RepopulateList(hwnd, IDC_VERSION_ALL);
			break;

		case IDCANCEL:
		case IDC_RESTORE:
		case IDC_VERSION_OK:
			EndDialog(hwnd, true);
			break;

		case IDC_VERSION_LIST:
			if (HIWORD(wparam) == LBN_DBLCLK)
			{
				short index = (short)SendMessage((HWND)lparam, LB_GETCURSEL, 0, 0);
				if (index != LB_ERR)
				{
					LHVersion* version = VersionInfo[CurrentListState == IDC_VERSION_CHANGES ? LH_VERSION_LIST_CHANGES
					                                                                         : LH_VERSION_LIST_ALL]
					                         .GetAtPosition(index);
					if (CurrentListState == IDC_VERSION_CHANGES && version->RegistryBlock.Major[0])
					{
						text.AppendString("---OLD VERSION %s.%s---\nAuthor:%s\nDate:%s\nComments:%s\n\n",
						                  version->RegistryBlock.Major, version->RegistryBlock.Minor,
						                  version->RegistryBlock.Author, version->RegistryBlock.Date,
						                  version->RegistryBlock.Comments);
					}
					text.AppendString("---CURRENT VERSION %s.%s---\nAuthor:%s\nDate:%s\nComments:%s\n\n",
					                  version->Block->Major, version->Block->Minor, version->Block->Author,
					                  version->Block->Date, version->Block->Comments);
					MessageBox(hwnd, text, LHSPrintf("%s version information", version->Block->Name), MB_OK);
				}
			}
			break;
		}
		break;
	}
	return false;
}

LH_RETURN LHVersion::GetMajorMinor(char* module, unsigned long* major, unsigned long* minor)
{
	LHVersion* version = FindKey(module);
	if (version == NULL)
	{
		return LH_FAIL;
	}
	*major = version->MajorVersion;
	*minor = version->MinorVersion;
	return LH_OK;
}

LH_RETURN LHVersion::GetMajorMinorText(char* module, char** text)
{
	static char majorMinorText[LH_VERSION_MAJOR_MINOR_TEXT_LENGTH];

#if defined(VERSION_BW1W100)
	char key[] = "Xbed6d040xTbl_\xfd=\\d\xad\xc8\xbb\xeePL\xda\xd9\x9f\xa7~(Ff9>Z/Ptw]l{$S2ze39+bg^#t,*j6uKBMx";
#else
	char key[] = "Xbed6d040xTbW&N4xxls%1m9c$Rr~(Ff9>Z/Ptw]l{$S2ze39+bg^#t,*j6uKBMx";
#endif
	for (uint32_t i = 0; i < strlen(key); i++)
	{
		key[i]++;
	}

	unsigned long major;
	unsigned long minor;
	if (GetMajorMinor(module, &major, &minor) != LH_OK)
	{
		return LH_FAIL;
	}
	sprintf(majorMinorText, "%d.%d", major, minor);
	*text = majorMinorText;
	return LH_OK;
}

LH_RETURN LHVersion::GetMajorMinorULONG(char* module, unsigned long* version)
{
	unsigned long major;
	unsigned long minor;
	if (GetMajorMinor(module, &major, &minor) != LH_OK)
	{
		return LH_FAIL;
	}
	*version = (major << LH_VERSION_MAJOR_SHIFT) + minor;
	return LH_OK;
}

#if defined(VERSION_BW1W120) || defined(VERSION_BW1W130)
#include "LHVersionRegistration.inl"
#include "LHVersionDialog.inl"
#endif
