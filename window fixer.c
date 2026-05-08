/*
 * Simple program that remembers window positions and restores them when the display resolution changes.
 * To compile:
 *  > rc app.rc
 *  > cl "window fixer.c" app.res /link user32.lib shell32.lib wtsapi32.lib psapi.lib /SUBSYSTEM:WINDOWS
 */

#include <windows.h>
#include <wtsapi32.h>
#include <stdio.h>
#include "resource.h"


#define WM_USER_TRAY (WM_USER + 1)
#define RESTORE_TIMER_ID 1
#define RESTORE_DELAY_MS 500

typedef struct {
	HWND hWnd;
	DWORD processId;
	char className[256];
	RECT rect;
	// TODO: Maybe WINDOWPLACEMENT placement;
} WindowInfo;

typedef struct {
	const char *processName;
	const char *className;
	RECT rect;
} WindowMap;

HINSTANCE hInst;
NOTIFYICONDATA nid;
WindowInfo *windows = NULL;
int windowCount = 0;
int windowCapacity = 2048;

// Note: These numbers represent pixels at 100% scale factor.
// Since this app is not DPI aware, it does everything at 100% and the OS scales when calling the API functions.
WindowMap knownWindows[] = {
	// Process name,         Window class,          left, top, right, bottom
	{ "notepad++.exe",      "Notepad++",           { 570, 110, 2020, 1320 } },
	{ "regedit.exe",        "RegEdit_RegEdit",     { 412,  60, 1990, 1340 } },
	{ "SystemInformer.exe", "MainWindowClassName", { 995, 370, 1565, 1070 } },
//	{ "idea64.exe",         "SunAwtFrame",         { 180,   0, 2700, 1410 } },  Class name is too generic, also matches start window
	{ "vmware.exe",         "VMUIFrame",           { 280,   0, 2280, 1400 } },
	{ "mspaint.exe",        "MSPaintApp",          { 270,  12, 2086, 1400 } },
	{ "BCompare.exe",       "TViewForm",           { 200,   0, 2360, 1400 } }
};
const int knownWindowCount = sizeof(knownWindows) / sizeof(knownWindows[0]);


void LogMessage(const char *message, ...) {
	char buffer[512];
	va_list args;
	va_start(args, message);
	vsnprintf(buffer, sizeof(buffer), message, args);
	va_end(args);

	char finalMessage[512];
	snprintf(finalMessage, sizeof(finalMessage), "Window Fixer - %s", buffer);
	printf("%s\n", finalMessage);
	OutputDebugStringA(finalMessage);
}


BOOL GetProcessName(HWND hWnd, char *outName, DWORD size) {
	DWORD pid;
	GetWindowThreadProcessId(hWnd, &pid);
	HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
	if (!hProcess) {
		return FALSE;
	}
	BOOL result = FALSE;
	if (GetModuleBaseNameA(hProcess, NULL, outName, size)) {
		result = TRUE;
	}
	CloseHandle(hProcess);
	return result;
}


/* Returns true if the given window should have it's position/size saved, false if not */
BOOL Filter(HWND hWnd) {
	RECT rect = { 0 };
	GetWindowRect(hWnd, &rect);
	int width = rect.right - rect.left;
	int height = rect.bottom - rect.top;
	
	// Exclude very small windows (they are probably meant to be hidden)
	if (width <= 1 || height <= 1) {
		return FALSE;
	}
	
	// Otherwise include
	return TRUE;
}


BOOL CALLBACK SaveWindowPos(HWND hWnd, LPARAM lParam) {
	if (Filter(hWnd)) {
		if (windowCount >= windowCapacity) {
			windowCapacity = windowCapacity * 2;
			LogMessage("Increasing array capacity to %d", windowCapacity);
			windows = (WindowInfo *)realloc(windows, windowCapacity * sizeof(WindowInfo));
		}
		if (!windows) {
			return FALSE;
		}
		RECT rect = { 0 };
		GetWindowRect(hWnd, &rect);
		HWND parent = GetParent(hWnd);
		if (parent) {
			MapWindowPoints(NULL, parent, (POINT *)&rect, 2);
		}
		windows[windowCount].hWnd = hWnd;
		windows[windowCount].rect = rect;
		GetWindowThreadProcessId(hWnd, &windows[windowCount].processId);
		GetClassName(hWnd, windows[windowCount].className, sizeof(windows[windowCount].className));
		windowCount++;
		
		/* TODO: Either store this, or just store placement.showCmd and placement.rcNormalPosition
		if (GetWindowPlacement(hWnd, &windows[windowCount].placement)) {
			windowCount++;
		}
		else {
			DWORD error = GetLastError();
			LogMessage("Unable to get window placement for %08x. Error code = %d", hWnd, error);
		}*/
	}
	return TRUE;
}


void SaveAllWindows() {
	windowCount = 0;
	EnumWindows(SaveWindowPos, 0);
	LogMessage("Saved window positions");
}


void RestoreAllWindows() {
	BOOL anyChanged = FALSE;
	for (int i = 0; i < windowCount; i++) {
		DWORD currentProcessId;
		GetWindowThreadProcessId(windows[i].hWnd, &currentProcessId);
		
		char currentClassName[256];
		GetClassName(windows[i].hWnd, currentClassName, sizeof(currentClassName));
		
		if (currentProcessId == windows[i].processId && strcmp(currentClassName, windows[i].className) == 0) {
			if (RestoreWindow(windows[i].hWnd, &windows[i].rect)) {
				anyChanged = TRUE;
			}
			/* TODO: This causes all hidden windows to appear. Need to figure out if it's actually getting stored correctly
			  or if placement.showCmd is wrong or something. MSDN says that window placement coordinates are not the same as
			  what SetWindowPos expect (workspace vs screen).
			if (SetWindowPlacement(windows[i].hWnd, &windows[i].placement)) {
				anyChanged = TRUE;
			}
			else {
				DWORD error = GetLastError();
				LogMessage("Unable to set window placement for %08x. Error code = %d", windows[i].hWnd, error);
			}*/
		}
	}
	LogMessage(anyChanged ? "Restored window positions" : "No windows needed to be restored");
}


BOOL RestoreWindow(HWND hWnd, RECT *rect) {
	RECT currentRect = { 0 };
	GetWindowRect(hWnd, &currentRect);
	HWND parent = GetParent(hWnd);
	if (parent) {
		MapWindowPoints(NULL, parent, (POINT *)&currentRect, 2);
	}

	if (currentRect.left == rect->left && currentRect.top == rect->top &&
	    currentRect.right == rect->right && currentRect.bottom == rect->bottom) {
		return FALSE;  // No change necessary
	}

	BOOL result = SetWindowPos(
		hWnd, NULL,
		rect->left, rect->top,
		rect->right - rect->left, rect->bottom - rect->top,
		SWP_ASYNCWINDOWPOS | SWP_NOACTIVATE | SWP_NOZORDER
	);
	if (!result) {
		DWORD error = GetLastError();
		LogMessage("Unable to restore window %08x. Error code = %d", hWnd, error);
	}

	return result;
}


void ScheduleRestore(HWND hWnd) {
	KillTimer(hWnd, RESTORE_TIMER_ID);
	SetTimer(hWnd, RESTORE_TIMER_ID, RESTORE_DELAY_MS, NULL);
}


void CALLBACK EventHookProc(HWINEVENTHOOK hWinEventHook, DWORD event, HWND hWnd,
	LONG idObject, LONG idChild, DWORD dwEventThread, DWORD dwmsEventTime) {
	
	// Only handle events for windows
	if (idObject != OBJID_WINDOW) {
		return;
	}

	// Ignore child windows
	if (GetWindowLong(hWnd, GWL_STYLE) & WS_CHILD == 0) {
		return;
	}

	char processName[MAX_PATH];
	if (!GetProcessName(hWnd, processName, sizeof(processName))) {
		return;
	}

	char className[256];
	GetClassName(hWnd, className, sizeof(className));

	for (int i = 0; i < knownWindowCount; i++) {
		if (_stricmp(processName, knownWindows[i].processName) == 0 &&
		    strcmp(className, knownWindows[i].className) == 0) {
			if (RestoreWindow(hWnd, &knownWindows[i].rect)) {
				LogMessage("Restored window position for %s (%s)", className, processName);
			}
			break;
		}
	}
}


LRESULT CALLBACK WindowProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
	switch (uMsg) {
		case WM_CREATE:
			LogMessage("Registering session notification");
			WTSRegisterSessionNotification(hWnd, NOTIFY_FOR_ALL_SESSIONS);
			break;

		case WM_WTSSESSION_CHANGE:
			if (wParam == WTS_SESSION_LOCK) {
				LogMessage("Session lock detected");
				int screenWidth = GetSystemMetrics(SM_CXSCREEN);
				int screenHeight = GetSystemMetrics(SM_CYSCREEN);
				LogMessage("Screen resolution: %d x %d", screenWidth, screenHeight);
				if (screenWidth == 2560 && screenHeight == 1440) {
					SaveAllWindows();
				}
			}
			else {
				if (wParam == WTS_REMOTE_CONNECT || wParam == WTS_CONSOLE_CONNECT) {
					LogMessage("Session connect detected");
				}
				else if (wParam == WTS_REMOTE_DISCONNECT || wParam == WTS_CONSOLE_DISCONNECT) {
					LogMessage("Session disconnect detected");
				}
			}
			break;

		case WM_DISPLAYCHANGE:
			int width = LOWORD(lParam);
			int height = HIWORD(lParam);
			LogMessage("Display change detected: %d x %d", width, height);
			ScheduleRestore(hWnd);
			break;

		case WM_TIMER:
			if (wParam == RESTORE_TIMER_ID) {
				KillTimer(hWnd, RESTORE_TIMER_ID);
				RestoreAllWindows();
			}
			break;

		case WM_COMMAND:
			switch (LOWORD(wParam)) {
				case ID_TRAY_SAVE:
					SaveAllWindows();
					break;
				case ID_TRAY_RESTORE:
					KillTimer(hWnd, RESTORE_TIMER_ID);
					RestoreAllWindows();
					break;
				case ID_TRAY_EXIT:
					DestroyWindow(hWnd);
					break;
			}
			break;
		case WM_USER_TRAY:
			if (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP) {
				HMENU menu = CreatePopupMenu();
				AppendMenu(menu, MF_STRING, ID_TRAY_SAVE, "Save Windows");
				AppendMenu(menu, MF_STRING | (windowCount == 0 ? MF_DISABLED : MF_ENABLED), ID_TRAY_RESTORE, "Restore Windows");
				AppendMenu(menu, MF_STRING, ID_TRAY_EXIT, "Quit");

				POINT pt;
				GetCursorPos(&pt);
				SetForegroundWindow(hWnd); // Required before TrackPopupMenu
				TrackPopupMenu(menu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hWnd, NULL);
				DestroyMenu(menu);
			}
			break;

		case WM_DESTROY:
			LogMessage("Unregistering session notification");
			WTSUnRegisterSessionNotification(hWnd);
			Shell_NotifyIcon(NIM_DELETE, &nid);
			PostQuitMessage(0);
			break;

		default:
			return DefWindowProc(hWnd, uMsg, wParam, lParam);
	}
	return 0;
}


int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
	const char CLASS_NAME[] = "WindowFixerClass";
	
	windows = (WindowInfo *)malloc(windowCapacity * sizeof(WindowInfo));
	if (!windows) {
		return 1;
	}
	
	WNDCLASS wc = { 0 };
	wc.lpfnWndProc = WindowProc;
	wc.hInstance = hInstance;
	wc.lpszClassName = CLASS_NAME;
	wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_MAIN_ICON));

	RegisterClass(&wc);

	LogMessage("Starting");
	HWND hWnd = CreateWindowEx(
		0, CLASS_NAME, "Window Fixer",
		0, 0, 0, 0, 0, NULL, NULL, hInstance, NULL
	);

	if (!hWnd) {
		return 1;
	}
	
	// Add tray icon
	ZeroMemory(&nid, sizeof(nid));
	nid.cbSize = sizeof(nid);
	nid.hWnd = hWnd;
	nid.uID = 1;
	nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
	nid.uCallbackMessage = WM_USER_TRAY;
	nid.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_MAIN_ICON));
	strcpy_s(nid.szTip, sizeof(nid.szTip), "Window Position Fixer");
	Shell_NotifyIcon(NIM_ADD, &nid);

	ShowWindow(hWnd, SW_HIDE); // Hide the window since it's only for handling messages

	HWINEVENTHOOK hook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, NULL,
		EventHookProc, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
	
	MSG msg = { 0 };
	while (GetMessage(&msg, NULL, 0, 0)) {
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}

	LogMessage("Stopping");
	return 0;
}