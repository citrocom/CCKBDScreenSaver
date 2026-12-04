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
#include "install.h"
#include "log.h"
#include <shellapi.h>
#include <shlobj.h>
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

// ---------------------------------------------------------------------------
// Tooltips: one explanation per control of the settings dialog
// ---------------------------------------------------------------------------
struct TipText {
    int            id;
    const wchar_t* text;
};

const TipText kTips[] = {
    // Pictures
    {IDC_FOLDER, L"Folder that contains your pictures (JPEG and PNG).\n"
                 L"Environment variables such as %USERPROFILE% can be used."},
    {IDC_BROWSE, L"Choose the picture folder."},
    {IDC_SUBFOLDERS, L"Also shows the pictures in all subfolders of the picture folder.\n"
                     L"Hidden and system folders as well as folder links (junctions) are skipped."},
    {IDC_ORDER_SEQ, L"Shows the pictures in alphabetical order, sorted like Explorer (IMG_2 before IMG_10).\n"
                    L"With subfolders, the pictures are shown folder by folder."},
    {IDC_ORDER_RND, L"Picks a random picture each time.\n"
                    L"A picture can come up again soon, but never twice in a row."},
    {IDC_ORDER_SHF, L"Shows every picture once in random order, then starts a new random round."},
    {IDC_SECONDS, L"How long each picture is shown, in seconds (2 to 300).\n"
                  L"The duration of the transition is added."},
    {IDC_SECONDS_SPIN, L"How long each picture is shown, in seconds (2 to 300)."},
    {IDC_FITMODE, L"How the pictures are fitted to the screen:\n"
                  L"- Fill the screen: covers the whole screen, the edges are cropped.\n"
                  L"- Blurred background: the whole picture in front of a blurred copy of itself.\n"
                  L"- Black borders: the whole picture with black bars.\n"
                  L"- Stretch: distorts the picture to the aspect ratio of the screen."},
    {IDC_RESUME, L"Only for the sequential order: the next start continues with the picture after the "
                 L"one shown last, instead of starting again with the first picture."},

    // Motion
    {IDC_ZOOMSPEED, L"How fast the picture zooms in or out.\n"
                    L"Left: barely noticeable, right: clearly visible."},
    {IDC_PANSPEED, L"Maximum speed of the movement across the picture."},
    {IDC_ZOOMDIST, L"Maximum zoom factor (1.08x to 2.25x).\n"
                   L"Higher values bring details closer, but crop more of the picture."},
    {IDC_QUALITY, L"Picture quality versus speed.\n"
                  L"Low: reduced resolution and simple filtering (for slow graphics).\n"
                  L"High: full resolution and high quality filtering."},
    {IDC_PANENTIRE, L"Pictures whose shape differs from the screen (panoramas, portrait pictures) "
                    L"travel from one end to the other, so that the whole picture is seen."},
    {IDC_VBIAS, L"Focuses the motion on the upper third of the picture,\n"
                L"where faces usually are in portraits."},
    {IDC_DETAIL, L"Analyses each picture and zooms towards areas with many details,\n"
                 L"such as faces or people, instead of a random point."},
    {IDC_SMOOTH, L"The motion starts and ends slowly instead of moving at a constant speed.\n"
                 L"The picture then stands still briefly during the transitions."},

    // Transitions
    {IDC_TRANSSPEED, L"Duration of the transition between two pictures (0.4 to 4 seconds)."},
    {IDC_TR_CROSSFADE, L"Crossfade: the new picture slowly fades in over the old one."},
    {IDC_TR_DIPBLACK, L"Dip to black: the old picture fades out to black, then the new one fades in."},
    {IDC_TR_WIPE, L"Soft wipe: a soft edge moves across the screen and reveals the new picture."},
    {IDC_TR_PUSH, L"Push: the new picture pushes the old one off the screen."},
    {IDC_TR_ZOOM, L"Zoom: the old picture flies towards you while the new one settles in."},
    {IDC_TR_BLUR, L"Blur: the old picture dissolves into blur, the new one comes into focus.\n"
                  L"Needs Windows 8 or newer (or Windows 7 with the Platform Update)."},
    {IDC_TR_IRIS, L"Iris: a soft circle opens and reveals the new picture."},
    {IDC_TR_BLINDS, L"Blinds: the new picture appears like opening venetian blinds."},

    // Overlays
    {IDC_OVL_CLOCK, L"Shows the current time."},
    {IDC_OVL_DATE, L"Shows the current date in the long format of your regional settings."},
    {IDC_OVL_FILENAME, L"Shows the file name of the current picture."},
    {IDC_OVL_TAKEN, L"Shows when the photo was taken (EXIF data of the camera, if available)."},
    {IDC_OVL_COUNTER, L"Shows the position of the picture in the picture list, e.g. 17 / 342."},
    {IDC_OVL_POS, L"Screen corner in which the overlays are shown."},
    {IDC_OVL_SIZE, L"Text size of the overlays (relative to the screen height)."},
    {IDC_OVL_PRIMARY, L"Shows the overlays on the primary monitor only.\n"
                      L"Otherwise they are shown on every monitor."},

    // Monitors
    {IDC_MON_SAME, L"All monitors show the same picture at the same time,\n"
                   L"each adapted to its own screen shape."},
    {IDC_MON_DIFF, L"Each monitor shows a different picture."},
    {IDC_MON_SPAN, L"One picture spans all enabled monitors, as if they were one large screen."},
    {IDC_MONLIST, L"Monitors on which the screen saver is shown.\n"
                  L"Unchecked monitors stay black."},
    {IDC_SOFTWARE, L"Draws without the graphics card. Only for troubleshooting,\n"
                   L"e.g. with faulty graphics drivers - much slower."},
    {IDC_LOGFILE, L"Writes a log file for troubleshooting: start, monitors, loaded pictures with loading "
                  L"times, errors, graphics device events, frame rate (once per minute) and threads that hang.\n"
                  L"File: %LOCALAPPDATA%\\CCKBDScreenSaver\\CCKBDScreenSaver.log (max. about 5 MB, then the "
                  L"previous file is kept as .log.old). Leave it off during normal use."},
    {IDC_OPENLOG, L"Opens the folder with the log file in Explorer."},

    // Buttons
    {IDC_DEFAULTS, L"Resets all settings to their default values (the picture folder is kept)."},
    {IDC_TEST, L"Saves the settings and starts the screen saver for a test.\n"
               L"Move the mouse or press a key to end it.\n"
               L"Cancel restores the previous settings afterwards."},
    {IDC_INSTALL, L"Installs the screen saver permanently: copies it to the Windows folder (for all users) "
                  L"or to your user folder (only for you) and sets it as the active screen saver.\n"
                  L"This button is only shown while the screen saver is started from another place, "
                  L"e.g. from the desktop or the download folder."},
    {IDOK, L"Saves the settings and closes the dialog."},
    {IDCANCEL, L"Closes the dialog without saving the changes."},
};

void CreateTooltips(HWND dlg) {
    HWND tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, dlg, nullptr,
                               GetModuleHandleW(nullptr), nullptr);
    if (!tip) return;

    // Line wrapping at about 230 dialog units (scales with the dialog font / DPI).
    RECT r = {0, 0, 230, 0};
    MapDialogRect(dlg, &r);
    SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, r.right);
    SendMessageW(tip, TTM_SETDELAYTIME, TTDT_INITIAL, 500);
    SendMessageW(tip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 30000);

    for (const TipText& t : kTips) {
        HWND ctl = GetDlgItem(dlg, t.id);
        if (!ctl) continue;
        TTTOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = dlg;
        ti.uId = reinterpret_cast<UINT_PTR>(ctl);
        ti.lpszText = const_cast<LPWSTR>(t.text);
        SendMessageW(tip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    }
}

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
    SetCheck(dlg, IDC_SUBFOLDERS, s.includeSubfolders);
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
    SetCheck(dlg, IDC_LOGFILE, s.logFile);
}

void GetControls(HWND dlg, const DialogState& st, Settings& s) {
    wchar_t buf[MAX_PATH * 2] = L"";
    GetDlgItemTextW(dlg, IDC_FOLDER, buf, MAX_PATH * 2);
    s.pictureFolder = buf;
    s.includeSubfolders = GetCheck(dlg, IDC_SUBFOLDERS);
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
    s.logFile = GetCheck(dlg, IDC_LOGFILE);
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

// ---------------------------------------------------------------------------
// Installation (see install.h)
// ---------------------------------------------------------------------------
constexpr int kBtnAllUsers = 101;
constexpr int kBtnCurrentUser = 102;

HRESULT CALLBACK InstallTaskDialogCallback(HWND hwnd, UINT msg, WPARAM, LPARAM, LONG_PTR) {
    if (msg == TDN_CREATED)   // UAC shield on the "all users" choice
        SendMessageW(hwnd, TDM_SET_BUTTON_ELEVATION_REQUIRED_STATE, kBtnAllUsers, TRUE);
    return S_OK;
}

void ShowError(HWND owner, const wchar_t* what, DWORD err) {
    wchar_t* sys = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                   err, 0, reinterpret_cast<LPWSTR>(&sys), 0, nullptr);
    std::wstring text = std::wstring(what) + L"\n\n" + (sys ? sys : L"") + L"(error " + std::to_wstring(err) + L")";
    if (sys) LocalFree(sys);
    MessageBoxW(owner, text.c_str(), L"CCKBDScreenSaver", MB_OK | MB_ICONERROR);
}

// Asks where to install, saves the current settings, copies the file and activates it.
// Returns true if the screen saver was installed (the dialog is then closed).
bool InstallScreenSaver(HWND dlg, DialogState& st) {
    const std::wstring userPath = install::UserInstallPath();
    const std::wstring systemPath = install::SystemInstallPath();
    const std::wstring content =
        L"This screen saver is currently started from:\n" + install::ModulePath() +
        L"\n\nTo use it permanently, it is copied to a fixed place and set as your active screen saver. "
        L"Your settings are saved first.";
    const std::wstring allUsers = L"For all users\nCopies the screen saver to the Windows folder "
                                  L"(%SystemRoot%\\System32). Requires administrator rights.";
    const std::wstring meOnly = L"Only for me\nCopies the screen saver to your user folder "
                                L"(%LOCALAPPDATA%\\Programs\\CCKBDScreenSaver). No administrator rights required.";
    const TASKDIALOG_BUTTON buttons[] = {{kBtnAllUsers, allUsers.c_str()}, {kBtnCurrentUser, meOnly.c_str()}};

    TASKDIALOGCONFIG tdc{};
    tdc.cbSize = sizeof(tdc);
    tdc.hwndParent = dlg;
    tdc.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    tdc.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    tdc.pszWindowTitle = L"Install CCKBDScreenSaver";
    tdc.pszMainInstruction = L"Where should CCKBDScreenSaver be installed?";
    tdc.pszContent = content.c_str();
    tdc.cButtons = 2;
    tdc.pButtons = buttons;
    tdc.nDefaultButton = kBtnAllUsers;
    tdc.pfCallback = InstallTaskDialogCallback;

    int choice = 0;
    if (FAILED(TaskDialogIndirect(&tdc, &choice, nullptr, nullptr))) return false;
    if (choice != kBtnAllUsers && choice != kBtnCurrentUser) return false;

    // Save the settings shown in the dialog (they are stored per user, independent of the file location).
    Settings s = st.original;
    GetControls(dlg, st, s);
    s.Save();
    st.original = s;
    st.tested = false;

    std::wstring target;
    DWORD err;
    if (choice == kBtnAllUsers) {
        target = systemPath;
        err = install::InstallForAllUsersElevated(dlg);
        if (err == ERROR_CANCELLED) return false;   // UAC prompt declined
    } else {
        target = userPath;
        err = install::CopySelfTo(userPath);
    }
    if (err != ERROR_SUCCESS) {
        ShowError(dlg, (L"The screen saver could not be copied to:\n" + target).c_str(), err);
        return false;
    }
    if (!install::ActivateScreenSaver(target)) {
        MessageBoxW(dlg, (L"The screen saver was installed to:\n" + target +
                          L"\n\nPlease select \"CCKBDScreenSaver\" in the Windows screen saver settings.").c_str(),
                    L"CCKBDScreenSaver", MB_OK | MB_ICONINFORMATION);
    }
    return true;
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
            SetDlgItemTextW(dlg, IDC_ABOUT, L"" APP_NAME " " APP_VERSION_SHORT "\n" APP_COPYRIGHT "\n" APP_URL);
            ShowWindow(GetDlgItem(dlg, IDC_INSTALL), install::IsInstalledCopy() ? SW_HIDE : SW_SHOW);
            InitMonitorList(dlg, *st);
            SetControls(dlg, *st, st->original);
            CreateTooltips(dlg);
            return TRUE;
        }
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDC_BROWSE:
                    BrowseForFolder(dlg);
                    return TRUE;
                case IDC_OPENLOG: {
                    const std::wstring folder = applog::Folder();
                    SHCreateDirectoryExW(dlg, folder.c_str(), nullptr);
                    ShellExecuteW(dlg, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return TRUE;
                }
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
                case IDC_INSTALL: {
                    if (InstallScreenSaver(dlg, *st)) EndDialog(dlg, IDOK);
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
