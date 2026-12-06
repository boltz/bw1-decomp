int LHVersion::CopyrightDialogProc(HWND__* hwnd, uint32_t msg, uint32_t wparam, long lparam)
{
	switch (msg)
	{
	case WM_INITDIALOG:
		SetDlgItemText(hwnd, IDC_COPYRIGHT_NAME, LHSPrintf("%s %s.%s", Block->Name, Block->Major, Block->Minor));
		if (!CheckExpiry())
		{
			ShowWindow(GetDlgItem(hwnd, IDC_COPYRIGHT_CANCEL), SW_HIDE);
			ShowWindow(GetDlgItem(hwnd, IDC_PASSWORD), SW_HIDE);
			ShowWindow(GetDlgItem(hwnd, IDC_PASSWORD_PROMPT), SW_HIDE);
			ShowWindow(GetDlgItem(hwnd, IDC_PASSWORD_NAME), SW_HIDE);
			SetDlgItemText(hwnd, IDC_RECIPIENT, "*** VERSION EXPIRED ***");
			return false;
		}

		if (strlen(Block->Password) == 0)
		{
			ShowWindow(GetDlgItem(hwnd, IDC_PASSWORD_PROMPT), SW_HIDE);
			ShowWindow(GetDlgItem(hwnd, IDC_COPYRIGHT_CANCEL), SW_HIDE);
			ShowWindow(GetDlgItem(hwnd, IDC_PASSWORD), SW_HIDE);
			ShowWindow(GetDlgItem(hwnd, IDC_PASSWORD_NAME), SW_HIDE);
		}
		else
		{
			SetDlgItemText(hwnd, IDC_PASSWORD_NAME, LHSPrintf("%s %s.%s", Block->Name, Block->Major, Block->Minor));
		}

		if (strlen(Block->Recipient) != 0)
		{
			if (strlen(Block->Expiry) != 0)
			{
				SetDlgItemText(hwnd, IDC_RECIPIENT, LHSPrintf("%s (expires %s)", Block->Recipient, Block->Expiry));
			}
			else
			{
				SetDlgItemText(hwnd, IDC_RECIPIENT, Block->Recipient);
			}
		}
		return false;

	case WM_COMMAND:
		switch (LOWORD(wparam))
		{
		case IDCANCEL:
			return false;

		case IDC_COPYRIGHT_OK:
			if (strlen(Block->Password) == 0)
			{
				Declined = false;
				EndDialog(hwnd, true);
			}
			else
			{
				char password[LH_VERSION_PASSWORD_INPUT_LENGTH];
				GetDlgItemText(hwnd, IDC_PASSWORD, password, sizeof(password));
				if (strcmp(password, Block->Password))
				{
					MessageBox(hwnd, "Please Re-enter Password", "Password", MB_OK);
					return false;
				}
				Declined = false;
				EndDialog(hwnd, true);
			}
			break;

		case IDC_COPYRIGHT_CANCEL:
			Declined = true;
			EndDialog(hwnd, true);
			break;
		}
		break;
	}
	return false;
}
