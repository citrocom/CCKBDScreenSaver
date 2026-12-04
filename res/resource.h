// SPDX-License-Identifier: GPL-3.0-or-later
// CCKBDScreenSaver - Ken Burns slideshow screen saver
// Copyright (c) 2026 Markus Debus, CITRO Computer
//
// Resource identifiers (shared by the resource script and the code).

#pragma once

// String ID 1 is the screen saver name shown by Windows in the screen saver settings.
#define IDS_DESCRIPTION      1

#define IDI_APP              101
#define IDD_CONFIG           200

// Pictures
#define IDC_FOLDER           1001
#define IDC_BROWSE           1002
#define IDC_ORDER_SEQ        1003
#define IDC_ORDER_RND        1004
#define IDC_ORDER_SHF        1005
#define IDC_SECONDS          1006
#define IDC_SECONDS_SPIN     1007
#define IDC_FITMODE          1008
#define IDC_RESUME           1009
#define IDC_SUBFOLDERS       1018

// Motion
#define IDC_ZOOMSPEED        1010
#define IDC_PANSPEED         1011
#define IDC_ZOOMDIST         1012
#define IDC_QUALITY          1013
#define IDC_PANENTIRE        1014
#define IDC_VBIAS            1015
#define IDC_DETAIL           1016
#define IDC_SMOOTH           1017

// Transitions (IDC_TR_FIRST + transition index, order = TransitionFlag bits)
#define IDC_TRANSSPEED       1020
#define IDC_TR_FIRST         1030
#define IDC_TR_CROSSFADE     1030
#define IDC_TR_DIPBLACK      1031
#define IDC_TR_WIPE          1032
#define IDC_TR_PUSH          1033
#define IDC_TR_ZOOM          1034
#define IDC_TR_BLUR          1035
#define IDC_TR_IRIS          1036
#define IDC_TR_BLINDS        1037

// Overlays
#define IDC_OVL_CLOCK        1040
#define IDC_OVL_DATE         1041
#define IDC_OVL_FILENAME     1042
#define IDC_OVL_TAKEN        1043
#define IDC_OVL_COUNTER      1044
#define IDC_OVL_POS          1045
#define IDC_OVL_SIZE         1046
#define IDC_OVL_PRIMARY      1047

// Monitors
#define IDC_MON_SAME         1050
#define IDC_MON_DIFF         1051
#define IDC_MON_SPAN         1052
#define IDC_MONLIST          1053
#define IDC_SOFTWARE         1054
#define IDC_LOGFILE          1055
#define IDC_OPENLOG          1056

// Buttons / info
#define IDC_ABOUT            1060
#define IDC_DEFAULTS         1061
#define IDC_TEST             1062
#define IDC_INSTALL          1063
