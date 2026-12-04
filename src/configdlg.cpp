// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer

#include "configdlg.h"
#include <commctrl.h>
#include <shobjidl.h>
#include <string>
#include <vector>
#include "../res/resource.h"
#include "common.h"
#include "monitors.h"
#include "settings.h"
#include "version.h"

namespace {

struct DialogState {
    Settings                 original;   // values when the dialog was opened (restored on Cancel after "Test")
    bool                     tested = false;
    std::vector<MonitorDesc> monitors;
    HICON                    iconBig = nullptr, iconSmall = nullptr;
};

void SetCheck(HWND dlg, int id, bool on) { CheckDlgButton(dlg, id, on ? BST_CHECKED : BST_UNCHECKED); }
bool GetCheck(HWND dlg, int id) { return IsDlgButtonChecked(dlg, id) == BST_CHECKED; }

void SetTrackbar(HWND dlg, int id, int lo, int hi, int pos) {
    SendDlgItemMessageW(dlg, id, TBM_SETRANGE, TRUE, MAKELPARAM(lo, hi));
    SendDlgItemMessageW(dlg, id, TBM_SETTICFREQ, 1, 0);
    SendDlgItemMessageW(dlg, id, TBM_SETPOS, TRUE, pos);
}
int GetTrackbar(HWND dlg, int id) { return static_cast<int>(SendDlgItemMessageW(dlg, id, TBM_GETPOS, 0, 0)); }

void FillCombo(HWND dlg, int id, std::initializer_list<const wchar_t*> items, int sel) {
    HWND cb = GetDlgItem(dlg, id);
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    for (const wchar_t* s : items) SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s));
    SendMessageW(cb, CB_SETCURSEL, sel, 0);
}
int GetCombo(HWND dlg, int id) {
    const LRESULT r = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
    return r == CB_ERR ? 0 : static_cast<int>(r);
}

void InitMonitorList(HWND dlg, DialogState& st) {
    HWND lv = GetDlgItem(dlg, IDC_MONLIST);
    ListView_SetExtendedListViewStyle(lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
    RECT rc;
    GetClientRect(lv, &rc);
    LVCOLUMNW col{};
    col.mask = LVCF_WIDTH;
    col.cx = rc.right - rc.left - GetSystemMetrics(SM_CXVSCROLL);
    ListView_InsertColumn(lv, 0, &col);

    st.monitors = EnumerateMonitors();
    for (size_t i = 0; i < st.monitors.size(); ++i) {
        const MonitorDesc& m = st.monitors[i];
        wchar_t text[256];
        swprintf(text, 256, L"%u: %ls  %ld x %ld%ls%ls%ls", static_cast<unsigned>(i + 1), m.device.c_str(),
                 m.rect.right - m.rect.left, m.rect.bottom - m.rect.top, m.primary ? L"  (primary)" : L"",
                 m.friendlyName.empty() ? L"" : L"  - ", m.friendlyName.c_str());
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iItem = static_cast<int>(i);
        it.pszText = text;
        ListView_InsertItem(lv, &it);
    }
}

void SetControls(HWND dlg, const DialogState& st, const Settings& s) {
    SetDlgItemTextW(dlg, IDC_FOLDER, s.pictureFolder.c_str());
    CheckRadioButton(dlg, IDC_ORDER_SEQ, IDC_ORDER_SHF, IDC_ORDER_SEQ + static_cast<int>(s.order));
    SendDlgItemMessageW(dlg, IDC_SECONDS_SPIN, UDM_SETRANGE32, 2, 300);
    SendDlgItemMessageW(dlg, IDC_SECONDS_SPIN, UDM_SETPOS32, 0, s.secondsPerImage);
    FillCombo(dlg, IDC_FITMODE,
              {L"Fill the screen (crop the picture)", L"Whole picture, blurred background",
               L"Whole picture, black borders", L"Stretch to the screen (distorts)"},
              static_cast<int>(s.fitMode));
    SetCheck(dlg, IDC_RESUME, s.resumeSequence);

    SetTrackbar(dlg, IDC_ZOOMSPEED, 1, 10, s.zoomSpeed);
    SetTrackbar(dlg, IDC_PANSPEED, 1, 10, s.panSpeed);
    SetTrackbar(dlg, IDC_ZOOMDIST, 1, 10, s.zoomDistance);
    SetTrackbar(dlg, IDC_QUALITY, 0, 2, s.quality);
    SetCheck(dlg, IDC_PANENTIRE, s.alwaysPanEntire);
    SetCheck(dlg, IDC_VBIAS, s.verticalBias);
    SetCheck(dlg, IDC_DETAIL, s.detailFocus);
    SetCheck(dlg, IDC_SMOOTH, s.smoothMotion);

    SetTrackbar(dlg, IDC_TRANSSPEED, 1, 10, s.transitionSpeed);
    for (int i = 0; i < TRANSITION_COUNT; ++i) SetCheck(dlg, IDC_TR_FIRST + i, (s.transitions & (1u << i)) != 0);

    SetCheck(dlg, IDC_OVL_CLOCK, s.showClock);
    SetCheck(dlg, IDC_OVL_DATE, s.showDate);
    SetCheck(dlg, IDC_OVL_FILENAME, s.showFileName);
    SetCheck(dlg, IDC_OVL_TAKEN, s.showDateTaken);
    SetCheck(dlg, IDC_OVL_COUNTER, s.showCounter);
    FillCombo(dlg, IDC_OVL_POS, {L"Bottom right", L"Bottom left", L"Top right", L"Top left"},
              static_cast<int>(s.overlayCorner));
    FillCombo(dlg, IDC_OVL_SIZE, {L"Small", L"Medium", L"Large"}, s.overlaySize);
    SetCheck(dlg, IDC_OVL_PRIMARY, s.overlayPrimaryOnly);

    CheckRadioButton(dlg, IDC_MON_SAME, IDC_MON_SPAN, IDC_MON_SAME + static_cast<int>(s.monitorMode));
    HWND lv = GetDlgItem(dlg, IDC_MONLIST);
    for (size_t i = 0; i < st.monitors.size(); ++i)
        ListView_SetCheckState(lv, static_cast<int>(i), !s.IsMonitorDisabled(st.monitors[i].device));
    SetCheck(dlg, IDC_SOFTWARE, s.forceSoftware);
}

void GetControls(HWND dlg, const DialogState& st, Settings& s) {
    wchar_t buf[MAX_PATH * 2] = L"";
    GetDlgItemTextW(dlg, IDC_FOLDER, buf, MAX_PATH * 2);
    s.pictureFolder = buf;
    if (GetCheck(dlg, IDC_ORDER_SEQ)) s.order = PictureOrder::Sequential;
    else if (GetCheck(dlg, IDC_ORDER_RND)) s.order = PictureOrder::Random;
    else s.order = PictureOrder::Shuffle;
    BOOL ok = FALSE;
    const UINT sec = GetDlgItemInt(dlg, IDC_SECONDS, &ok, FALSE);
    if (ok) s.secondsPerImage = static_cast<int>(sec);
    s.fitMode = static_cast<FitMode>(GetCombo(dlg, IDC_FITMODE));
    s.resumeSequence = GetCheck(dlg, IDC_RESUME);

    s.zoomSpeed = GetTrackbar(dlg, IDC_ZOOMSPEED);
    s.panSpeed = GetTrackbar(dlg, IDC_PANSPEED);
    s.zoomDistance = GetTrackbar(dlg, IDC_ZOOMDIST);
    s.quality = GetTrackbar(dlg, IDC_QUALITY);
    s.alwaysPanEntire = GetCheck(dlg, IDC_PANENTIRE);
    s.verticalBias = GetCheck(dlg, IDC_VBIAS);
    s.detailFocus = GetCheck(dlg, IDC_DETAIL);
    s.smoothMotion = GetCheck(dlg, IDC_SMOOTH);

    s.transitionSpeed = GetTrackbar(dlg, IDC_TRANSSPEED);
    s.transitions = 0;
    for (int i = 0; i < TRANSITION_COUNT; ++i)
        if (GetCheck(dlg, IDC_TR_FIRST + i)) s.transitions |= 1u << i;

    s.showClock = GetCheck(dlg, IDC_OVL_CLOCK);
    s.showDate = GetCheck(dlg, IDC_OVL_DATE);
    s.showFileName = GetCheck(dlg, IDC_OVL_FILENAME);
    s.showDateTaken = GetCheck(dlg, IDC_OVL_TAKEN);
    s.showCounter = GetCheck(dlg, IDC_OVL_COUNTER);
    s.overlayCorner = static_cast<OverlayCorner>(GetCombo(dlg, IDC_OVL_POS));
    s.overlaySize = GetCombo(dlg, IDC_OVL_SIZE);
    s.overlayPrimaryOnly = GetCheck(dlg, IDC_OVL_PRIMARY);

    if (GetCheck(dlg, IDC_MON_DIFF)) s.monitorMode = MonitorMode::Different;
    else if (GetCheck(dlg, IDC_MON_SPAN)) s.monitorMode = MonitorMode::Span;
    else s.monitorMode = MonitorMode::Same;
    s.disabledMonitors.clear();
    HWND lv = GetDlgItem(dlg, IDC_MONLIST);
    for (size_t i = 0; i < st.monitors.size(); ++i) {
        if (!ListView_GetCheckState(lv, static_cast<int>(i))) {
            if (!s.disabledMonitors.empty()) s.disabledMonitors += L';';
            s.disabledMonitors += st.monitors[i].device;
        }
    }
    s.forceSoftware = GetCheck(dlg, IDC_SOFTWARE);
    s.Sanitize();
}

// Modern folder picker (IFileOpenDialog with FOS_PICKFOLDERS).
void BrowseForFolder(HWND dlg) {
    Com<IFileOpenDialog> fd;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFileOpenDialog),
                                reinterpret_cast<void**>(fd.Put()))))
        return;
    DWORD opts = 0;
    fd->GetOptions(&opts);
    fd->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    fd->SetTitle(L"Choose the picture folder");

    wchar_t cur[MAX_PATH * 2] = L"";
    GetDlgItemTextW(dlg, IDC_FOLDER, cur, MAX_PATH * 2);
    if (cur[0]) {
        Com<IShellItem> start;
        if (SUCCEEDED(SHCreateItemFromParsingName(cur, nullptr, __uuidof(IShellItem), reinterpret_cast<void**>(start.Put()))))
            fd->SetFolder(start.Get());
    }
    if (FAILED(fd->Show(dlg))) return;
    Com<IShellItem> item;
    if (FAILED(fd->GetResult(item.Put()))) return;
    PWSTR path = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
        SetDlgItemTextW(dlg, IDC_FOLDER, path);
        CoTaskMemFree(path);
    }
}

void LaunchTest() {
    wchar_t exe[MAX_PATH * 2];
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH * 2)) return;
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" /s";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(exe, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

INT_PTR CALLBACK ConfigDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    DialogState* st = reinterpret_cast<DialogState*>(GetWindowLongPtrW(dlg, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG: {
            st = reinterpret_cast<DialogState*>(lp);
            SetWindowLongPtrW(dlg, DWLP_USER, reinterpret_cast<LONG_PTR>(st));
            HINSTANCE inst = GetModuleHandleW(nullptr);
            st->iconBig = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
            st->iconSmall = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                          GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
            SendMessageW(dlg, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(st->iconBig));
            SendMessageW(dlg, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(st->iconSmall));
            SetDlgItemTextW(dlg, IDC_ABOUT, L"" APP_NAME " " APP_VERSION_SHORT " - " APP_COPYRIGHT "\n" APP_URL);
            InitMonitorList(dlg, *st);
            SetControls(dlg, *st, st->original);
            return TRUE;
        }
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDC_BROWSE:
                    BrowseForFolder(dlg);
                    return TRUE;
                case IDC_DEFAULTS: {
                    Settings d = Settings::Defaults();
                    wchar_t buf[MAX_PATH * 2] = L"";
                    GetDlgItemTextW(dlg, IDC_FOLDER, buf, MAX_PATH * 2);
                    if (buf[0]) d.pictureFolder = buf;   // keep the chosen folder
                    SetControls(dlg, *st, d);
                    return TRUE;
                }
                case IDC_TEST: {
                    Settings s = st->original;
                    GetControls(dlg, *st, s);
                    s.Save();
                    st->tested = true;
                    LaunchTest();
                    return TRUE;
                }
                case IDOK: {
                    Settings s = st->original;
                    GetControls(dlg, *st, s);
                    s.Save();
                    EndDialog(dlg, IDOK);
                    return TRUE;
                }
                case IDCANCEL:
                    if (st->tested) st->original.Save();   // undo settings written by "Test"
                    EndDialog(dlg, IDCANCEL);
                    return TRUE;
            }
            break;
        case WM_DESTROY:
            if (st) {
                if (st->iconBig) DestroyIcon(st->iconBig);
                if (st->iconSmall) DestroyIcon(st->iconSmall);
            }
            break;
    }
    return FALSE;
}

}  // namespace

INT_PTR ShowConfigDialog(HINSTANCE instance, HWND parent) {
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_BAR_CLASSES | ICC_UPDOWN_CLASS | ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    DialogState st;
    st.original.Load();
    return DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_CONFIG), parent, ConfigDlgProc, reinterpret_cast<LPARAM>(&st));
}
