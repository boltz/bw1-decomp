// LHCameraParamsDialog.cpp : implementation file
//

#include "stdafx.h"
#include "LHDialogLib.h"
#include "LHCameraParamsDialog.h"

#include <stddef.h>

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

C_ASSERT(sizeof(bool32_t) == 4);
C_ASSERT(sizeof(CLHCameraParamsDialog) == 0x6c);

C_ASSERT(offsetof(CLHCameraParamsDialog, SavePressed) == 0x60);
C_ASSERT(offsetof(CLHCameraParamsDialog, LoadPressed) == 0x64);
C_ASSERT(offsetof(CLHCameraParamsDialog, ResetPressed) == 0x68);

// CLHCameraParamsDialog dialog

CLHCameraParamsDialog::CLHCameraParamsDialog(CWnd* parent /*=NULL*/) : CDialog(CLHCameraParamsDialog::IDD, parent)
{
	//{{AFX_DATA_INIT(CLHCameraParamsDialog)
	// NOTE: the ClassWizard will add member initialization here
	//}}AFX_DATA_INIT
	SavePressed = false;
	LoadPressed = false;
	ResetPressed = false;
}

void CLHCameraParamsDialog::DoDataExchange(CDataExchange* exchange)
{
	// There is no CDialog::DoDataExchange call.
	//{{AFX_DATA_MAP(CLHCameraParamsDialog)
	// NOTE: the ClassWizard will add DDX and DDV calls here
	//}}AFX_DATA_MAP
}

BEGIN_MESSAGE_MAP(CLHCameraParamsDialog, CDialog)
//{{AFX_MSG_MAP(CLHCameraParamsDialog)
ON_BN_CLICKED(IDC_SAVE, OnSave)
ON_BN_CLICKED(IDC_LOAD, OnLoad)
ON_BN_CLICKED(IDC_RESET, OnReset)
ON_WM_CLOSE()
//}}AFX_MSG_MAP
END_MESSAGE_MAP()

void CLHCameraParamsDialog::InitParam(int index, char* name, int value)
{
	CSliderCtrl* slider;
	CWnd*        label;

	label = GetDlgItem(IDC_PARAM_LABEL_0 + index);
	slider = (CSliderCtrl*)GetDlgItem(IDC_PARAM_SLIDER_0 + index);

	ASSERT(slider);
	ASSERT(label);

	label->SetWindowText(name);
	label->Invalidate();
	slider->SetRange(CAMERA_SLIDER_MINIMUM, CAMERA_SLIDER_MAXIMUM);
	slider->SetPageSize(CAMERA_SLIDER_PAGE_STEP);
	slider->SetLineSize(CAMERA_SLIDER_LINE_STEP);

	RECT rect;
	slider->GetWindowRect(&rect);
	slider->SetWindowPos(NULL, 0, 0, rect.right - rect.left, CAMERA_SLIDER_HEIGHT_PIXELS, CAMERA_SLIDER_POSITION_FLAGS);
	slider->SetPos(value);
}

int CLHCameraParamsDialog::GetValue(int index)
{
	CSliderCtrl* slider;

	slider = (CSliderCtrl*)GetDlgItem(IDC_PARAM_SLIDER_0 + index);

	ASSERT(slider);

	return slider->GetPos();
}

void CLHCameraParamsDialog::OnSave()
{
	SavePressed = true;
}

void CLHCameraParamsDialog::OnLoad()
{
	LoadPressed = true;
}

void CLHCameraParamsDialog::OnReset()
{
	ResetPressed = true;
}

void CLHCameraParamsDialog::OnClose() {}

void CLHCameraParamsDialog::OnOK() {}

void CLHCameraParamsDialog::OnCancel() {}
