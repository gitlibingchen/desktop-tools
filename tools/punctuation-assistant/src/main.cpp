#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <imm.h>
#include <shellapi.h>
#include <wchar.h>
#include "icon.h"

// 按下快捷键时读取前台输入框的输入法状态。
constexpr WPARAM GetOpenStatus = 5;
constexpr WPARAM GetConversionMode = 1;
constexpr int Left = 1;
constexpr int Right = 2;

static bool imeFlag(HWND ime, WPARAM command, DWORD_PTR mask)
{
    DWORD_PTR value = 0;
    return SendMessageTimeoutW(ime, WM_IME_CONTROL, command, 0,
                               SMTO_ABORTIFHUNG, 40, &value) && (value & mask);
}

static bool chineseMode(DWORD thread, HWND focus)
{
    const auto layout = reinterpret_cast<ULONG_PTR>(GetKeyboardLayout(thread));
    if (PRIMARYLANGID(LOWORD(layout)) != LANG_CHINESE)
        return false;

    // 微软拼音切到英文模式后仍使用中文键盘布局，需同时检查转换模式。
    HWND ime = ImmGetDefaultIMEWnd(focus);
    return ime && imeFlag(ime, GetOpenStatus, 1)
               && imeFlag(ime, GetConversionMode, IME_CMODE_NATIVE);
}

static void typeSymbol(bool left)
{
    HWND window = GetForegroundWindow();
    DWORD thread = GetWindowThreadProcessId(window, nullptr);
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    if (!thread || !GetGUIThreadInfo(thread, &info) || !info.hwndFocus)
        return;

    HWND focus = info.hwndFocus;
    wchar_t symbol = left ? L'{' : L'}';
    if (chineseMode(thread, focus))
        symbol = left ? L'\u300C' : L'\u300D';

    // 等待输入法响应期间，窗口或输入焦点可能已改变。
    if (window == GetForegroundWindow() && GetGUIThreadInfo(thread, &info)
        && info.hwndFocus == focus)
        PostMessageW(focus, WM_CHAR, symbol, 1);
}

constexpr wchar_t title[] = L"标点助手";
// 保留旧版窗口类和设置键名，确保升级后继续使用原有偏好。
constexpr wchar_t appName[] = L"CornerQuoteKeys";
constexpr wchar_t settings[] = L"Software\\CornerQuoteKeys";
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr UINT trayEvent = WM_APP + 1;
enum Command { Toggle = 10, Startup, OpenFolder, Quit, Remove };

static bool enabled = false;
static UINT taskbarCreated;
static NOTIFYICONDATAW tray{};
static wchar_t executable[MAX_PATH];
static wchar_t commandLine[MAX_PATH + 3];

static void warn(HWND window, const wchar_t* text)
{
    MessageBoxW(window, text, title, MB_OK | MB_ICONWARNING);
}

// 当前用户的登录启动项
static bool autoStart()
{
    wchar_t value[MAX_PATH + 3];
    DWORD size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, runKey, appName, RRF_RT_REG_SZ,
                        nullptr, value, &size) == ERROR_SUCCESS
        && _wcsicmp(value, commandLine) == 0;
}

static bool setAutoStart(HWND window, bool on)
{
    LONG error;
    if (on)
        error = RegSetKeyValueW(HKEY_CURRENT_USER, runKey, appName, REG_SZ,
                                commandLine, (wcslen(commandLine) + 1) * sizeof(wchar_t));
    else
        error = RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, appName);

    if (error == ERROR_SUCCESS || (!on && error == ERROR_FILE_NOT_FOUND))
        return true;
    warn(window, L"无法更改当前用户的登录启动项。");
    return false;
}

static bool previousStartupPath()
{
    // 仅迁移同一目录下旧文件名对应的启动项，保留已停用或指向其他目录的设置。
    wchar_t value[MAX_PATH + 3];
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, runKey, appName, RRF_RT_REG_SZ,
                     nullptr, value, &size) != ERROR_SUCCESS)
        return false;

    const wchar_t* name = wcsrchr(commandLine, L'\\');
    if (!name) return false;
    size_t prefix = name + 1 - commandLine;
    return _wcsnicmp(value, commandLine, prefix) == 0
        && _wcsicmp(value + prefix, L"CornerQuoteKeys.exe\"") == 0;
}

static void firstRun(HWND window)
{
    DWORD initialized = 0, size = sizeof(initialized);
    LONG result = RegGetValueW(HKEY_CURRENT_USER, settings, L"Initialized",
                               RRF_RT_REG_DWORD, nullptr, &initialized, &size);
    // 首次初始化后以 Run 项为准，用户关闭自启动后再次运行也应保留选择。
    if (result == ERROR_SUCCESS)
    {
        if (previousStartupPath()) setAutoStart(window, true);
        return;
    }
    if (result != ERROR_FILE_NOT_FOUND && result != ERROR_PATH_NOT_FOUND) return;
    if (!setAutoStart(window, true)) return;
    initialized = 1;
    if (RegSetKeyValueW(HKEY_CURRENT_USER, settings, L"Initialized", REG_DWORD,
                        &initialized, sizeof(initialized)) != ERROR_SUCCESS)
        warn(window, L"首次启动设置未能保存。");
}

// 托盘图标与菜单
static HICON drawTrayIcon(int size, unsigned ink)
{
    if (size <= 0 || size > 256) return nullptr;

    // Windows 图标资源为自底向上的 BGRA 位图，后接按 DWORD 对齐的单色掩码。
    const DWORD colorBytes = size * size * sizeof(DWORD);
    const DWORD maskBytes = ((size + 31) / 32) * sizeof(DWORD) * size;
    const DWORD bytes = sizeof(BITMAPINFOHEADER) + colorBytes + maskBytes;
    auto* buffer = static_cast<BYTE*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, bytes));
    if (!buffer) return nullptr;

    auto* header = reinterpret_cast<BITMAPINFOHEADER*>(buffer);
    header->biSize = sizeof(*header);
    header->biWidth = size;
    header->biHeight = size * 2;
    header->biPlanes = 1;
    header->biBitCount = 32;
    header->biCompression = BI_RGB;
    header->biSizeImage = colorBytes;

    auto* pixels = reinterpret_cast<DWORD*>(header + 1);
    for (int y = 0; y < size; ++y)
    {
        DWORD* row = pixels + (size - 1 - y) * size;
        for (int x = 0; x < size; ++x)
            row[x] = pixel(x, y, size, ink);
    }

    HICON icon = CreateIconFromResourceEx(buffer, bytes, TRUE, 0x00030000,
                                         size, size, LR_DEFAULTCOLOR);
    HeapFree(GetProcessHeap(), 0, buffer);
    return icon;
}

static void loadTrayIcon()
{
    DWORD light = 0, size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    HICON icon = drawTrayIcon(GetSystemMetrics(SM_CXSMICON), light ? 0x181818 : 0xffffff);
    if (!icon) return;
    if (tray.hIcon) DestroyIcon(tray.hIcon);
    tray.hIcon = icon;
}

static void showTray(bool add)
{
    lstrcpyW(tray.szTip, enabled ? L"标点助手  ·  已启用" : L"标点助手  ·  已暂停");
    if (!Shell_NotifyIconW(add ? NIM_ADD : NIM_MODIFY, &tray) && add)
        warn(tray.hWnd, L"托盘图标添加失败，请尝试重新启动程序。");
}

static bool setEnabled(HWND window, bool on)
{
    if (enabled == on) return true;
    if (on)
    {
        if (!RegisterHotKey(window, Left, MOD_SHIFT, VK_OEM_4)) return false;
        if (!RegisterHotKey(window, Right, MOD_SHIFT, VK_OEM_6))
        {
            UnregisterHotKey(window, Left);
            return false;
        }
    }
    else
    {
        UnregisterHotKey(window, Left);
        UnregisterHotKey(window, Right);
    }
    enabled = on;
    return true;
}

static void menu(HWND window)
{
    HMENU popup = CreatePopupMenu();
    if (!popup) return;
    AppendMenuW(popup, enabled ? MF_CHECKED : MF_UNCHECKED, Toggle, L"启用直角引号");
    AppendMenuW(popup, autoStart() ? MF_CHECKED : MF_UNCHECKED, Startup, L"开机自启动");
    AppendMenuW(popup, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(popup, MF_STRING, OpenFolder, L"打开文件所在位置");
    AppendMenuW(popup, MF_STRING, Quit, L"退出");
    AppendMenuW(popup, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(popup, MF_STRING, Remove, L"彻底移除…");
    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(window);
    int command = TrackPopupMenu(popup, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                 cursor.x, cursor.y, 0, window, nullptr);
    DestroyMenu(popup);
    PostMessageW(window, WM_NULL, 0, 0);
    if (command) SendMessageW(window, WM_COMMAND, command, 0);
}

static void handleCommand(HWND window, WPARAM command)
{
    switch (command)
    {
    case Toggle:
        if (!setEnabled(window, !enabled))
            warn(window, L"快捷键注册失败，请检查 Shift + [ 或 Shift + ] 是否被占用。");
        showTray(false);
        break;
    case Startup:
        setAutoStart(window, !autoStart());
        break;
    case OpenFolder:
    {
        wchar_t folder[MAX_PATH];
        lstrcpyW(folder, executable);
        wchar_t* slash = wcsrchr(folder, L'\\');
        if (slash)
        {
            if (slash == folder + 2) ++slash;
            *slash = 0;
            ShellExecuteW(window, L"open", folder, nullptr, nullptr, SW_SHOWNORMAL);
        }
        break;
    }
    case Remove:
    {
        int answer = MessageBoxW(window, L"清除自启动和当前用户的设置并退出？\n程序文件将保留，可手动删除。",
                                 title, MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION);
        if (answer != IDYES || !setAutoStart(window, false)) return;
        LONG error = RegDeleteKeyW(HKEY_CURRENT_USER, settings);
        if (error != ERROR_SUCCESS && error != ERROR_FILE_NOT_FOUND)
        {
            warn(window, L"未能清除设置，请重试。");
            return;
        }
        DestroyWindow(window);
        break;
    }
    case Quit:
        DestroyWindow(window);
        break;
    }
}

// 窗口消息与程序生命周期
static LRESULT CALLBACK procedure(HWND window, UINT msg, WPARAM w, LPARAM l)
{
    if (msg == taskbarCreated && taskbarCreated)
    {
        showTray(true);
        return 0;
    }
    switch (msg)
    {
    case WM_THEMECHANGED:
    case WM_SETTINGCHANGE:
        if (tray.hWnd)
        {
            loadTrayIcon();
            showTray(false);
        }
        return 0;
    case WM_HOTKEY:
        if (enabled && (w == Left || w == Right)) typeSymbol(w == Left);
        return 0;
    case trayEvent:
        if (l == WM_RBUTTONUP || l == WM_LBUTTONUP || l == NIN_KEYSELECT)
            menu(window);
        return 0;
    case WM_COMMAND:
        handleCommand(window, LOWORD(w));
        return 0;
    case WM_DESTROY:
        setEnabled(window, false);
        Shell_NotifyIconW(NIM_DELETE, &tray);
        if (tray.hIcon) DestroyIcon(tray.hIcon);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, w, l);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int)
{
    HANDLE singleton = CreateMutexW(nullptr, FALSE, L"Local\\CornerQuoteKeys.SingleInstance");
    if (!singleton || GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (!length || length >= MAX_PATH) return 1;
    swprintf(commandLine, MAX_PATH + 3, L"\"%ls\"", executable);
    SetProcessDPIAware();
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = procedure;
    wc.lpszClassName = appName;
    if (!RegisterClassW(&wc)) return 1;
    // 资源管理器重启时，隐藏的顶层窗口接收 TaskbarCreated 广播以恢复托盘图标。
    HWND window = CreateWindowW(appName, title, WS_POPUP, 0, 0, 0, 0,
                                nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    tray.cbSize = sizeof(tray);
    tray.hWnd = window;
    tray.uID = 1;
    tray.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    tray.uCallbackMessage = trayEvent;
    loadTrayIcon();
    setEnabled(window, true);
    showTray(true);
    if (!enabled) warn(window, L"快捷键已被占用。释放后可从托盘菜单重新启用。");
    firstRun(window);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
        DispatchMessageW(&message);
    CloseHandle(singleton);
    return 0;
}
