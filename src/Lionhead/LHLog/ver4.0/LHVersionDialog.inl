static BOOL CALLBACK VersionDialogCallback(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
	return LHVersion::VersionDialogProc(hwnd, msg, wparam, lparam);
}

static void VersionDialogThread(void* argument)
{
	DialogBoxParam((HINSTANCE)LHLogger::DLLHModule, MAKEINTRESOURCE(IDD_VERSION), NULL, VersionDialogCallback, 0);
	LHVersion::VersionDialogRunning = false;
}

void LHVersion::ShowVersionDialog(bool32_t show_all)
{
	if ((show_all || VersionInfo[LH_VERSION_LIST_CHANGES].Count) && !VersionDialogRunning)
	{
		VersionDialogRunning = true;
		if (show_all)
		{
			CurrentListState = IDC_VERSION_ALL;
			_beginthread(VersionDialogThread, 0, NULL);
		}
		else
		{
			VersionDialogThread(NULL);
		}
	}
}
