







#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

typedef void (*InitializeFn)();
typedef struct { const char* Version; const char* Username; int ProcessID; } ClientInfo;
typedef ClientInfo* (*GetClientsFn)();
typedef void (*ExecuteFn)(const char*, const char**, int);

static const char* kMiscScript = R"lua(
local t = {a = 1}
print("MISC isreadonly0=" .. tostring(isreadonly(t)))
setreadonly(t, true)
print("MISC isreadonly1=" .. tostring(isreadonly(t)))
setreadonly(t, false)
print("MISC isreadonly2=" .. tostring(isreadonly(t)))
local locked = setmetatable({}, {__metatable = "locked!"})
local raw = getrawmetatable(locked)
print("MISC rawmt=" .. tostring(raw ~= nil) .. " lock=" .. tostring(raw and raw.__metatable))
local okObj = setrawmetatable(locked, {__metatable = "newlock", greeting = function() return "hi42" end})
local raw2 = getrawmetatable(okObj)
print("MISC setrawmt greeting=" .. tostring(raw2 and raw2.greeting and raw2.greeting()) .. " lock2=" .. tostring(raw2 and raw2.__metatable))
local up = 7
local fn = function(a, b, ...) up = up + 1 return function() return up end end
local info = debug.getinfo(fn)
print("MISC getinfo nups=" .. tostring(info.nups) .. " what=" .. tostring(info.what) .. " numparams=" .. tostring(info.numparams) .. " is_vararg=" .. tostring(info.is_vararg) .. " funcok=" .. tostring(info.func == fn))
local info2 = debug.getinfo(print)
print("MISC getinfoC what=" .. tostring(info2.what) .. " nups=" .. tostring(info2.nups))
local r = request({Url = "http://httpbin.org/get", Method = "GET"})
print("MISC req status=" .. tostring(r.StatusCode) .. " success=" .. tostring(r.Success) .. " hasBody=" .. tostring(r.Body ~= nil and #r.Body > 0) .. " msg=" .. tostring(r.StatusMessage))
local r2 = request({Url = "http://httpbin.org/post", Method = "POST", Body = "Example", Cookies = {session = "abc123"}})
print("MISC reqPost status=" .. tostring(r2.StatusCode) .. " bodyhas=" .. tostring(r2.Body ~= nil and r2.Body:find("Example", 1, true) ~= nil))
print("MISC httpget type=" .. type(game.HttpGet) .. " bodylen=" .. tostring(#game:HttpGet("http://httpbin.org/get")))
local id0 = getthreadidentity()
setthreadidentity(8)
print("MISC identity=" .. tostring(id0) .. "->" .. tostring(getthreadidentity()))
setthreadidentity(id0)
local comp = lz4compress("Hello, world!")
print("MISC lz4=" .. tostring(lz4decompress(comp, 13)))
local part = Instance.new("Part")
local clone = cloneref(part)
print("MISC cloneref neq=" .. tostring(part ~= clone) .. " cmp=" .. tostring(compareinstances(part, clone)))
clone.Name = "TestClone"
print("MISC cloneref name=" .. tostring(part.Name))
local be = Instance.new("BindableEvent")
local hits = 0
be.Event:Connect(function() hits += 1 end)
local conns = getconnections(be.Event)
print("MISC conns n=" .. tostring(#conns) .. " fn=" .. tostring(conns[1] ~= nil and conns[1].Function ~= nil))
firesignal(be.Event)
task.wait(0.2)
print("MISC firesignal hits=" .. tostring(hits))
local det = Instance.new("ClickDetector")
local okcd = pcall(fireclickdetector, det, 50, "MouseHoverEnter")
print("MISC fireclick ok=" .. tostring(okcd))
print("MISC gamemt=" .. tostring(getrawmetatable(game) ~= nil))
)lua";

static std::filesystem::path exeDir() {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(buf).parent_path();
}

static std::filesystem::path newestRobloxLog() {
    wchar_t localApp[MAX_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH))
        return {};
    std::filesystem::path dir = std::filesystem::path(localApp) / L"Roblox" / L"logs";
    std::filesystem::path best;
    std::filesystem::file_time_type bestTime{};
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.find("CrashHandler") != std::string::npos || entry.path().extension() != ".log")
            continue;
        auto t = entry.last_write_time(ec);
        if (!best.empty() == false || t > bestTime) {
            
            if (best.empty() || t > bestTime) {
                best = entry.path();
                bestTime = t;
            }
        }
    }
    return best;
}

static std::filesystem::path g_trackedLogPath;
static std::streamoff g_logOffset = 0;

static void primeLogOffset() {
    auto path = newestRobloxLog();
    if (path.empty())
        return;
    std::error_code ec;
    g_trackedLogPath = path;
    g_logOffset = static_cast<std::streamoff>(std::filesystem::file_size(path, ec));
    if (ec)
        g_logOffset = 0;
}

static std::vector<std::string> scanMiscLines(const std::filesystem::path& logPath) {
    std::vector<std::string> lines;
    std::ifstream in(logPath, std::ios::binary);
    if (!in)
        return lines;
    if (logPath != g_trackedLogPath) {
        g_trackedLogPath = logPath;
        g_logOffset = 0;
    }
    in.seekg(0, std::ios::end);
    std::streamoff size = in.tellg();
    if (size < g_logOffset)
        g_logOffset = 0;
    in.seekg(g_logOffset);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    g_logOffset = size;
    size_t pos = 0;
    while (pos < content.size()) {
        size_t eol = content.find('\n', pos);
        std::string line = content.substr(pos, (eol == std::string::npos ? content.size() : eol) - pos);
        if (line.find("MISC ") != std::string::npos)
            lines.push_back(line);
        pos = (eol == std::string::npos) ? content.size() : eol + 1;
    }
    return lines;
}

int main() {
    std::cout << std::unitbuf;
    std::cout << "[test] === Xeno misc functions live test ===\n";

    HMODULE dll = LoadLibraryW((exeDir() / L"Xeno.dll").c_str());
    if (!dll) {
        dll = LoadLibraryA("D:\\Xeno-fixed\\Xeno-Fixed-master\\build\\Release\\net8.0-windows\\Xeno.dll");
    }
    if (!dll) {
        std::cout << "[test] FAIL: Xeno.dll not found next to test.exe\n";
        return 1;
    }
    auto init = (InitializeFn)GetProcAddress(dll, "Initialize");
    auto getClients = (GetClientsFn)GetProcAddress(dll, "GetClients");
    auto execute = (ExecuteFn)GetProcAddress(dll, "Execute");
    if (!init || !getClients || !execute) {
        std::cout << "[test] FAIL: exports missing\n";
        return 1;
    }

    primeLogOffset();
    init();
    std::cout << "[test] initialized, waiting for Roblox client...\n";

    std::string username;
    int pid = 0;
    for (int i = 0; i < 60; ++i) {
        Sleep(2000);
        ClientInfo* clients = getClients();
        if (clients && clients[0].ProcessID != 0 && clients[0].Username &&
            std::string(clients[0].Username) != "N/A" && clients[0].Username[0]) {
            username = clients[0].Username;
            pid = clients[0].ProcessID;
            break;
        }
        if (i % 5 == 4)
            std::cout << "[test] still waiting for attach (" << (i + 1) * 2 << "s)...\n";
    }
    if (username.empty()) {
        std::cout << "[test] FAIL: no attached client (open Roblox, join a game, keep test.exe running)\n";
        return 2;
    }
    std::cout << "[test] client: " << username << " pid=" << pid << "\n";
    Sleep(5000);

    const std::vector<std::string> expected = {
        "MISC isreadonly0=", "MISC isreadonly1=", "MISC isreadonly2=",
        "MISC rawmt=", "MISC setrawmt greeting=", "MISC getinfo ", "MISC getinfoC ",
        "MISC req status=", "MISC reqPost status=", "MISC httpget type=",
        "MISC identity=", "MISC lz4=", "MISC cloneref neq=", "MISC cloneref name=", "MISC conns n=",
        "MISC firesignal hits=", "MISC fireclick ok=", "MISC gamemt=",
    };

    std::vector<std::string> seen;
    for (int attempt = 1; attempt <= 24; ++attempt) {
        std::cout << "[test] execute attempt " << attempt << "...\n";
        const char* users[] = { username.c_str() };
        execute(kMiscScript, users, 1);
        Sleep(4000);

        HANDLE proc = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, (DWORD)pid);
        DWORD exitCode = 0;
        bool alive = proc && GetExitCodeProcess(proc, &exitCode) && exitCode == STILL_ACTIVE;
        if (proc) CloseHandle(proc);
        if (!alive) {
            std::cout << "[test] FAIL: Roblox process died after execute\n";
            return 3;
        }

        auto logPath = newestRobloxLog();
        seen = logPath.empty() ? std::vector<std::string>{} : scanMiscLines(logPath);
        bool allFound = true;
        for (const auto& marker : expected) {
            bool found = false;
            for (const auto& line : seen)
                if (line.find(marker) != std::string::npos) { found = true; break; }
            if (!found) allFound = false;
        }
        if (allFound)
            break;
        std::cout << "[test] bridge not ready yet, retrying in 5s...\n";
        Sleep(1000);
    }

    std::cout << "[test] --- MISC lines from Roblox log ---\n";
    for (const auto& line : seen) {
        const size_t at = line.find("MISC ");
        std::cout << "  " << (at == std::string::npos ? line : line.substr(at)) << "\n";
    }

    bool pass = true;
    auto check = [&](const char* marker, const char* want) {
        bool anyMarker = false;
        for (const auto& line : seen) {
            if (line.find(marker) != std::string::npos) {
                anyMarker = true;
                if (want == nullptr || line.find(want) != std::string::npos) {
                    std::cout << "[test] " << marker << " -> PASS\n";
                    return;
                }
            }
        }
        std::cout << "[test] " << marker << " -> FAIL (" << (anyMarker ? ("wanted substring: " + std::string(want)) : "not in log") << ")\n";
        pass = false;
    };
    check("MISC isreadonly0=", "isreadonly0=false");
    check("MISC isreadonly1=", "isreadonly1=true");
    check("MISC isreadonly2=", "isreadonly2=false");
    check("MISC rawmt=", "lock=locked!");
    check("MISC setrawmt greeting=", "greeting=hi42");
    check("MISC setrawmt greeting=", "lock2=newlock");
    check("MISC getinfo nups=", "nups=1");
    check("MISC getinfo nups=", "what=Lua");
    check("MISC getinfo nups=", "numparams=2");
    check("MISC getinfo nups=", "is_vararg=1");
    check("MISC getinfo nups=", "funcok=true");
    check("MISC getinfoC ", "what=C");
    check("MISC req status=", "status=200");
    check("MISC req status=", "success=true");
    check("MISC req status=", "hasBody=true");
    check("MISC reqPost status=", "bodyhas=true");
    check("MISC httpget type=", "type=function");
    check("MISC identity=", "->8");
    check("MISC lz4=", "lz4=Hello, world!");
    check("MISC cloneref neq=", "neq=true");
    check("MISC cloneref neq=", "cmp=true");
    check("MISC cloneref name=", "name=TestClone");
    check("MISC conns n=", "fn=true");
    check("MISC firesignal hits=", "hits=1");
    check("MISC fireclick ok=", "ok=true");
    check("MISC gamemt=", "gamemt=true");

    std::cout << "[test] " << (pass ? "ALL PASS" : "SOME FAILED") << "\n";
    return pass ? 0 : 2;
}
