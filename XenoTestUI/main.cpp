



#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <winhttp.h>
#include <string>
#include <vector>
#include <cstdio>
#include <iostream>
#include <filesystem>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "comctl32.lib")

typedef void        (*InitializeFn)();
typedef const char* (*CompilableFn)(const char*);
typedef struct { const char* Version; const char* Username; int ProcessID; } ClientInfo;
typedef ClientInfo* (*GetClientsFn)();
typedef void        (*ExecuteFn)(const char*, const char**, int);

static HMODULE g_dll = nullptr;
static InitializeFn g_initialize = nullptr;
static CompilableFn g_compilable = nullptr;
static GetClientsFn g_getClients = nullptr;
static ExecuteFn g_execute = nullptr;
static bool g_initialized = false;

static HWND g_scriptEdit = nullptr;
static HWND g_clientsList = nullptr;
static HWND g_logEdit = nullptr;
static std::vector<std::string> g_clientNames;

static FILE* g_selftestLog = nullptr;

static void logLine(const std::string& line) {
    std::string out = line + "\r\n";
    if (g_selftestLog) {
        std::fputs(out.c_str(), g_selftestLog);
        std::fflush(g_selftestLog);
    }
    if (g_logEdit) {
        const int len = GetWindowTextLengthA(g_logEdit);
        SendMessageA(g_logEdit, EM_SETSEL, len, len);
        SendMessageA(g_logEdit, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(out.c_str()));
    }
    std::cout << line << std::endl;
    OutputDebugStringA(line.c_str());
}

static std::filesystem::path exeDir() {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path();
}

static bool loadXenoDll() {
    std::vector<std::filesystem::path> candidates = {
        exeDir() / L"Xeno.dll",
        std::filesystem::current_path() / L"Xeno.dll",
        exeDir() / L"..\\build\\Release\\net8.0-windows\\Xeno.dll",
    };
    for (const auto& path : candidates) {
        g_dll = LoadLibraryW(path.c_str());
        if (g_dll) {
            logLine("[+] loaded " + path.string());
            break;
        }
    }
    if (!g_dll) {
        logLine("[-] Xeno.dll not found (expected next to this exe or in build\\Release\\net8.0-windows)");
        return false;
    }
    g_initialize = (InitializeFn)GetProcAddress(g_dll, "Initialize");
    g_compilable = (CompilableFn)GetProcAddress(g_dll, "Compilable");
    g_getClients = (GetClientsFn)GetProcAddress(g_dll, "GetClients");
    g_execute = (ExecuteFn)GetProcAddress(g_dll, "Execute");
    if (!g_initialize || !g_compilable || !g_getClients || !g_execute) {
        logLine("[-] Xeno.dll exports missing (Initialize/Compilable/GetClients/Execute)");
        return false;
    }
    return true;
}

static void doInitialize() {
    if (g_initialized) { logLine("[*] already initialized"); return; }
    g_initialize();
    g_initialized = true;
    logLine("[+] Initialize() called (signer + watch thread + HTTP server on localhost:19283)");
}

static void refreshClients() {
    SendMessageA(g_clientsList, LB_RESETCONTENT, 0, 0);
    g_clientNames.clear();
    ClientInfo* clients = g_getClients();
    if (clients) {
        for (int i = 0; clients[i].ProcessID != 0; ++i) {
            std::string label = std::string(clients[i].Username ? clients[i].Username : "?") +
                "  |  pid " + std::to_string(clients[i].ProcessID) +
                "  |  " + (clients[i].Version ? clients[i].Version : "?");
            SendMessageA(g_clientsList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            g_clientNames.emplace_back(clients[i].Username ? clients[i].Username : "");
        }
    }
    logLine("[*] clients: " + std::to_string(g_clientNames.size()));
    if (g_clientNames.empty())
        logLine("[*] (no Roblox clients attached - launch RobloxPlayerBeta.exe and wait for attach)");
}

static std::string readScriptEdit() {
    const int len = GetWindowTextLengthW(g_scriptEdit);
    if (len <= 0)
        return {};
    std::wstring wide(static_cast<size_t>(len) + 1, L'\0');
    GetWindowTextW(g_scriptEdit, wide.data(), len + 1);
    wide.resize(static_cast<size_t>(len));
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide.data(), len, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0)
        return {};
    std::string source(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), len, source.data(), bytes, nullptr, nullptr);
    return source;
}

static void executeSelected() {
    if (!g_initialized) { logLine("[-] call Initialize first"); return; }
    std::string source = readScriptEdit();
    if (source.empty()) { logLine("[-] script is empty"); return; }

    if (g_compilable) {
        const char* check = g_compilable(source.c_str());
        if (!check || std::string(check) != "success") {
            logLine(std::string("[-] compile error: ") + (check ? check : "(null)"));
            return;
        }
    }

    int selected[256];
    const int count = (int)SendMessageA(g_clientsList, LB_GETSELITEMS, 256, reinterpret_cast<LPARAM>(selected));
    if (count <= 0) { logLine("[-] select at least one client"); return; }

    std::vector<std::string> names;
    names.reserve(count);
    for (int i = 0; i < count; ++i) {
        if (selected[i] < (int)g_clientNames.size())
            names.push_back(g_clientNames[selected[i]]);
    }
    
    
    std::vector<const char*> namePtrs;
    namePtrs.reserve(names.size());
    for (const auto& name : names)
        namePtrs.push_back(name.c_str());
    g_execute(source.c_str(), namePtrs.data(), (int)namePtrs.size());
    logLine("[+] Execute sent to " + std::to_string(namePtrs.size()) + " client(s), " +
        std::to_string(source.size()) + " bytes");
}

static bool testCompile(std::string* detail = nullptr) {
    const char* ok = g_compilable("local x = 1 + 2\nreturn function(...) return x end");
    const char* bad = g_compilable("this is !!! not lua");
    const bool pass = ok && std::string(ok) == "success" && bad && std::string(bad) != "success";
    if (detail) *detail = std::string("valid=\"") + (ok ? ok : "(null)") + "\" invalid=\"" + (bad ? bad : "(null)") + "\"";
    logLine(std::string("[compile] ") + (pass ? "PASS " : "FAIL ") + (detail ? *detail : ""));
    return pass;
}


static int httpPost(const std::string& pathAndQuery, const std::string& body) {
    HINTERNET session = WinHttpOpen(L"XenoTestUI/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return -1;
    
    WinHttpSetTimeouts(session, 1000, 1000, 1000, 3000);
    HINTERNET connect = WinHttpConnect(session, L"localhost", 19283, 0);
    if (!connect) { WinHttpCloseHandle(session); return -1; }
    std::wstring wpath(pathAndQuery.begin(), pathAndQuery.end());
    HINTERNET request = WinHttpOpenRequest(connect, L"POST", wpath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!request) { WinHttpCloseHandle(connect); WinHttpCloseHandle(session); return -1; }
    BOOL sent = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(body.data()),
        (DWORD)body.size(), (DWORD)body.size(), 0);
    int status = -1;
    if (sent && WinHttpReceiveResponse(request, nullptr)) {
        DWORD code = 0, len = sizeof(code);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &len, nullptr))
            status = (int)code;
    }
    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return status;
}

static bool testWriteFile() {
    if (!g_initialized) { logLine("[-] call Initialize first (starts the HTTP server)"); return false; }
    
    for (int attempt = 0; attempt < 50; ++attempt) {
        if (httpPost("/writefile?p=xeno_probe.txt", "probe") != -1)
            break;
        Sleep(200);
    }
    const int good = httpPost("/writefile?p=xeno_test.txt", "hello from XenoTestUI");
    const int exe = httpPost("/writefile?p=xeno_test.exe", "MZ blocked");
    const int escape = httpPost("/writefile?p=..%2Fescape.txt", "escape");
    const int subdir = httpPost("/writefile?p=xeno_sub%2Fnested.txt", "nested");
    bool pass = good == 200 && exe == 400 && escape == 400 && subdir == 200;
    logLine("[writefile] txt=" + std::to_string(good) + " (want 200) exe=" + std::to_string(exe) +
        " (want 400) escape=" + std::to_string(escape) + " (want 400) nested=" + std::to_string(subdir) +
        " (want 200) -> " + (pass ? "PASS" : "FAIL"));
    return pass;
}

enum { IDC_SCRIPT = 1001, IDC_CLIENTS, IDC_LOG, IDC_INIT, IDC_REFRESH, IDC_EXECUTE, IDC_COMPILE, IDC_WRITEFILE };

static LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_INIT: doInitialize(); break;
        case IDC_REFRESH: refreshClients(); break;
        case IDC_EXECUTE: executeSelected(); break;
        case IDC_COMPILE: testCompile(); break;
        case IDC_WRITEFILE: testWriteFile(); break;
        }
        break;
    case WM_DESTROY: PostQuitMessage(0); break;
    default: return DefWindowProcW(hwnd, msg, wp, lp);
    }
    return 0;
}

static int runSelfTest() {
    if (!AttachConsole(ATTACH_PARENT_PROCESS))
        AllocConsole();
    FILE* f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
    g_selftestLog = nullptr;
    fopen_s(&g_selftestLog, (exeDir() / L"selftest.log").string().c_str(), "w");

    bool pass = true;
    if (!loadXenoDll()) return 1;
    doInitialize();
    Sleep(800);

    std::string detail;
    pass &= testCompile(&detail);
    pass &= testWriteFile();
    refreshClients();

    std::cout << (pass ? "SELFTEST PASS" : "SELFTEST FAIL") << std::endl;
    return pass ? 0 : 2;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR cmdLine, int showCmd) {
    std::wstring cmd = cmdLine ? cmdLine : L"";
    if (cmd.find(L"--selftest") != std::wstring::npos)
        return runSelfTest();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"XenoTestUI";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(0, L"XenoTestUI", L"Xeno Test UI (C++)", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 920, 660, nullptr, nullptr, instance, nullptr);
    if (!hwnd) return 1;

    auto button = [&](const wchar_t* text, int id, int x, int y, int w) {
        CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE, x, y, w, 28, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    };
    button(L"Initialize", IDC_INIT, 10, 10, 110);
    button(L"Refresh Clients", IDC_REFRESH, 130, 10, 140);
    button(L"Execute", IDC_EXECUTE, 280, 10, 110);
    button(L"Test Compile", IDC_COMPILE, 400, 10, 130);
    button(L"Test WriteFile", IDC_WRITEFILE, 540, 10, 140);

    g_scriptEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"print(\"hello from XenoTestUI\")",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL,
        10, 48, 430, 240, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SCRIPT)), instance, nullptr);
    SendMessageW(g_scriptEdit, EM_SETLIMITTEXT, 1000000, 0);
    g_clientsList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_MULTIPLESEL | LBS_NOTIFY,
        450, 48, 440, 240, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CLIENTS)), instance, nullptr);
    g_logEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
        10, 298, 880, 310, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LOG)), instance, nullptr);

    ShowWindow(hwnd, showCmd);
    UpdateWindow(hwnd);

    if (loadXenoDll()) {
        doInitialize();
        refreshClients();
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
