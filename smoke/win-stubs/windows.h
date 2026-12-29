// win-stubs/windows.h — stub MÍNIMO de <windows.h> SÓ para checar a sintaxe
// C++ desta VM Linux (g++ -fsyntax-only) com os headers REAIS do VISE SDK.
// O build real é MSVC no GitHub Actions. NÃO vai para o zip de entrega.
// (Recriado na v0.3.12 — o stub da v0.3.11 não estava mais no disco.)
// Cobre SÓ o que os 10 arquivos do plugin (menos capture.cpp) usam:
// SendInput/INPUT, EnumWindows, GetModuleFileNameW, perfil .ini,
// threads/eventos, API de arquivo do Logger e WideCharToMultiByte.
#pragma once
#include <cstddef>
#include <cstdint>

typedef void* HANDLE;
typedef void* HMODULE;
typedef void* HINSTANCE;
typedef void* HWND;
typedef void* HDC;
typedef unsigned long DWORD;
typedef unsigned short WORD;
typedef short SHORT;  // v0.1.1: retorno do GetAsyncKeyState
typedef unsigned char BYTE;
typedef int BOOL;
typedef long LONG;
typedef unsigned int UINT;
typedef unsigned long ULONG;
typedef uintptr_t UINT_PTR;
typedef uintptr_t ULONG_PTR;
typedef intptr_t LONG_PTR;
typedef uintptr_t DWORD_PTR;
typedef LONG_PTR LPARAM;
typedef UINT_PTR WPARAM;
typedef LONG_PTR LRESULT;
typedef wchar_t WCHAR;
typedef WCHAR* LPWSTR;
typedef const WCHAR* LPCWSTR;
typedef char* LPSTR;
typedef const char* LPCSTR;

#define TRUE 1
#define FALSE 0
#define WINAPI
#define CALLBACK
#define MAX_PATH 260
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define GENERIC_READ 0x80000000UL
#define GENERIC_WRITE 0x40000000UL
#define FILE_APPEND_DATA 0x00000004UL
#define FILE_SHARE_READ 0x00000001UL
#define FILE_SHARE_WRITE 0x00000002UL
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#define WM_APPCOMMAND 0x0319
#define APPCOMMAND_MEDIA_NEXTTRACK 11
#define APPCOMMAND_MEDIA_PREVIOUSTRACK 12
#define APPCOMMAND_MEDIA_PLAY_PAUSE 14
#define CREATE_ALWAYS 2UL
#define OPEN_ALWAYS 4UL
#define OPEN_EXISTING 3UL
#define FILE_ATTRIBUTE_NORMAL 0x00000080UL
#define FILE_BEGIN 0UL
#define FILE_CURRENT 1UL
#define FILE_END 2UL
#define CP_UTF8 65001U
#define VK_INSERT 0x2D
#define VK_F6 0x75
#define VK_MEDIA_NEXT_TRACK 0xB0
#define VK_MEDIA_PREV_TRACK 0xB1
#define VK_MEDIA_PLAY_PAUSE 0xB3
// v0.3.13 (nav_filter.h): gancho de baixo nível WH_KEYBOARD_LL.
#define WH_KEYBOARD_LL 13
#define WM_KEYDOWN 0x0100
#define WM_SYSKEYDOWN 0x0104
#define WM_QUIT 0x0012
#define LLKHF_INJECTED 0x00000010
typedef void* HHOOK;
typedef LRESULT (CALLBACK* HOOKPROC)(int, WPARAM, LPARAM);
#define KEYEVENTF_EXTENDEDKEY 0x0001
#define KEYEVENTF_KEYUP 0x0002
#define INPUT_MOUSE 0
#define INPUT_KEYBOARD 1
#define INPUT_HARDWARE 2
#define GW_OWNER 4
#define THREAD_PRIORITY_TIME_CRITICAL 15
#define THREAD_PRIORITY_ABOVE_NORMAL 1
#define THREAD_PRIORITY_NORMAL 0
#define INFINITE 0xFFFFFFFFUL
#define WAIT_OBJECT_0 0UL
#define WAIT_TIMEOUT 258UL
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 0x00000002UL
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 0x00000004UL

struct SYSTEMTIME {
    WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
};

struct MOUSEINPUT {
    LONG dx, dy;
    DWORD mouseData, dwFlags, time;
    void* dwExtraInfo;
};
struct KEYBDINPUT {
    WORD wVk, wScan;
    DWORD dwFlags, time;
    void* dwExtraInfo;
};
struct HARDWAREINPUT {
    DWORD uMsg;
    WORD wParamL, wParamH;
};
struct INPUT {
    DWORD type;
    union {
        MOUSEINPUT mi;
        KEYBDINPUT ki;
        HARDWAREINPUT hi;
    };
};

struct KBDLLHOOKSTRUCT {
    DWORD vkCode, scanCode, flags, time;
    void* dwExtraInfo;
};
struct MSG {
    HWND hwnd;
    UINT message;
    WPARAM wParam;
    LPARAM lParam;
    DWORD time;
};

typedef BOOL (CALLBACK* WNDENUMPROC)(HWND, LPARAM);

// --- Spike do menu nativo (v0.1.0): cursor absoluto, leitura direta do
// mouse, GetModuleHandleW/GetProcAddress (ponte ViceHook), gancho LL de
// mouse (WH_MOUSE_LL) e POINT/RECT/MSLLHOOKSTRUCT.
// v0.1.1: GetClipCursor (diagnóstico da trava da câmera) e SHORT.
// v0.1.2: WH_GETMESSAGE + WM_INPUT + RAWINPUT (trava da câmera por
// comer o WM_INPUT de mouse) e GetLastError (AVISO de falha).
// v0.1.3: RegisterRawInputDevices + RAWINPUTDEVICE + RIDEV_INPUTSINK /
// RIDEV_REMOVE (trava da câmera por REGISTRO de raw input).
// Estes TIPOS ficam ANTES das declarações de função que os usam.
#define VK_LBUTTON 0x01
#define VK_F4 0x73
#define WH_MOUSE_LL 14
#define WH_GETMESSAGE 3
#define WM_NULL 0x0000
#define WM_INPUT 0x00FF
#define WM_MOUSEMOVE 0x0200
#define WM_LBUTTONDOWN 0x0201
#define WM_LBUTTONUP 0x0202
#define WM_RBUTTONDOWN 0x0204
#define WM_RBUTTONUP 0x0205
#define WM_MBUTTONDOWN 0x0207
#define WM_MBUTTONUP 0x0208
#define WM_MOUSEWHEEL 0x020A
#define RIM_TYPEMOUSE 0
#define RIM_TYPEKEYBOARD 1
#define RIM_TYPEHID 2
#define RID_INPUT 0x10000003
#define RIDEV_REMOVE 0x00000001  // v0.1.3: desregistrar raw input
#define RIDEV_INPUTSINK 0x00000100  // v0.1.3: receber mesmo sem foco
typedef unsigned short USHORT;
typedef void* HRAWINPUT;
struct RAWINPUTHEADER {
    DWORD dwType, dwSize;
    HANDLE hDevice;
    WPARAM wParam;
};
struct RAWMOUSE {
    USHORT usFlags, usButtonFlags;
    ULONG ulButtons;
    LONG lLastX, lLastY;
    ULONG ulExtraInformation;
};
struct RAWINPUT {
    RAWINPUTHEADER header;
    union {
        RAWMOUSE mouse;
        BYTE hid[64];
    } data;
};
#define IDC_ARROW 32512
#define MAKEINTRESOURCEW(x) ((LPCWSTR)((ULONG_PTR)(x)))
typedef void* HCURSOR;
struct POINT {
    LONG x, y;
};
struct RECT {
    LONG left, top, right, bottom;
};
struct MSLLHOOKSTRUCT {
    POINT pt;
    DWORD mouseData, flags, time;
    void* dwExtraInfo;
};

#ifdef __cplusplus
extern "C" {
#endif
UINT SendInput(UINT, INPUT*, int);
BOOL EnumWindows(WNDENUMPROC, LPARAM);
BOOL PostMessageW(HWND, UINT, WPARAM, LPARAM);
DWORD GetWindowThreadProcessId(HWND, DWORD*);
DWORD GetFileAttributesW(LPCWSTR);
BOOL IsWindowVisible(HWND);
int GetClassNameW(HWND, LPWSTR, int);
HWND GetWindow(HWND, UINT);
BOOL GetModuleHandleExW(DWORD, LPCWSTR, HMODULE*);
DWORD GetModuleFileNameW(HMODULE, LPWSTR, DWORD);
DWORD GetPrivateProfileStringW(LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, DWORD, LPCWSTR);
UINT GetPrivateProfileIntW(LPCWSTR, LPCWSTR, int, LPCWSTR);
void Sleep(DWORD);
HANDLE CreateEvent(void*, BOOL, BOOL, const wchar_t*);
BOOL SetEvent(HANDLE);
BOOL ResetEvent(HANDLE);
DWORD WaitForSingleObject(HANDLE, DWORD);
BOOL CloseHandle(HANDLE);
int WideCharToMultiByte(UINT, DWORD, LPCWSTR, int, char*, int, const char*, int*);
int MultiByteToWideChar(UINT, DWORD, const char*, int, LPWSTR, int);
HANDLE CreateFileW(LPCWSTR, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
BOOL WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
BOOL FlushFileBuffers(HANDLE);
DWORD SetFilePointer(HANDLE, LONG, LONG*, DWORD);
void GetLocalTime(SYSTEMTIME*);
DWORD GetTickCount();
HHOOK SetWindowsHookExW(int, HOOKPROC, HINSTANCE, DWORD);
BOOL UnhookWindowsHookEx(HHOOK);
LRESULT CallNextHookEx(HHOOK, int, WPARAM, LPARAM);
HWND GetForegroundWindow();
DWORD GetCurrentProcessId();
HANDLE GetCurrentProcess();  // v0.2.1: GetGuiResources do processo
DWORD GetCurrentThreadId();
int GetMessageW(MSG*, HWND, UINT, UINT);
BOOL TranslateMessage(const MSG*);
LRESULT DispatchMessageW(const MSG*);
BOOL PostThreadMessageW(DWORD, UINT, WPARAM, LPARAM);
int ShowCursor(BOOL);
HCURSOR SetCursor(HCURSOR);
HCURSOR LoadCursorW(HINSTANCE, LPCWSTR);
BOOL GetCursorPos(POINT*);
BOOL GetClipCursor(RECT*);  // v0.1.1: diagnóstico da trava da câmera
short GetAsyncKeyState(int);
UINT GetRawInputData(HRAWINPUT, UINT, void*, UINT*, UINT);  // v0.1.2
// v0.1.3: registro de raw input (trava da câmera).
struct RAWINPUTDEVICE {
    USHORT usUsagePage;
    USHORT usUsage;
    DWORD dwFlags;
    HWND hwndTarget;
};
BOOL RegisterRawInputDevices(RAWINPUTDEVICE*, UINT, UINT);
// v0.2.1: prova de que o REMOVE tirou o registro (contagem depois
// do RIDEV_REMOVE) + contagem de objetos USER (o 1158 do teste v0.2.0).
UINT GetRegisteredRawInputDevices(RAWINPUTDEVICE*, UINT*, UINT);
#define GR_GDIOBJECTS 0
#define GR_USEROBJECTS 1
DWORD GetGuiResources(HANDLE, DWORD);
#define ERROR_NO_MORE_USER_HANDLES 1158  // v0.2.1: quota de USER esgotada
#define ERROR_INVALID_HOOK_HANDLE 1404  // v0.2.1: gancho já removido
// v0.2.0: janela só-de-mensagens (alvo do INPUTSINK — NULL com INPUTSINK
// dá GetLastError=87, provado no teste da v0.1.3).
#define HWND_MESSAGE ((HWND)(intptr_t)-3)
#define PM_REMOVE 0x0001
#define ERROR_INVALID_PARAMETER 87
#define ERROR_CLASS_ALREADY_EXISTS 1410
typedef void* HICON;
typedef void* HBRUSH;
typedef LRESULT (CALLBACK* WNDPROC)(HWND, UINT, WPARAM, LPARAM);
struct WNDCLASSEXW {
    UINT cbSize, style;
    WNDPROC lpfnWndProc;
    int cbClsExtra, cbWndExtra;
    HINSTANCE hInstance;
    HICON hIcon;
    HCURSOR hCursor;
    HBRUSH hbrBackground;
    LPCWSTR lpszMenuName, lpszClassName;
    HICON hIconSm;
};
UINT RegisterClassExW(const WNDCLASSEXW*);
HWND CreateWindowExW(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, void*, HINSTANCE, void*);
BOOL DestroyWindow(HWND);
BOOL UnregisterClassW(LPCWSTR, HINSTANCE);
LRESULT DefWindowProcW(HWND, UINT, WPARAM, LPARAM);
BOOL PeekMessageW(MSG*, HWND, UINT, UINT, UINT);
DWORD GetLastError();  // v0.1.2: AVISO de falha do WH_GETMESSAGE
BOOL ScreenToClient(HWND, POINT*);
BOOL GetWindowRect(HWND, RECT*);
HMODULE GetModuleHandleW(LPCWSTR);
void* GetProcAddress(HMODULE, LPCSTR);
#ifdef __cplusplus
}
#endif

// SetThreadPriority aceita o native_handle() do std::thread (pthread_t no
// Linux, HANDLE no MSVC): template para o stub compilar nos dois.
template <typename T> inline BOOL SetThreadPriority(T, int) { return TRUE; }
