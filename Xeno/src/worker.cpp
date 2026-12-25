#include <windows.h>
#include <objbase.h>

#include <psapi.h>
#include <regex>
#include <TlHelp32.h>
#include <fstream>
#include <mutex>

#include <xxhash.h>
#include <zstd.h>

#include "worker.hpp"
#include "injector.hpp"
#include "signer/signer_api.h"
#include "lz4/lz4.h"

#include <charconv>
#include <cmath>
#include <sstream>

#include "utils/resource.h"

#include "luacode.h"

#include <array>
#include <cstring>
#include <functional>
#include <limits>



std::vector<std::uintptr_t> functions::GetChildrenAddresses(std::uintptr_t address, HANDLE handle) {
    std::vector<std::uintptr_t> children;
    if (address == 0)
        return children;

    
    
    
    
    std::vector<std::uintptr_t> lastSnapshot;
    for (int attempt = 0; attempt < 10; ++attempt) {
        std::uintptr_t container = read_memory<std::uintptr_t>(address + offsets::Children, handle);
        if (container == 0)
            return children;

        std::uintptr_t begin = read_memory<std::uintptr_t>(container, handle);
        std::uintptr_t end = read_memory<std::uintptr_t>(container + offsets::ChildrenEnd, handle);
        if (begin == 0 || end < begin)
            continue;

        const std::uintptr_t bytes = end - begin;
        if (bytes % offsets::ChildrenStride != 0 || bytes / offsets::ChildrenStride > 0x4000)
            continue;

        const size_t count = static_cast<size_t>(bytes / offsets::ChildrenStride);
        std::vector<std::uintptr_t> entries(count * 2, 0);
        SIZE_T bytesRead = 0;
        if (count && (!ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(begin), entries.data(), bytes, &bytesRead) || bytesRead != bytes))
            continue;

        lastSnapshot.clear();
        lastSnapshot.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            std::uintptr_t child = entries[i * 2];
            if (child != 0)
                lastSnapshot.push_back(child);
        }

        if (read_memory<std::uintptr_t>(container, handle) != begin ||
            read_memory<std::uintptr_t>(container + offsets::ChildrenEnd, handle) != end ||
            read_memory<std::uintptr_t>(address + offsets::Children, handle) != container)
            continue;

        return lastSnapshot;
    }
    return lastSnapshot;
}





std::string functions::ReadRobloxString(std::uintptr_t address, HANDLE handle) {
    if (address == 0)
        return "";

    struct StringHeader {
        char storage[16];
        std::uint64_t length;
        std::uint64_t capacity;
    } header{};
    SIZE_T bytesRead = 0;
    if (!ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(address), &header, sizeof(header), &bytesRead) || bytesRead != sizeof(header))
        return "";
    if (header.length == 0 || header.length > 4096 || header.capacity < 15 || header.capacity < header.length)
        return "";

    std::uintptr_t dataAddress = address;
    if (header.capacity >= 16) {
        std::memcpy(&dataAddress, header.storage, sizeof(dataAddress));
        if (dataAddress == 0)
            return "";
    }

    std::string buffer(static_cast<size_t>(header.length), '\0');
    bytesRead = 0;
    if (!ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(dataAddress), buffer.data(), buffer.size(), &bytesRead) || bytesRead != buffer.size())
        return "";

    return buffer;
}

std::string Instance::GetBytecode() const {
    if (ClassName() != "LocalScript" && ClassName() != "ModuleScript")
        return "";

    std::uintptr_t embeddedSourceOffset = (ClassName() == "LocalScript") ? offsets::LocalScriptEmbedded : offsets::ModuleScriptEmbedded;
    std::uintptr_t embeddedPtr = read_memory<std::uintptr_t>(_Self + embeddedSourceOffset, handle);
    if (embeddedPtr == 0) return "";

    
    
    const std::uintptr_t stringObject = embeddedPtr + offsets::Bytecode;
    const std::uint64_t bytecodeSize = read_memory<std::uint64_t>(stringObject + 0x10, handle);
    const std::uint64_t capacity = read_memory<std::uint64_t>(stringObject + 0x18, handle);

    if (bytecodeSize == 0 || bytecodeSize > 10 * 1024 * 1024 || capacity < bytecodeSize) return "";

    std::uintptr_t bytecodePtr = stringObject;
    if (capacity > 0xf) {
        bytecodePtr = read_memory<std::uintptr_t>(stringObject, handle);
        if (bytecodePtr == 0) return "";
    }

    std::string bytecodeBuffer(static_cast<size_t>(bytecodeSize), '\0');
    SIZE_T bytesRead = 0;

    if (!ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(bytecodePtr), bytecodeBuffer.data(), bytecodeBuffer.size(), &bytesRead) || bytesRead != bytecodeBuffer.size())
        return "";

    
    static constexpr uint8_t holderHeader[8] = { 0x52, 0x7a, 0x10, 0x4a, 0x5b, 0x32, 0x09, 0xe0 };
    if (bytecodeBuffer.size() > sizeof(holderHeader) &&
        std::memcmp(bytecodeBuffer.data(), holderHeader, sizeof(holderHeader)) == 0)
        return bytecodeBuffer.substr(sizeof(holderHeader));

    
    std::string decoded = decompress(bytecodeBuffer);
    return decoded.empty() ? bytecodeBuffer : decoded;
}

static HMODULE getModule() {
    HMODULE hModule;
    GetModuleHandleEx(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
        (LPCTSTR)getModule,
        &hModule);
    return hModule;
}

static std::filesystem::path GetHandlePath(HANDLE processHandle) {
    char buffer[MAX_PATH];
    DWORD bufferSize = sizeof(buffer);

    if (QueryFullProcessImageNameA(processHandle, 0, buffer, &bufferSize)) {
        return std::filesystem::path(buffer);
    }

    return {};
}

static std::string generateGUID() {
    GUID guid;
    HRESULT result = CoCreateGuid(&guid);

    if (result != S_OK) {
        throw std::runtime_error("Failed to generate GUID");
    }

    char guidStr[39];
    snprintf(guidStr, sizeof(guidStr), "%08lX-%04X-%04X-%04X-%012llX", guid.Data1,
        guid.Data2, guid.Data3, (guid.Data4[0] << 8) | guid.Data4[1],
        ((static_cast<unsigned long long>(guid.Data4[2]) << 40) |
            (static_cast<unsigned long long>(guid.Data4[3]) << 32) |
            (static_cast<unsigned long long>(guid.Data4[4]) << 24) |
            (static_cast<unsigned long long>(guid.Data4[5]) << 16) |
            (static_cast<unsigned long long>(guid.Data4[6]) << 8) |
            static_cast<unsigned long long>(guid.Data4[7])));

    return std::string(guidStr);
}

static void replaceString(std::string& source, const std::string_view toReplace, const std::string_view replacement) {
    size_t pos = source.find(toReplace);

    if (pos != std::string::npos) {
        source.replace(pos, toReplace.length(), replacement);
    }
}

uintptr_t GetBase(DWORD pid) {
    MODULEENTRY32W entry = { sizeof(entry) };
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (snapshot == INVALID_HANDLE_VALUE) return 0;
    if (Module32FirstW(snapshot, &entry)) {
        do {
            if (_wcsicmp(entry.szModule, L"RobloxPlayerBeta.exe") == 0) {
                CloseHandle(snapshot);
                return reinterpret_cast<uintptr_t>(entry.modBaseAddr);
            }
        } while (Module32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return 0;
}

std::uintptr_t RBXClient::ModuleBase() const {
    if (m_moduleBase == 0)
        m_moduleBase = GetBase(PID);
    return m_moduleBase;
}

static bool rbPlausibleInstancePointer(std::uintptr_t address) {
    return address >= 0x10000 && address < 0x7fffffffffffULL && (address & 7) == 0;
}

static bool rbInstanceClassNameIs(HANDLE handle, std::uintptr_t instance, const char* className) {
    if (!rbPlausibleInstancePointer(instance))
        return false;
    const std::uintptr_t classDescriptor = read_memory<std::uintptr_t>(instance + offsets::ClassDescriptor, handle);
    if (!rbPlausibleInstancePointer(classDescriptor))
        return false;
    const std::uintptr_t nameObject = read_memory<std::uintptr_t>(classDescriptor + offsets::ClassName, handle);
    if (!rbPlausibleInstancePointer(nameObject))
        return false;
    return functions::ReadRobloxString(nameObject, handle) == className;
}

static std::uintptr_t rbNormalizeScriptContext(HANDLE handle, std::uintptr_t owner) {
    if (!owner)
        return 0;
    if (rbInstanceClassNameIs(handle, owner, "ScriptContext"))
        return owner;
    if (owner > offsets::InstanceFacet) {
        const std::uintptr_t candidate = owner - offsets::InstanceFacet;
        if (rbInstanceClassNameIs(handle, candidate, "ScriptContext"))
            return candidate;
    }
    return 0;
}

static std::uintptr_t rbFindScriptContextViaScheduler(HANDLE handle, std::uintptr_t base) {
    if (!base)
        return 0;
    const std::uintptr_t scheduler = read_memory<std::uintptr_t>(base + offsets::TaskScheduler, handle);
    if (!rbPlausibleInstancePointer(scheduler))
        return 0;
    const std::uintptr_t begin = read_memory<std::uintptr_t>(scheduler + offsets::JobsStart, handle);
    const std::uintptr_t end = read_memory<std::uintptr_t>(scheduler + offsets::JobsEnd, handle);
    if (begin == 0 || end <= begin || (end - begin) % 0x10 != 0 || (end - begin) / 0x10 > 0x10000)
        return 0;
    for (std::uintptr_t entry = begin; entry < end; entry += 0x10) {
        const std::uintptr_t job = read_memory<std::uintptr_t>(entry, handle);
        if (!rbPlausibleInstancePointer(job))
            continue;
        bool isScriptJob = false;
        for (std::uint64_t field : { offsets::JobName, offsets::JobTypeName }) {
            if (functions::ReadRobloxString(job + field, handle).find("WaitingHybridScriptsJob") != std::string::npos) {
                isScriptJob = true;
                break;
            }
        }
        if (!isScriptJob)
            continue;
        const std::uintptr_t owner = read_memory<std::uintptr_t>(job + offsets::JobScriptContext, handle);
        if (std::uintptr_t scriptContext = rbNormalizeScriptContext(handle, owner))
            return scriptContext;
    }
    return 0;
}

bool RBXClient::DataModelMatches(std::uintptr_t dataModel) const {
    if (dataModel == 0)
        return false;
    if (m_dataModel != 0 && dataModel == m_dataModel)
        return rbInstanceClassNameIs(handle, dataModel, "DataModel");
    if (m_fakeDataModel == 0 || m_fakeToRealField == 0)
        return false;
    const std::uintptr_t base = ModuleBase();
    if (base == 0)
        return false;
    if (m_fakeDataModelSlot != 0 &&
        read_memory<std::uintptr_t>(base + m_fakeDataModelSlot, handle) != m_fakeDataModel)
        return false;
    return read_memory<std::uintptr_t>(m_fakeDataModel + m_fakeToRealField, handle) == dataModel;
}

std::uintptr_t RBXClient::FetchDataModel() const {
    const std::uintptr_t base = ModuleBase();
    if (base == 0) {
        std::cerr << "Could not read RobloxPlayerBeta.exe base\n";
        return 0;
    }

    auto tryFakeSlot = [&](std::uint64_t slot) -> std::uintptr_t {
        const std::uintptr_t fake = read_memory<std::uintptr_t>(base + slot, handle);
        if (!rbPlausibleInstancePointer(fake))
            return 0;
        for (std::uint64_t field : { offsets::FakeToRealDatamodel, offsets::FakeToRealDatamodelEclipse }) {
            const std::uintptr_t real = read_memory<std::uintptr_t>(fake + field, handle);
            if (!rbPlausibleInstancePointer(real) || !rbInstanceClassNameIs(handle, real, "DataModel"))
                continue;
            if (read_memory<std::uintptr_t>(base + slot, handle) != fake ||
                read_memory<std::uintptr_t>(fake + field, handle) != real)
                continue;
            m_fakeDataModel = fake;
            m_fakeToRealField = field;
            m_fakeDataModelSlot = slot;
            m_dataModel = real;
            return real;
        }
        return 0;
    };

    for (std::uint64_t slot : { std::uint64_t(offsets::FakeDatamodelPointer), std::uint64_t(offsets::FakeDatamodelPointerLegacy) }) {
        if (std::uintptr_t real = tryFakeSlot(slot))
            return real;
    }

    
    for (std::int64_t delta = -0x4000; delta <= 0x4000; delta += 8) {
        if (delta == 0)
            continue;
        const std::uint64_t slot = static_cast<std::uint64_t>(static_cast<std::int64_t>(offsets::FakeDatamodelPointer) + delta);
        if (std::uintptr_t real = tryFakeSlot(slot))
            return real;
    }

    
    if (std::uintptr_t scriptContext = rbFindScriptContextViaScheduler(handle, base)) {
        m_scriptContext = scriptContext;
        std::uintptr_t current = read_memory<std::uintptr_t>(scriptContext + offsets::Parent, handle);
        for (int depth = 0; depth < 16 && rbPlausibleInstancePointer(current); ++depth) {
            if (rbInstanceClassNameIs(handle, current, "DataModel")) {
                m_dataModel = current;
                return current;
            }
            const std::uintptr_t parent = read_memory<std::uintptr_t>(current + offsets::Parent, handle);
            if (parent == current)
                break;
            current = parent;
        }
    }

    if (m_dataModel != 0 && rbInstanceClassNameIs(handle, m_dataModel, "DataModel"))
        return m_dataModel;

    std::cerr << "Could not fetch DataModel (fake slots and scheduler fallback failed)\n";
    return 0;
}

std::uintptr_t RBXClient::GetScriptContext() const {
    if (m_scriptContext != 0 && rbInstanceClassNameIs(handle, m_scriptContext, "ScriptContext"))
        return m_scriptContext;

    const std::uintptr_t base = ModuleBase();
    const std::uintptr_t dataModel = FetchDataModel();
    if (dataModel != 0) {
        Instance model(dataModel, handle);
        for (const char* name : { "Script Context", "ScriptContext" }) {
            if (std::uintptr_t child = model.FindFirstChildAddress(name)) {
                if (rbInstanceClassNameIs(handle, child, "ScriptContext")) {
                    m_scriptContext = child;
                    return child;
                }
            }
        }
        if (std::uintptr_t child = model.FindFirstChildOfClassAddress("ScriptContext")) {
            m_scriptContext = child;
            return child;
        }
    }

    
    if (std::uintptr_t scriptContext = rbFindScriptContextViaScheduler(handle, base)) {
        m_scriptContext = scriptContext;
        return scriptContext;
    }

    std::cerr << "ScriptContext not found in DataModel children or scheduler jobs\n";
    return 0;
}

bool RBXClient::PatchRequireBypass() const {
    const std::uintptr_t scriptContext = GetScriptContext();
    if (scriptContext == 0)
        return false;
    return write_memory<BYTE>(scriptContext + offsets::RequireBypass, 1, handle);
}




bool RBXClient::PatchDmTrackingCapabilities() const {
    const std::uintptr_t base = ModuleBase();
    if (base == 0 || handle == nullptr)
        return false;
    const std::uintptr_t address = base + offsets::ClientApplyDmTrackingCapabilities;
    std::uint64_t zero = 0;
    SIZE_T written = 0;
    
    
    if (NtWriteVirtualMemory(handle, reinterpret_cast<PVOID>(address), &zero, sizeof(zero), &written) != 0 || written != sizeof(zero)) {
        DWORD oldProtection = 0;
        if (!VirtualProtectEx(handle, reinterpret_cast<LPVOID>(address), sizeof(zero), PAGE_READWRITE, &oldProtection))
            return false;
        written = 0;
        if (NtWriteVirtualMemory(handle, reinterpret_cast<PVOID>(address), &zero, sizeof(zero), &written) != 0 || written != sizeof(zero))
            return false;
        DWORD ignored = 0;
        VirtualProtectEx(handle, reinterpret_cast<LPVOID>(address), sizeof(zero), oldProtection, &ignored);
    }
    return read_memory<std::uint64_t>(address, handle) == 0;
}



bool RBXClient::ExtendScriptTimeout() const {
    const std::uintptr_t base = ModuleBase();
    if (base == 0 || handle == nullptr)
        return false;
    const std::int32_t extended = 900000;
    for (const std::uint64_t relative : { std::uint64_t(offsets::ClientScriptTimeoutValueMsec), std::uint64_t(offsets::ClientScriptTimeoutValueMsecLegacy) }) {
        const std::uintptr_t address = base + relative;
        std::int32_t current = 0;
        SIZE_T got = 0;
        if (!ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(address), &current, sizeof(current), &got) || got != sizeof(current))
            continue;
        
        if (current <= 0 || current > 3600000)
            continue;
        if (current >= extended)
            return true;
        SIZE_T written = 0;
        if (NtWriteVirtualMemory(handle, reinterpret_cast<PVOID>(address), const_cast<std::int32_t*>(&extended), sizeof(extended), &written) != 0 || written != sizeof(extended)) {
            DWORD oldProtection = 0;
            if (!VirtualProtectEx(handle, reinterpret_cast<LPVOID>(address), sizeof(extended), PAGE_READWRITE, &oldProtection))
                continue;
            written = 0;
            const bool ok = NtWriteVirtualMemory(handle, reinterpret_cast<PVOID>(address), const_cast<std::int32_t*>(&extended), sizeof(extended), &written) == 0 && written == sizeof(extended);
            DWORD ignored = 0;
            VirtualProtectEx(handle, reinterpret_cast<LPVOID>(address), sizeof(extended), oldProtection, &ignored);
            if (!ok)
                continue;
        }
        std::int32_t verify = 0;
        SIZE_T readBack = 0;
        if (ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(address), &verify, sizeof(verify), &readBack) && readBack == sizeof(verify) && verify == extended) {
            std::cout << "[+] ClientScriptTimeoutValueMsec = " << current << " ms -> " << extended << " ms\n";
            return true;
        }
    }
    
    return false;
}

bool PatchDmTrackingCapabilitiesForProcess(DWORD processID) {
    const std::uintptr_t base = GetBase(processID);
    if (base == 0)
        return false;
    HANDLE process = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, processID);
    if (process == nullptr)
        return false;

    const std::uintptr_t address = base + offsets::ClientApplyDmTrackingCapabilities;
    std::uint64_t zero = 0;
    std::uint64_t verify = 1;
    SIZE_T written = 0;
    SIZE_T read = 0;
    bool ok = WriteProcessMemory(process, reinterpret_cast<LPVOID>(address), &zero, sizeof(zero), &written) &&
        written == sizeof(zero) &&
        ReadProcessMemory(process, reinterpret_cast<LPCVOID>(address), &verify, sizeof(verify), &read) &&
        read == sizeof(verify) && verify == 0;
    if (!ok) {
        DWORD oldProtection = 0;
        if (VirtualProtectEx(process, reinterpret_cast<LPVOID>(address), sizeof(zero), PAGE_READWRITE, &oldProtection)) {
            written = 0;
            verify = 1;
            read = 0;
            ok = WriteProcessMemory(process, reinterpret_cast<LPVOID>(address), &zero, sizeof(zero), &written) &&
                written == sizeof(zero) &&
                ReadProcessMemory(process, reinterpret_cast<LPCVOID>(address), &verify, sizeof(verify), &read) &&
                read == sizeof(verify) && verify == 0;
            DWORD ignored = 0;
            VirtualProtectEx(process, reinterpret_cast<LPVOID>(address), sizeof(zero), oldProtection, &ignored);
        }
    }
    CloseHandle(process);
    return ok;
}

std::uintptr_t RBXClient::GetLuaStateForInstance() const {
    if (m_luaState != 0)
        return m_luaState;

    const std::uintptr_t base = ModuleBase();
    const std::uintptr_t scriptContext = GetScriptContext();
    if (base == 0 || scriptContext == 0 || handle == nullptr)
        return 0;

    if (!m_injector)
        m_injector = std::make_unique<RemoteInjector>();
    if (!m_injector->ready() && !m_injector->initialize(handle, base)) {
        std::cerr << "[-] GetLuaStateForInstance: injector not ready\n";
        return 0;
    }

    
    
    constexpr uint64_t pending = 0xFEEEFEEEFEEEFEEE;
    struct StateArguments {
        uint64_t identity[2]{ 2, 0 };
        uint64_t script[2]{};
        uint64_t result = pending;
    };
    const StateArguments arguments{};
    const uintptr_t remote = m_injector->alloc_remote(sizeof(arguments), PAGE_READWRITE);
    if (!remote)
        return 0;
    if (!m_injector->write_remote(remote, &arguments, sizeof(arguments))) {
        m_injector->free_remote(remote);
        return 0;
    }

    const uintptr_t resultSlot = remote + offsetof(StateArguments, result);

    std::vector<uint8_t> code;
    auto bytes = [&](std::initializer_list<uint8_t> ops) { code.insert(code.end(), ops); };
    auto qword = [&](uintptr_t value) { for (int i = 0; i < 8; ++i) code.push_back(uint8_t(value >> (i * 8))); };
    bytes({ 0x48, 0x83, 0xEC, 0x28 });
    bytes({ 0x48, 0xB8 }); qword(base + offsets::GetLuaStateForInstance);
    bytes({ 0x48, 0xB9 }); qword(scriptContext);
    bytes({ 0x48, 0xBA }); qword(remote + offsetof(StateArguments, identity));
    bytes({ 0x49, 0xB8 }); qword(remote + offsetof(StateArguments, script));
    bytes({ 0x49, 0xB9 }); qword(0);
    bytes({ 0xFF, 0xD0 }); 
    bytes({ 0x48, 0xA3 }); qword(resultSlot);
    bytes({ 0x48, 0x83, 0xC4, 0x28 });
    bytes({ 0xC3 });

    if (!m_injector->fire(code)) {
        m_injector->free_remote(remote);
        return 0;
    }

    uint64_t result = pending;
    for (int attempt = 0; attempt < 400; ++attempt) {
        if (m_injector->read_remote(resultSlot, &result, sizeof(result)) && result != pending) {
            m_injector->free_remote(remote);
            break;
        }
        Sleep(5);
    }
    if (result == pending) {
        std::cerr << "[-] GetLuaStateForInstance: callback did not finish; stopped further calls\n";
        m_injector->disable();
        m_injector->free_remote(remote);
        return 0;
    }

    const uintptr_t candidate = static_cast<uintptr_t>(result);
    
    const uintptr_t top = read_memory<std::uintptr_t>(candidate + offsets::LuaTop, handle);
    const uintptr_t globalsTable = read_memory<std::uintptr_t>(candidate + offsets::LuaGt, handle);
    if (top < 0x10000 || (top & 7) || globalsTable < 0x10000 || (globalsTable & 7)) {
        std::cerr << "[-] GetLuaStateForInstance returned an invalid stack or globals table\n";
        return 0;
    }

    m_luaState = candidate;
    std::cout << "[+] lua state resolved by GetLuaStateForInstance (0x" << std::hex << candidate << std::dec << ")\n";
    return candidate;
}

RBXClient::RBXClient(DWORD processID) :
    handle(OpenProcess(PROCESS_ALL_ACCESS, TRUE, processID)),
    PID(processID)
{
    if (handle == NULL) {
        std::cerr << "[!] Failed to open process " << processID << ": " << GetLastError() << "\n";
        return;
    }

    ClientDir = GetHandlePath(handle).parent_path();
    GUID = generateGUID();
    Version = ClientDir.filename().string();

    
    
    bool dmFlagPatched = false;
    for (int attempt = 0; attempt < 100 && !dmFlagPatched; ++attempt) {
        dmFlagPatched = PatchDmTrackingCapabilities();
        if (!dmFlagPatched)
            Sleep(50);
    }
    if (dmFlagPatched)
        std::cout << "[+] ClientApplyDmTrackingCapabilities disabled (0)\n";
    else
        std::cerr << "[!] Could not disable ClientApplyDmTrackingCapabilities FFlag\n";

    ExtendScriptTimeout();

    PROCESS_MEMORY_COUNTERS memory_counter;
    K32GetProcessMemoryInfo(handle, &memory_counter, sizeof(memory_counter));
    DWORD startTime = GetTickCount();
    while (memory_counter.WorkingSetSize < 150'000'000 && GetTickCount() - startTime < 5000) {
        K32GetProcessMemoryInfo(handle, &memory_counter, sizeof(memory_counter));
        Sleep(50);
    }

    HWND clientHWND = GetHWNDFromPID(GetProcessId(handle));
    startTime = GetTickCount();
    while (!clientHWND && GetTickCount() - startTime < 5000) {
        clientHWND = GetHWNDFromPID(GetProcessId(handle));
        std::cout << "Waiting for Client HWND\n";
        Sleep(50);
    }
    Sleep(500); 

    std::uintptr_t dataModelAddress = FetchDataModel();
    if (dataModelAddress == 0) {
        std::cerr << "[!] Failed to fetch datamodel\n";
        return;
    }
    Instance DataModel(dataModelAddress, handle);

    std::uintptr_t LocalPlayerAddr = 0;
    startTime = GetTickCount();
    while (LocalPlayerAddr == 0 && GetTickCount() - startTime < 5000) {
        LocalPlayerAddr = read_memory<std::uintptr_t>(
            DataModel.FindFirstChildOfClassAddress("Players") + offsets::LocalPlayer,
            handle
        );
        Sleep(50);
    }
    if (LocalPlayerAddr == 0) {
        std::cerr << "[!] Failed to fetch LocalPlayer\n";
        return;
    }

    Instance LocalPlayer(LocalPlayerAddr, handle);

    
    Username = LocalPlayer.Name();
    startTime = GetTickCount();
    while ((Username == "Player" || Username.empty()) && GetTickCount() - startTime < 5000) {
        Username = LocalPlayer.Name();
        Sleep(50);
    }

    if (Username.empty())
        Username = "Unknown";

    
    auto CoreGui = DataModel.FindFirstChild("CoreGui");
    if (!CoreGui) {
        std::cerr << "[!] Game->CoreGui not found\n";
        return;
    }

    auto RobloxGui = CoreGui->FindFirstChild("RobloxGui");
    if (!RobloxGui) {
        std::cerr << "[!] CoreGui->RobloxGui not found\n";
        return;
    }
    auto Modules = RobloxGui->FindFirstChild("Modules");
    if (!Modules) {
        std::cerr << "[!] RobloxGui->Modules not found\n";
        return;
    }

    std::unique_ptr<Instance> PatchScript = nullptr;
    {
        auto PlayerList = Modules->FindFirstChild("PlayerList");
        if (!PlayerList) {
            std::cerr << "[!] Modules->PlayerList not found\n";
            return;
        }

        PatchScript = PlayerList->FindFirstChild("PlayerListManager");
    }

    if (!PatchScript) {
        std::cerr << "[!] Patch Script was not found\n";
        return;
    }

    std::string clientScript;
    {
        HMODULE module = getModule();
        if (!module) {
            std::cerr << "[!] Could not get module handle: " << GetLastError() << "\n";
            return;
        }
        HRSRC resource = FindResource(module, MAKEINTRESOURCE(SCRIPT), MAKEINTRESOURCE(LUAFILE));
        if (!resource) {
            std::cerr << "[!] Could not get the client.lua resource\n";
            return;
        }

        HGLOBAL data = LoadResource(module, resource);
        if (!data) {
            std::cerr << "[!] Could not get the could load resource\n";
            return;
        }

        DWORD size = SizeofResource(module, resource);
        char* finalData = static_cast<char*>(LockResource(data));

        clientScript.assign(finalData, size);
    }

    replaceString(clientScript, "%XENO_UNIQUE_ID%", GUID);
    replaceString(clientScript, "%XENO_VERSION%", Xeno_Version);

    

    if (DataModel.Name() == "LuaApp") { 
        
        return;
    }

    auto RobloxReplicatedStorage = DataModel.FindFirstChildOfClass("RobloxReplicatedStorage");
    if (RobloxReplicatedStorage->FindFirstChild("Xeno")) {
        std::cerr << "[!] Client '" << Username << "' is already attached\n";
        
        
        return;
    }

    std::lock_guard<std::mutex> lock(clientsMtx);

    if (!RobloxGui->FindFirstChild("DropDownFullscreenFrame")) { 
        std::cout << "Waiting for " + Username + " to join the game\n";
        RobloxGui->WaitForChildAddress("DropDownFullscreenFrame");
        if (DataModel.Name() == "App") { 
            
            return;
        }
        std::cout << "Joined, Waiting 2.5 seconds for " + Username + " to load\n";
        Sleep(2500);
    }

    std::unique_ptr<Instance> Jest = nullptr;
    {
        auto CorePackages = DataModel.FindFirstChild("CorePackages");
        if (!CorePackages) {
            return;
        }

        auto Packages = CorePackages->FindFirstChild("Packages");
        if (!Packages) {
            return;
        }

        auto Index = Packages->FindFirstChild("_Index");
        if (!Index) {
            return;
        }

        auto CollisionMatchers2D_1 = Index->FindFirstChild("CollisionMatchers2D");
        if (!CollisionMatchers2D_1) {
            return;
        }

        auto CollisionMatchers2D_2 = CollisionMatchers2D_1->FindFirstChild("CollisionMatchers2D");
        if (!CollisionMatchers2D_2) {
            return;
        }

        Jest = CollisionMatchers2D_2->FindFirstChild("Jest");
    }

    
    
    
    m_moduleBase = GetBase(processID);
    if (!PatchRequireBypass())
        std::cerr << "[!] Could not patch require bypass (ScriptContext+0xB58)\n";
    if (GetLuaStateForInstance() == 0)
        std::cerr << "[!] Could not resolve lua_State via GetLuaStateForInstance; continuing with module execution\n";

    auto waitForBridge = [&]() -> bool {
        const ULONGLONG deadline = GetTickCount64() + 15000;
        while (GetTickCount64() < deadline) {
            auto rrs = DataModel.FindFirstChildOfClass("RobloxReplicatedStorage");
            if (rrs && rrs->FindFirstChild("Xeno"))
                return true;
            Sleep(200);
        }
        return false;
    };

    
    
    bool bootstrapped = false;
    if (m_luaState != 0 && BootstrapViaLuaVm(clientScript)) {
        bootstrapped = waitForBridge();
        if (bootstrapped)
            std::cerr << "[+] Xeno bridge folder detected after luavm_load bootstrap\n";
        else
            std::cerr << "[!] luavm_load ran but Xeno folder did not appear within 15s\n";
    }

    if (!bootstrapped) {
        std::cerr << "[!] falling back to Jest swap + ESC injection\n";
        
        write_memory<std::uintptr_t>(PatchScript->Self() + offsets::This, Jest->Self(), handle);

        
        
        
        
        if (!Jest->SetBytecode(Compile(clientScript), true, 20000))
            std::cerr << "[!] Jest SetBytecode (client.lua injection) failed\n";
        else
            std::cerr << "[+] client.lua bytecode written into Jest holder\n";

        HWND old = GetForegroundWindow();
        while (GetForegroundWindow() != clientHWND) {
            SetForegroundWindow(clientHWND);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        keybd_event(VK_ESCAPE, MapVirtualKey(VK_ESCAPE, 0), KEYEVENTF_SCANCODE, 0);
        keybd_event(VK_ESCAPE, MapVirtualKey(VK_ESCAPE, 0), KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP, 0);
        Sleep(100);
        if (old != nullptr)
            SetForegroundWindow(old);

        if (waitForBridge())
            std::cerr << "[+] Xeno bridge folder detected in RobloxReplicatedStorage\n";
        else
            std::cerr << "[!] Xeno folder did not appear within 15s after ESC (reload did not consume Jest bytecode)\n";

        write_memory<std::uintptr_t>(PatchScript->Self() + offsets::This, PatchScript->Self(), handle);
    }

    if (Username == "Unknown") { 
        std::uintptr_t newLocalPlayerAddr = read_memory<std::uintptr_t>(DataModel.FindFirstChildOfClassAddress("Players") + offsets::LocalPlayer, handle);
        Instance newLocalPlayer = Instance(newLocalPlayerAddr, handle);
        Username = newLocalPlayer.Name();
        if (Username == "")
            Username = "Unknown";
    }
}






static void markModuleSentinel(std::uintptr_t self, HANDLE handle)
{
    const std::uintptr_t namePtr = read_memory<std::uintptr_t>(self + offsets::Name, handle);
    if (namePtr == 0)
        return;
    const std::uint64_t len = read_memory<std::uint64_t>(namePtr + 0x10, handle);
    const std::uint64_t cap = read_memory<std::uint64_t>(namePtr + 0x18, handle);
    if (len < 8)
        return;
    const std::uintptr_t data = cap < 16 ? namePtr : read_memory<std::uintptr_t>(namePtr, handle);
    if (data == 0)
        return;
    
    
    static constexpr char sentinel[8] = { 'X', 'E', 'N', 'O', 'E', 'X', 'E', 'C' };
    SIZE_T written = 0;
    if (NtWriteVirtualMemory(handle, reinterpret_cast<PVOID>(data), const_cast<char*>(sentinel), sizeof(sentinel), &written) != 0 || written != sizeof(sentinel)) {
        std::cerr << "[module] sentinel write failed\n";
        return;
    }
    const std::string verify = functions::ReadRobloxString(namePtr, handle);
    std::cerr << "[module] sentinel-tagged at 0x" << std::hex << self << std::dec
              << " name now '" << verify.substr(0, 44) << "'\n";
}

void RBXClient::execute(const std::string& source) const {
    PatchDmTrackingCapabilities();
    PatchRequireBypass();

    
    
    
    
    if (m_luaState != 0 || GetLuaStateForInstance() != 0) {
        
        
        
        std::uintptr_t envTable = 0;
        for (int attempt = 0; attempt < 100 && envTable == 0; ++attempt) {
            envTable = ResolveXenoEnv();
            if (envTable == 0)
                Sleep(100);
        }
        if (envTable == 0)
            std::cerr << "[execute] Xeno env not ready yet, executing without env swap\n";
        if (ExecuteViaLuaVm(source, "@XenoExecute", envTable)) {
            std::cerr << "[execute] ran via luavm_load (" << source.size() << " bytes)\n";
            return;
        }
        std::cerr << "[execute] luavm_load path failed, falling back to module path\n";
    }

    std::uintptr_t dataModelAddr = FetchDataModel();
    if (!dataModelAddr) {
        std::cerr << "[execute] DataModel not resolved\n";
        return;
    }

    Instance DataModel(dataModelAddr, handle);

    auto ReplicatedStorage = DataModel.FindFirstChildOfClass("RobloxReplicatedStorage");
    if (!ReplicatedStorage) {
        std::cerr << "[execute] RobloxReplicatedStorage not found (attach/client.lua not injected?)\n";
        return;
    }
    auto xenoFolder = ReplicatedStorage->FindFirstChild("Xeno");
    if (!xenoFolder) {
        std::cerr << "[execute] Xeno folder not found (attach did not complete)\n";
        return;
    }
    auto xenoScripts = xenoFolder->FindFirstChild("Scripts");
    if (!xenoScripts) {
        std::cerr << "[execute] Xeno/Scripts folder not found\n";
        return;
    }
    
    
    
    
    std::unique_ptr<Instance> moduleScript;
    for (int attempt = 0; attempt < 100 && !moduleScript; ++attempt) {
        auto children = xenoScripts->GetChildrenAddresses();
        for (auto it = children.rbegin(); it != children.rend(); ++it) {
            Instance candidate(*it, handle);
            if (candidate.ClassName() == "ModuleScript") {
                moduleScript = std::make_unique<Instance>(*it, handle);
                break;
            }
        }
        if (!moduleScript)
            Sleep(100);
    }
    if (!moduleScript) {
        std::cerr << "[execute] no ModuleScript under Xeno/Scripts after 10s (children="
                  << xenoScripts->GetChildrenAddresses().size() << ")\n";
        return;
    }

    std::string compiledBytecode = Compile(
        "return {['x e n o']=function(...)"
        "do local function s(i,v)getfenv(debug.info(0,'f'))[i]=v;"
        "getfenv(debug.info(1,'f'))[i]=v;end;"
        "for i,v in pairs(getfenv(debug.info(1,'f')))do s(i,v)end;"
        "local g=getgenv and getgenv()or{};local m=getmetatable(g);"
        "if type(m)~='table' then m={} end;"
        "m.__newindex=function(t,i,v)rawset(t,i,v)s(i,v)end;setmetatable(g,m)end;"
        + source + "\nend}"
    );

    if (compiledBytecode.empty()) {
        std::cerr << "[execute] compile produced no bytecode\n";
        return;
    }

    if (!moduleScript->SetBytecode(compiledBytecode, true, 5000)) {
        std::cerr << "[execute] SetBytecode failed\n";
        return;
    }
    moduleScript->UnlockModule();
    markModuleSentinel(moduleScript->Self(), handle);
    std::cerr << "[execute] bytecode written (" << compiledBytecode.size() << " bytes) + module unlocked\n";
}


bool RBXClient::loadstring(const std::string& source, const std::string& script_name, const std::string& chunk_name) const {
    std::uintptr_t dataModel_Address = FetchDataModel();

    Instance DataModel(dataModel_Address, handle);
    auto RobloxReplicatedStorage = DataModel.FindFirstChildOfClass("RobloxReplicatedStorage");
    if (!RobloxReplicatedStorage)
        return false;

    auto xenoFolder = RobloxReplicatedStorage->FindFirstChild("Xeno");
    if (!xenoFolder)
        return false;

    std::unique_ptr<Instance> cloned_module;
    for (int attempt = 0; attempt < 20 && !cloned_module; ++attempt) {
        cloned_module = xenoFolder->FindFirstChild(script_name);
        if (!cloned_module)
            Sleep(50);
    }
    if (!cloned_module) {
        std::cerr << "[loadstring] clone '" << script_name << "' not found under Xeno folder\n";
        return false;
    }

    const std::string payload = Compile("return{[ [[" + chunk_name + "]] ]=function(...)do local function s(i, v)getfenv(debug.info(0, 'f'))[i] = v;getfenv(debug.info(1, 'f'))[i] = v;end;for i,v in pairs(getfenv(debug.info(1,'f')))do s(i, v)end;local g=getgenv and getgenv()or{};local m=getmetatable(g);if type(m)~='table' then m={} end;m.__newindex=function(t,i,v)rawset(t,i,v)s(i,v)end;setmetatable(g,m)end;" + source + "\nend}");
    if (payload.empty()) {
        std::cerr << "[loadstring] compile produced no bytecode for '" << chunk_name << "'\n";
        return false;
    }
    if (!cloned_module->SetBytecode(payload, true, 5000)) {
        std::cerr << "[loadstring] SetBytecode failed for '" << chunk_name << "'\n";
        return false;
    }

    cloned_module->UnlockModule();
    markModuleSentinel(cloned_module->Self(), handle);
    std::cerr << "[loadstring] tagged '" << chunk_name << "' (" << payload.size() << " bytes)\n";

    return true;
}

std::uintptr_t RBXClient::GetObjectValuePtr(const std::string_view objectval_name) const
{
    std::uintptr_t dataModel_Address = FetchDataModel();

    if (dataModel_Address == 0)
        return 0;

    Instance DataModel(dataModel_Address, handle);
    auto RobloxReplicatedStorage = DataModel.FindFirstChildOfClass("RobloxReplicatedStorage");
    if (!RobloxReplicatedStorage)
        return 0;

    auto xenoFolder = RobloxReplicatedStorage->FindFirstChild("Xeno");
    if (!xenoFolder)
        return 0;

    auto objectValContainer = xenoFolder->FindFirstChild("Instance Pointers");
    if (!objectValContainer)
        return 0;

    std::uintptr_t objectValue = objectValContainer->FindFirstChildAddress(objectval_name);
    if (objectValue == 0)
        return 0;

    return read_memory<std::uintptr_t>(objectValue + offsets::ObjectValue, handle);
}

std::vector<DWORD> GetProcessIDsByName(const std::wstring_view processName) {
    std::vector<DWORD> processIDs;

    HANDLE snapShot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, NULL);
    if (snapShot == INVALID_HANDLE_VALUE)
        return processIDs;

    PROCESSENTRY32W entry = { sizeof(PROCESSENTRY32W) };

    if (Process32FirstW(snapShot, &entry)) {
        if (_wcsicmp(processName.data(), entry.szExeFile) == 0) {
            processIDs.push_back(entry.th32ProcessID);
        }
        while (Process32NextW(snapShot, &entry)) {
            if (_wcsicmp(processName.data(), entry.szExeFile) == 0) {
                processIDs.push_back(entry.th32ProcessID);
            }
        }
    }

    CloseHandle(snapShot);
    return processIDs;
}





std::string compress(const std::string_view bytecode)
{
    const size_t dataSize = bytecode.size();
    const size_t maxSize = ZSTD_compressBound(dataSize);
    std::vector<char> buffer(maxSize + 8);

    memcpy(buffer.data(), "RSB1", 4);
    memcpy(buffer.data() + 4, &dataSize, sizeof(dataSize));

    const size_t compressedSize = ZSTD_compress(buffer.data() + 8, maxSize, bytecode.data(), dataSize, ZSTD_maxCLevel());
    if (ZSTD_isError(compressedSize))
        return "";

    const size_t totalSize = compressedSize + 8;
    const uint32_t key = XXH32(buffer.data(), totalSize, 42);
    const uint8_t* keyBytes = reinterpret_cast<const uint8_t*>(&key);

    for (size_t i = 0; i < totalSize; ++i)
        buffer[i] ^= static_cast<char>(keyBytes[i % 4] + i * 41);

    return std::string(buffer.data(), totalSize);
}




std::string decompress(const std::string_view compressed) {
    constexpr size_t maxBytecodeSize = 10 * 1024 * 1024;
    if (compressed.size() < 8 || compressed.size() > maxBytecodeSize)
        return "";

    constexpr uint8_t magic[] = { 'R', 'S', 'B', '1' };
    std::array<uint8_t, 4> key{};
    for (size_t index = 0; index < key.size(); ++index)
        key[index] = static_cast<uint8_t>((static_cast<uint8_t>(compressed[index]) ^ magic[index]) - index * 41);

    std::string decoded(compressed);
    for (size_t index = 0; index < decoded.size(); ++index)
        decoded[index] = static_cast<char>(static_cast<uint8_t>(decoded[index]) ^ static_cast<uint8_t>(key[index & 3] + index * 41));

    uint32_t expectedHash = 0;
    std::memcpy(&expectedHash, key.data(), sizeof(expectedHash));
    if (std::memcmp(decoded.data(), magic, sizeof(magic)) != 0 || XXH32(decoded.data(), decoded.size(), 42) != expectedHash)
        return "";

    uint32_t expectedSize = 0;
    std::memcpy(&expectedSize, decoded.data() + 4, sizeof(expectedSize));
    if (expectedSize == 0 || expectedSize > maxBytecodeSize)
        return "";

    std::string bytecode(expectedSize, '\0');
    const size_t size = ZSTD_decompress(bytecode.data(), bytecode.size(), decoded.data() + 8, decoded.size() - 8);
    if (ZSTD_isError(size) || size != expectedSize)
        return "";

    return bytecode;
}



static Luau::CompileOptions make_compile_options(bool resolveHttpGet = true)
{
    static const char* commonGlobals[] = { "Game", "Workspace", "game", "plugin", "script", "shared", "workspace", "_G", "_ENV", nullptr };
    Luau::CompileOptions options;
    options.debugLevel = 2;
    options.optimizationLevel = 2;
    options.mutableGlobals = commonGlobals;
    options.vectorLib = "Vector3";
    options.vectorCtor = "new";
    options.vectorType = "Vector3";
    
    
    
    
    if (resolveHttpGet)
        options.httpGetResolver = "__xeno_http_index";
    return options;
}

bool InitializeSigner()
{
    static std::once_flag once;
    static bool ready = false;

    std::call_once(once, [&]() {
        
        
        
        std::vector<std::filesystem::path> candidates;
        if (HMODULE module = getModule()) {
            char dllPath[MAX_PATH];
            if (GetModuleFileNameA(module, dllPath, sizeof(dllPath)))
                candidates.push_back(std::filesystem::path(dllPath).parent_path() / "tables");
        }
        {
            char exePath[MAX_PATH];
            if (GetModuleFileNameA(nullptr, exePath, sizeof(exePath)))
                candidates.push_back(std::filesystem::path(exePath).parent_path() / "tables");
        }
        candidates.push_back(std::filesystem::current_path() / "tables");

        for (const auto& dir : candidates) {
            std::error_code ec;
            if (!std::filesystem::is_regular_file(dir / "signature-constant.bin", ec))
                continue;
            if (signer->initialize(dir)) {
                std::cout << "[+] bytecode signer initialized from " << dir << "\n";
                ready = true;
                return;
            }
            std::cerr << "[-] bytecode signer init failed at " << dir << ": " << signer->last_error() << "\n";
        }
        std::cerr << "[-] bytecode signer tables not found (expected signature-*.bin next to Xeno.dll)\n";
    });

    return ready;
}

std::string compilable(const std::string& source, bool returnBytecode) {
    static bytecode_encoder_t encoder = bytecode_encoder_t();
    std::string bytecode = Luau::compile(source, make_compile_options(), {}, &encoder);
    if (bytecode.empty() || bytecode[0] == '\0') {
        if (!bytecode.empty())
            bytecode.erase(std::remove(bytecode.begin(), bytecode.end(), '\0'), bytecode.end());
        return bytecode;
    }
    if (returnBytecode) {
        return bytecode;
    }
    return "success";
}

std::string Compile(const std::string& source)
{
    static bytecode_encoder_t encoder = bytecode_encoder_t();
    const std::string bytecode = Luau::compile(source, make_compile_options(), {}, &encoder);

    if (bytecode.empty() || bytecode[0] == '\0') {
        std::string bytecodeP = bytecode;
        bytecodeP.erase(std::remove(bytecodeP.begin(), bytecodeP.end(), '\0'), bytecodeP.end());
        std::cerr << "Bytecode compile failed: " << bytecodeP << std::endl;
        return "";
    }

    
    
    
    
    
    static constexpr uint8_t holderHeader[8] = { 0x52, 0x7a, 0x10, 0x4a, 0x5b, 0x32, 0x09, 0xe0 };
    std::string payload;
    InitializeSigner();
    if (bytecode_signer* s = signer; s && s->is_ready()) {
        const auto signedData = s->sign_bytecode_unpadded(bytecode);
        if (!signedData.empty())
            payload.assign(signedData.begin(), signedData.end());
        else
            std::cerr << "[-] signing failed: " << s->last_error() << "\n";
    } else {
        std::cerr << "[!] signer not initialized, sending unsigned\n";
    }
    if (payload.empty())
        payload = bytecode;

    std::string holderPayload(reinterpret_cast<const char*>(holderHeader), sizeof(holderHeader));
    holderPayload += payload;
    return holderPayload;
}



static std::string CompileForLuaVm(const std::string& source, bool resolveHttpGet = true)
{
    static bytecode_encoder_t encoder = bytecode_encoder_t();
    const std::string bytecode = Luau::compile(source, make_compile_options(resolveHttpGet), {}, &encoder);
    if (bytecode.empty() || bytecode[0] == '\0') {
        std::string err = bytecode;
        err.erase(std::remove(err.begin(), err.end(), '\0'), err.end());
        std::cerr << "[luavm] compile failed: " << err << "\n";
        return "";
    }
    InitializeSigner();
    if (bytecode_signer* s = signer; s && s->is_ready()) {
        const auto signedData = s->sign_bytecode(bytecode);
        if (!signedData.empty())
            return compress(std::string(signedData.begin(), signedData.end()));
        std::cerr << "[luavm] signing failed: " << s->last_error() << "\n";
    }
    return compress(bytecode);
}


static std::vector<uint8_t> buildCallRetCode(uintptr_t fnAbs, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4, uintptr_t retSlot)
{
    std::vector<uint8_t> code;
    auto bytes = [&](std::initializer_list<uint8_t> ops) { code.insert(code.end(), ops); };
    auto qword = [&](uintptr_t v) { for (int i = 0; i < 8; ++i) code.push_back(uint8_t(v >> (i * 8))); };
    bytes({ 0x48, 0x83, 0xEC, 0x28 });
    bytes({ 0x48, 0xB8 }); qword(fnAbs);
    bytes({ 0x48, 0xB9 }); qword(a1);
    bytes({ 0x48, 0xBA }); qword(a2);
    bytes({ 0x49, 0xB8 }); qword(a3);
    bytes({ 0x49, 0xB9 }); qword(a4);
    bytes({ 0xFF, 0xD0 }); 
    bytes({ 0x48, 0xA3 }); qword(retSlot);
    bytes({ 0x48, 0x83, 0xC4, 0x28 });
    bytes({ 0xC3 });
    return code;
}

static bool callRemote(RemoteInjector& injector, uintptr_t fnAbs, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4, uint64_t& resultOut)
{
    constexpr uint64_t pending = 0xFEEEFEEEFEEEFEEE;
    const uintptr_t retSlot = injector.alloc_remote(sizeof(uint64_t), PAGE_READWRITE);
    if (!retSlot)
        return false;
    if (!injector.write_remote(retSlot, &pending, sizeof(pending))) {
        injector.free_remote(retSlot);
        return false;
    }
    const auto code = buildCallRetCode(fnAbs, a1, a2, a3, a4, retSlot);
    if (!injector.fire(code)) {
        injector.free_remote(retSlot);
        return false;
    }
    uint64_t result = pending;
    bool done = false;
    for (int i = 0; i < 400 && !done; ++i) {
        Sleep(5);
        done = injector.read_remote(retSlot, &result, sizeof(result)) && result != pending;
    }
    injector.free_remote(retSlot);
    if (!done) {
        std::cerr << "[-] remote call to 0x" << std::hex << fnAbs << std::dec << " did not finish; stopped further calls\n";
        injector.disable();
        return false;
    }
    resultOut = result;
    return true;
}



static std::uintptr_t g_tvalueSize = 0x10;
static std::uintptr_t g_tvalueTagOff = 0xC;
static std::uintptr_t g_tvalueValueOff = 0;

bool RBXClient::ExecuteViaLuaVm(const std::string& source, const std::string& chunkName, std::uintptr_t envTable, bool resolveHttpGet) const
{
    const std::uintptr_t state = GetLuaStateForInstance();
    const std::uintptr_t base = ModuleBase();
    if (state == 0 || base == 0 || !m_injector || !m_injector->ready()) {
        std::cerr << "[luavm] lua state/injector unavailable\n";
        return false;
    }
    RemoteInjector& injector = *m_injector;

    if (m_capsRemote == 0) {
        m_capsRemote = injector.alloc_remote(sizeof(uint64_t), PAGE_READWRITE);
        if (!m_capsRemote) {
            std::cerr << "[luavm] caps alloc failed\n";
            return false;
        }
        const uint64_t capsValue = offsets::MaxCapabilities;
        if (!injector.write_remote(m_capsRemote, &capsValue, sizeof(capsValue))) {
            std::cerr << "[luavm] caps write failed\n";
            return false;
        }
    }

    
    
    const std::uintptr_t extra = read_memory<std::uintptr_t>(state + offsets::LuaUserdata, handle);
    if (extra == 0 ||
        !write_memory<uint32_t>(extra + offsets::ExtraIdentity, 8, handle) ||
        !write_memory<uint64_t>(extra + offsets::ExtraCapabilities, offsets::MaxCapabilities, handle) ||
        read_memory<uint32_t>(extra + offsets::ExtraIdentity, handle) != 8 ||
        read_memory<uint64_t>(extra + offsets::ExtraCapabilities, handle) != offsets::MaxCapabilities) {
        std::cerr << "[luavm] set_thread_capabilities failed\n";
        return false;
    }

    const std::string container = CompileForLuaVm(source, resolveHttpGet);
    if (container.empty())
        return false;

    const std::uintptr_t originalTop = read_memory<std::uintptr_t>(state + offsets::LuaTop, handle);
    if (originalTop < 0x10000 || (originalTop & 7)) {
        std::cerr << "[luavm] invalid lua stack top\n";
        return false;
    }

    
    
    
    
    std::uintptr_t originalGt = 0;
    bool swappedGt = false;
    if (envTable != 0) {
        originalGt = read_memory<std::uintptr_t>(state + offsets::LuaGt, handle);
        if (originalGt == 0 || !write_memory<std::uintptr_t>(state + offsets::LuaGt, envTable, handle)) {
            std::cerr << "[luavm] globals swap failed\n";
            return false;
        }
        swappedGt = true;
    }
    const auto restoreGlobals = [&]() {
        if (swappedGt)
            write_memory<std::uintptr_t>(state + offsets::LuaGt, originalGt, handle);
    };

    struct RemoteStringView { uintptr_t data; size_t size; };
    const uintptr_t dataPtr = injector.alloc_remote(container.size(), PAGE_READWRITE);
    const uintptr_t viewPtr = injector.alloc_remote(sizeof(RemoteStringView), PAGE_READWRITE);
    const uintptr_t namePtr = injector.alloc_remote(chunkName.size() + 1, PAGE_READWRITE);
    auto freeAll = [&]() {
        injector.free_remote(dataPtr);
        injector.free_remote(viewPtr);
        injector.free_remote(namePtr);
    };
    if (!dataPtr || !viewPtr || !namePtr) {
        freeAll();
        restoreGlobals();
        return false;
    }
    const RemoteStringView view{ dataPtr, container.size() };
    if (!injector.write_remote(dataPtr, container.data(), container.size()) ||
        !injector.write_remote(namePtr, chunkName.c_str(), chunkName.size() + 1) ||
        !injector.write_remote(viewPtr, &view, sizeof(view))) {
        freeAll();
        restoreGlobals();
        std::cerr << "[luavm] remote string setup failed\n";
        return false;
    }

    uint64_t loadResult = 0;
    const bool loadCalled = callRemote(injector, base + offsets::LuaVmLoad, state, viewPtr, namePtr, 0, loadResult);
    freeAll();
    const int status = static_cast<int>(static_cast<uint32_t>(loadResult));
    const auto restoreTop = [&]() {
        write_memory<std::uintptr_t>(state + offsets::LuaTop, originalTop, handle);
        restoreGlobals();
    };
    if (!loadCalled || status != 0) { 
        std::cerr << "[luavm] luavm_load failed (called=" << loadCalled << ", status=" << status << ")\n";
        restoreTop();
        return false;
    }

    const std::uintptr_t loadedTop = read_memory<std::uintptr_t>(state + offsets::LuaTop, handle);
    const std::uintptr_t delta = loadedTop - originalTop;
    if (loadedTop != originalTop + delta || delta < 0x10 || delta > 0x40 || (delta & 7)) {
        std::cerr << "[luavm] unexpected stack delta 0x" << std::hex << delta << std::dec << "\n";
        restoreTop();
        return false;
    }

    
    
    
    std::uintptr_t closure = 0;
    bool foundLayout = false;
    for (uintptr_t tagOff = 0; tagOff + sizeof(uint32_t) <= delta && !foundLayout; ++tagOff) {
        if (read_memory<uint32_t>(originalTop + tagOff, handle) != offsets::TValueFunctionTag)
            continue;
        const uintptr_t valueOffs[] = { 0, sizeof(uintptr_t), delta - sizeof(uintptr_t) };
        for (uintptr_t valueOff : valueOffs) {
            if (valueOff + sizeof(uintptr_t) > delta)
                continue;
            const std::uintptr_t candidate = read_memory<std::uintptr_t>(originalTop + valueOff, handle);
            if (candidate < 0x10000 || (candidate & 7))
                continue;
            if (read_memory<uint8_t>(candidate, handle) != offsets::TValueFunctionTag)
                continue;
            const std::uintptr_t proto = read_memory<std::uintptr_t>(candidate + offsets::ClosureProto, handle);
            if (proto < 0x10000 || (proto & 7))
                continue;
            closure = candidate;
            g_tvalueSize = delta;
            g_tvalueTagOff = tagOff;
            g_tvalueValueOff = valueOff;
            std::cerr << "[luavm] TValue layout: size=0x" << std::hex << delta
                      << " tag@0x" << tagOff << " value@0x" << valueOff << std::dec << "\n";
            foundLayout = true;
            break;
        }
    }
    if (!foundLayout) {
        std::cerr << "[luavm] could not discover TValue layout\n";
        restoreTop();
        return false;
    }

    
    
    uint64_t capsCheck = 0;
    if (!injector.read_remote(m_capsRemote, &capsCheck, sizeof(capsCheck)) || capsCheck != offsets::MaxCapabilities) {
        std::cerr << "[luavm] caps remote invalid\n";
        restoreTop();
        return false;
    }
    std::uintptr_t rootProto = read_memory<std::uintptr_t>(closure + offsets::ClosureProto, handle);
    bool capsOk = rootProto != 0;
    {
        std::vector<std::uintptr_t> pending{ rootProto };
        std::unordered_set<std::uintptr_t> seen;
        size_t budget = 100000;
        while (capsOk && !pending.empty() && budget--) {
            const std::uintptr_t current = pending.back();
            pending.pop_back();
            if (!current || (current & 7) || !seen.insert(current).second)
                continue;
            const int32_t sizep = read_memory<int32_t>(current + offsets::ProtoSizeP, handle);
            if (sizep < 0 || sizep > 0x10000) { capsOk = false; break; }
            const std::uintptr_t field = current + offsets::ProtoUserdata;
            const std::uintptr_t encoded = field - m_capsRemote;
            if (!write_memory<std::uintptr_t>(field, encoded, handle) ||
                read_memory<std::uintptr_t>(field, handle) != encoded) { capsOk = false; break; }
            std::uintptr_t nested = 0;
            if (sizep) {
                nested = read_memory<std::uintptr_t>(current + offsets::ProtoNested, handle);
                if (!nested || (nested & 7)) { capsOk = false; break; }
            }
            for (int32_t i = 0; i < sizep; ++i) {
                const std::uintptr_t child = read_memory<std::uintptr_t>(nested + static_cast<size_t>(i) * sizeof(uintptr_t), handle);
                if (!child) { capsOk = false; break; }
                pending.push_back(child);
            }
        }
        capsOk = capsOk && pending.empty();
    }
    if (!capsOk) {
        std::cerr << "[luavm] set_proto_caps failed\n";
        restoreTop();
        return false;
    }

    uint64_t deferResult = 0;
    if (!callRemote(injector, base + offsets::TaskDefer, state, 0, 0, 0, deferResult)) {
        std::cerr << "[luavm] task_defer failed\n";
        restoreTop();
        return false;
    }

    if (read_memory<std::uintptr_t>(state + offsets::LuaTop, handle) != loadedTop) {
        std::cerr << "[luavm] lua stack changed during defer\n";
        return false;
    }
    restoreTop();
    std::cerr << "[luavm] '" << chunkName << "' loaded via luavm_load and deferred\n";
    return true;
}

bool RBXClient::BootstrapViaLuaVm(const std::string& clientScript) const
{
    
    return ExecuteViaLuaVm(clientScript, "@Xeno", 0, false);
}






static bool miscValidPtr(std::uintptr_t v)
{
    return v >= 0x10000 && v < 0x7fffffffffffULL && (v & 7) == 0;
}

template <typename T>
static T miscRead(HANDLE handle, std::uintptr_t address)
{
    return read_memory<T>(address, handle);
}

static bool miscIsTable(HANDLE handle, std::uintptr_t ptr)
{
    return miscValidPtr(ptr) && miscRead<uint8_t>(handle, ptr) == offsets::TagTable;
}

static bool miscReadBytes(HANDLE handle, std::uintptr_t address, void* out, size_t size)
{
    SIZE_T got = 0;
    return ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(address), out, size, &got) && got == size;
}

struct MiscTableLayout
{
    uintptr_t nodesOff;
    uintptr_t stride;
    uintptr_t keyBaseOff; 
};

static std::optional<MiscTableLayout> g_miscLayout;

static bool miscStringEquals(HANDLE handle, std::uintptr_t text, const std::string& expected)
{
    if (!miscValidPtr(text))
        return false;
    const uint32_t len = miscRead<uint32_t>(handle, text + offsets::TStringLen);
    if (len != expected.size())
        return false;
    std::string buf(len, '\0');
    return miscReadBytes(handle, text + offsets::TStringData, buf.data(), buf.size()) && buf == expected;
}



static std::uintptr_t miscBridgeNode(HANDLE handle, std::uintptr_t table, const std::string& key, uint32_t* tagOut, const MiscTableLayout& layout)
{
    if (!miscIsTable(handle, table))
        return 0;
    const uint8_t logSize = miscRead<uint8_t>(handle, table + offsets::TableLsizenode);
    if (logSize > 16)
        return 0;
    const std::uintptr_t nodes = miscRead<std::uintptr_t>(handle, table + layout.nodesOff);
    if (!miscValidPtr(nodes))
        return 0;
    const size_t count = size_t{ 1 } << logSize;
    const size_t bytes = count * layout.stride;
    if (bytes == 0 || bytes > (1 << 20))
        return 0;
    std::vector<uint8_t> snapshot(bytes);
    if (!miscReadBytes(handle, nodes, snapshot.data(), bytes))
        return 0;
    auto fieldU32 = [&](size_t off) { uint32_t v = 0; std::memcpy(&v, snapshot.data() + off, 4); return v; };
    auto fieldPtr = [&](size_t off) { uintptr_t v = 0; std::memcpy(&v, snapshot.data() + off, 8); return v; };
    for (size_t i = 0; i < count; ++i) {
        const size_t nodeOff = i * layout.stride;
        const uint32_t keyTag = fieldU32(nodeOff + layout.keyBaseOff + g_tvalueTagOff);
        if ((keyTag & 0xF) != offsets::TagString)
            continue;
        const std::uintptr_t text = fieldPtr(nodeOff + layout.keyBaseOff + g_tvalueValueOff);
        if (!miscStringEquals(handle, text, key))
            continue;
        
        if (miscRead<uint8_t>(handle, table + offsets::TableLsizenode) != logSize ||
            miscRead<std::uintptr_t>(handle, table + layout.nodesOff) != nodes)
            return 0;
        if (tagOut)
            *tagOut = fieldU32(nodeOff + g_tvalueValueOff + g_tvalueTagOff);
        return nodes + nodeOff;
    }
    return 0;
}

static std::uintptr_t miscBridgeNode(HANDLE handle, std::uintptr_t table, const std::string& key, uint32_t* tagOut)
{
    if (g_miscLayout) {
        if (std::uintptr_t node = miscBridgeNode(handle, table, key, tagOut, *g_miscLayout))
            return node;
    }
    for (const MiscTableLayout& candidate : std::vector<MiscTableLayout>{
             { offsets::TableNodes, 0x20, 0x10 },
             { offsets::TableNodes, 0x20, 0x8 },
             { 0x28, 0x20, 0x10 },
             { offsets::TableNodes, 0x18, 0x10 },
         }) {
        if (std::uintptr_t node = miscBridgeNode(handle, table, key, tagOut, candidate)) {
            g_miscLayout = candidate;
            return node;
        }
    }
    return 0;
}

static std::uintptr_t miscBridgeValue(HANDLE handle, std::uintptr_t table, const std::string& key, uint32_t expectedTag)
{
    uint32_t tag = 0;
    const std::uintptr_t node = miscBridgeNode(handle, table, key, &tag);
    if (!node || tag != expectedTag)
        return 0;
    return miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff);
}

static bool miscFieldIsCFunction(HANDLE handle, std::uintptr_t table, const std::string& key)
{
    uint32_t tag = 0;
    const std::uintptr_t node = miscBridgeNode(handle, table, key, &tag);
    if (!node || tag != offsets::TValueFunctionTag)
        return false;
    const std::uintptr_t value = miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff);
    return miscValidPtr(value) && miscRead<uint8_t>(handle, value + offsets::ClosureIsC) == 1;
}

static bool miscFieldIsString(HANDLE handle, std::uintptr_t table, const std::string& key)
{
    uint32_t tag = 0;
    const std::uintptr_t node = miscBridgeNode(handle, table, key, &tag);
    return node != 0 && (tag & 0xF) == offsets::TagString;
}

static bool miscIsInstanceMetatable(HANDLE handle, std::uintptr_t table)
{
    return miscIsTable(handle, table) &&
        miscFieldIsCFunction(handle, table, "__index") &&
        miscFieldIsCFunction(handle, table, "__newindex") &&
        miscFieldIsCFunction(handle, table, "__namecall") &&
        miscFieldIsString(handle, table, "__metatable");
}

static std::uintptr_t miscGlobalState(HANDLE handle, std::uintptr_t state)
{
    const std::uintptr_t global = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
    return miscValidPtr(global) ? global : 0;
}



static bool miscPlausibleAddress(std::uintptr_t value)
{
    return value >= 0x10000 && value < 0x7fffffffffffULL;
}

static bool miscReadCStringText(HANDLE handle, std::uintptr_t address, std::string& out)
{
    out.clear();
    if (!miscPlausibleAddress(address))
        return false;
    std::array<char, 96> buffer{};
    SIZE_T got = 0;
    if (!ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(address), buffer.data(), buffer.size(), &got) || got == 0)
        return false;
    size_t length = 0;
    while (length < got && buffer[length] != '\0') {
        const unsigned char ch = static_cast<unsigned char>(buffer[length]);
        if (ch < 0x20 || ch > 0x7E)
            return false;
        ++length;
    }
    if (length == 0 || length > 64)
        return false;
    out.assign(buffer.data(), length);
    return true;
}

static bool miscReadStringObjectText(HANDLE handle, std::uintptr_t pointer, std::string& out)
{
    out.clear();
    if (!miscValidPtr(pointer))
        return false;
    const std::uint64_t length = miscRead<std::uint64_t>(handle, pointer + 0x10);
    const std::uint64_t capacity = miscRead<std::uint64_t>(handle, pointer + 0x18);
    if (length == 0 || length > 256 || capacity > 0x100000)
        return false;
    if (capacity != 0 && capacity < length)
        return false;
    std::uintptr_t buffer = pointer;
    if (capacity >= 16) {
        buffer = miscRead<std::uintptr_t>(handle, pointer);
        if (!miscPlausibleAddress(buffer))
            return false;
    }
    std::string text(static_cast<size_t>(length), '\0');
    if (!miscReadBytes(handle, buffer, text.data(), text.size()))
        return false;
    for (unsigned char ch : text)
        if (ch < 0x20 || ch > 0x7E)
            return false;
    out = std::move(text);
    return true;
}

static std::string miscReadNamedStringField(HANDLE handle, std::uintptr_t object, std::uint64_t fieldOffset)
{
    if (!miscValidPtr(object))
        return {};
    const std::uintptr_t field = object + fieldOffset;
    const std::uintptr_t pointer = miscRead<std::uintptr_t>(handle, field);
    std::string text;
    if (miscPlausibleAddress(pointer)) {
        if (miscReadStringObjectText(handle, pointer, text))
            return text;
        if (miscReadCStringText(handle, pointer, text))
            return text;
    }
    if (miscReadStringObjectText(handle, field, text))
        return text;
    if (miscReadCStringText(handle, field, text))
        return text;
    return {};
}

static std::string miscDescriptorName(HANDLE handle, std::uintptr_t descriptor)
{
    return miscReadNamedStringField(handle, descriptor, offsets::PropertyDescriptorName);
}

struct MiscPropertyEntry
{
    std::uintptr_t descriptor = 0;
    std::string name;
};

struct MiscPropertyLayout
{
    bool valid = false;
    std::uintptr_t list = 0;
    size_t count = 0;
    size_t stride = 8;
    bool indirect = true;
    std::vector<MiscPropertyEntry> entries;
};

static std::mutex g_miscPropertyCacheMutex;
static DWORD g_miscPropertyCachePid = 0;
static std::unordered_map<std::uintptr_t, std::shared_ptr<const MiscPropertyLayout>> g_miscPropertyCache;

static size_t miscProbePropertyLayout(HANDLE handle, std::uintptr_t list, bool indirect, size_t stride, size_t count)
{
    if (!miscValidPtr(list) || count == 0 || count > 0x1000 || stride < 8 || stride > 0x400)
        return 0;
    const size_t check = count < 12 ? count : 12;
    size_t named = 0;
    for (size_t index = 0; index < check; ++index) {
        const std::uintptr_t descriptor = indirect
            ? miscRead<std::uintptr_t>(handle, list + index * stride)
            : list + index * stride;
        if (!miscValidPtr(descriptor))
            continue;
        if (!miscDescriptorName(handle, descriptor).empty())
            ++named;
    }
    return named;
}

static bool miscDetectPropertyLayout(HANDLE handle, std::uintptr_t classDescriptor, MiscPropertyLayout& result)
{
    if (!miscValidPtr(classDescriptor))
        return false;

    static constexpr std::uint64_t listOffsets[] = {
        0x28, 0x30, 0x20, 0x38, 0x40, 0x48, 0x50, 0x58,
        0x60, 0x68, 0x70, 0x78, 0x18, 0x10
    };
    static constexpr size_t inlineStrides[] = {
        0xB8, 0xC0, 0xC8, 0xD0, 0xA8, 0xB0, 0xA0, 0xD8,
        0xE0, 0xE8, 0xF0, 0xF8, 0x100, 0x98, 0x90, 0x88,
        0x80, 0x78, 0x70
    };

    size_t bestNamed = 0;
    MiscPropertyLayout best{};

    auto tryCandidate = [&](std::uintptr_t list, bool indirect, size_t stride, size_t count) {
        if (count == 0 || count > 0x1000)
            return;
        const size_t named = miscProbePropertyLayout(handle, list, indirect, stride, count);
        if (named > bestNamed) {
            bestNamed = named;
            best.valid = true;
            best.list = list;
            best.count = count;
            best.stride = stride;
            best.indirect = indirect;
        }
    };

    auto candidateCounts = [&](std::uintptr_t list, std::uintptr_t second, size_t stride) {
        std::vector<size_t> counts;
        if (second > 0 && second <= 0x1000)
            counts.push_back(static_cast<size_t>(second));
        if (miscPlausibleAddress(second) && second > list) {
            const std::uint64_t diff = second - list;
            if (diff % stride == 0) {
                const std::uint64_t count = diff / stride;
                if (count > 0 && count <= 0x1000)
                    counts.push_back(static_cast<size_t>(count));
            }
        }
        return counts;
    };

    
    for (std::uint64_t offset : listOffsets) {
        const std::uintptr_t list = miscRead<std::uintptr_t>(handle, classDescriptor + offset);
        if (!miscValidPtr(list))
            continue;
        const std::uintptr_t second = miscRead<std::uintptr_t>(handle, classDescriptor + offset + 8);
        for (size_t stride : { size_t{ 8 }, size_t{ 16 }, size_t{ 24 }, size_t{ 32 } }) {
            bool hadCounts = false;
            std::vector<size_t> counts = candidateCounts(list, second, stride);
            if (counts.empty() && stride == 8) {
                size_t scanned = 0;
                for (; scanned < 0x1000; ++scanned) {
                    const std::uintptr_t descriptor = miscRead<std::uintptr_t>(handle, list + scanned * stride);
                    if (!miscValidPtr(descriptor) || miscDescriptorName(handle, descriptor).empty())
                        break;
                }
                if (scanned > 0)
                    counts.push_back(scanned);
            }
            for (size_t count : counts) {
                hadCounts = true;
                tryCandidate(list, true, stride, count);
            }
            if (hadCounts && bestNamed >= 3 && stride >= 16)
                break;
        }
    }

    
    if (bestNamed < 3) {
        for (std::uint64_t offset : listOffsets) {
            const std::uintptr_t list = miscRead<std::uintptr_t>(handle, classDescriptor + offset);
            if (!miscValidPtr(list))
                continue;
            const std::uintptr_t second = miscRead<std::uintptr_t>(handle, classDescriptor + offset + 8);
            for (size_t stride : inlineStrides) {
                std::vector<size_t> counts = candidateCounts(list, second, stride);
                if (counts.empty() && second > 0 && second <= 0x1000)
                    counts.push_back(static_cast<size_t>(second));
                for (size_t count : counts)
                    tryCandidate(list, false, stride, count);
            }
        }
    }

    if (!best.valid || bestNamed == 0)
        return false;

    best.entries.reserve(best.count);
    for (size_t index = 0; index < best.count; ++index) {
        MiscPropertyEntry entry;
        entry.descriptor = best.indirect
            ? miscRead<std::uintptr_t>(handle, best.list + index * best.stride)
            : best.list + index * best.stride;
        if (miscValidPtr(entry.descriptor))
            entry.name = miscDescriptorName(handle, entry.descriptor);
        best.entries.push_back(std::move(entry));
    }
    result = std::move(best);
    result.valid = true;
    return true;
}

static std::shared_ptr<const MiscPropertyLayout> miscGetPropertyLayout(HANDLE handle, std::uintptr_t classDescriptor)
{
    if (!miscValidPtr(classDescriptor))
        return nullptr;
    const DWORD pid = GetProcessId(handle);
    {
        std::lock_guard<std::mutex> lock(g_miscPropertyCacheMutex);
        if (g_miscPropertyCachePid != pid) {
            g_miscPropertyCache.clear();
            g_miscPropertyCachePid = pid;
        }
        const auto existing = g_miscPropertyCache.find(classDescriptor);
        if (existing != g_miscPropertyCache.end())
            return existing->second;
    }

    auto layout = std::make_shared<MiscPropertyLayout>();
    miscDetectPropertyLayout(handle, classDescriptor, *layout);

    std::lock_guard<std::mutex> lock(g_miscPropertyCacheMutex);
    if (g_miscPropertyCachePid != pid) {
        g_miscPropertyCache.clear();
        g_miscPropertyCachePid = pid;
    }
    if (g_miscPropertyCache.size() < 1024 || layout->valid) {
        auto inserted = g_miscPropertyCache.emplace(classDescriptor, layout);
        if (!inserted.second)
            return inserted.first->second;
    }
    return layout;
}

static bool miscEqualsIgnoreCase(const std::string& left, const std::string& right)
{
    if (left.size() != right.size())
        return false;
    for (size_t index = 0; index < left.size(); ++index) {
        unsigned char a = static_cast<unsigned char>(left[index]);
        unsigned char b = static_cast<unsigned char>(right[index]);
        if (a >= 'A' && a <= 'Z') a = static_cast<unsigned char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<unsigned char>(b - 'A' + 'a');
        if (a != b)
            return false;
    }
    return true;
}

static bool miscPropertyNameMatches(const std::string& descriptorName, const std::string& property)
{
    if (descriptorName.find('|') != std::string::npos)
        return false;
    return descriptorName == property;
}

static std::uintptr_t miscFindPropertyDescriptor(HANDLE handle, std::uintptr_t instance, const std::string& property)
{
    if (!miscValidPtr(instance))
        return 0;
    const std::uintptr_t firstClass = miscRead<std::uintptr_t>(handle, instance + offsets::ClassDescriptor);
    if (!miscValidPtr(firstClass))
        return 0;

    std::vector<std::uintptr_t> pending{ firstClass };
    std::unordered_set<std::uintptr_t> seen;
    while (!pending.empty() && seen.size() < 128) {
        const std::uintptr_t classDescriptor = pending.back();
        pending.pop_back();
        if (!seen.insert(classDescriptor).second)
            continue;

        const auto layout = miscGetPropertyLayout(handle, classDescriptor);
        if (layout && layout->valid) {
            for (const MiscPropertyEntry& entry : layout->entries) {
                if (!entry.descriptor || entry.name.empty())
                    continue;
                if (miscPropertyNameMatches(entry.name, property))
                    return entry.descriptor;
            }
        }

        for (std::uint64_t field = 0; field <= 0x1F8; field += 8) {
            const std::uintptr_t candidate = miscRead<std::uintptr_t>(handle, classDescriptor + field);
            if (!miscValidPtr(candidate) || candidate == classDescriptor || seen.find(candidate) != seen.end())
                continue;
            // Real ClassDescriptors keep a self pointer at +0x60; this filters
            // arbitrary object pointers that happen to look like class descriptors.
            if (miscRead<std::uintptr_t>(handle, candidate + 0x60) != candidate)
                continue;
            const std::string className = miscReadNamedStringField(handle, candidate, offsets::ClassName);
            if (className.size() < 2 || className.size() > 64)
                continue;
            pending.push_back(candidate);
        }
    }
    return 0;
}



static bool miscSetProtoCaps(HANDLE handle, std::uintptr_t capsRemote, std::uintptr_t rootProto)
{
    if (!rootProto)
        return false;
    std::vector<std::uintptr_t> pending{ rootProto };
    std::unordered_set<std::uintptr_t> seen;
    size_t budget = 100000;
    while (!pending.empty() && budget--) {
        const std::uintptr_t current = pending.back();
        pending.pop_back();
        if (!current || (current & 7) || !seen.insert(current).second)
            continue;
        const int32_t sizep = miscRead<int32_t>(handle, current + offsets::ProtoSizeP);
        if (sizep < 0 || sizep > 0x10000)
            return false;
        const std::uintptr_t field = current + offsets::ProtoUserdata;
        const std::uintptr_t encoded = field - capsRemote;
        if (!write_memory<std::uintptr_t>(field, encoded, handle) ||
            miscRead<std::uintptr_t>(handle, field) != encoded)
            return false;
        if (sizep) {
            const std::uintptr_t nested = miscRead<std::uintptr_t>(handle, current + offsets::ProtoNested);
            if (!nested || (nested & 7))
                return false;
            for (int32_t i = 0; i < sizep; ++i) {
                const std::uintptr_t child = miscRead<std::uintptr_t>(handle, nested + static_cast<size_t>(i) * sizeof(uintptr_t));
                if (!child)
                    return false;
                pending.push_back(child);
            }
        }
    }
    return pending.empty();
}

static std::uintptr_t miscTaggedUdataMetatable(HANDLE handle, std::uintptr_t global, uint32_t tag)
{
    if (!global || tag >= 4096)
        return 0;
    const std::uintptr_t candidate = miscRead<std::uintptr_t>(handle, global + offsets::GlobalUdatamt + size_t(tag) * 8);
    return miscIsTable(handle, candidate) ? candidate : 0;
}








struct MiscClearedMetamethod {
    uintptr_t table = 0;
    uintptr_t entry = 0;
    uintptr_t closure = 0;
    size_t slot = 0;
    std::chrono::steady_clock::time_point stamp;
};
static std::mutex g_miscMetamethodMutex;
static std::vector<MiscClearedMetamethod> g_miscClearedMetamethods;
static uintptr_t g_miscMetamethodGlobal = 0;
static const std::array<std::pair<size_t, const char*>, 3> g_miscMetamethodSlots{ {
    { size_t(0x00), "__index" },
    { size_t(0x10), "__newindex" },
    { size_t(0x20), "__namecall" },
} };

static bool miscUdataCacheInvalidationEnabled()
{
    static const bool enabled = [] {
        wchar_t buffer[8] = {};
        if (GetEnvironmentVariableW(L"TEA_UDATA_CACHE_INVALIDATE", buffer, ARRAYSIZE(buffer)) == 0 &&
            GetEnvironmentVariableW(L"XENO_UDATA_CACHE_INVALIDATE", buffer, ARRAYSIZE(buffer)) == 0)
            return true;
        return buffer[0] != L'0';
    }();
    return enabled;
}

static const char* miscMetamethodSlotName(size_t slot)
{
    for (const auto& field : g_miscMetamethodSlots)
        if (field.first == slot)
            return field.second;
    return nullptr;
}

static bool miscHoldsCachedMetamethods(HANDLE handle, std::uintptr_t candidate, std::uintptr_t global, uint32_t tag)
{
    if (!candidate || !global || !miscIsTable(handle, candidate) || tag >= offsets::UdataDirectSlots)
        return false;

    const std::uintptr_t entry = global + offsets::GlobalUdatadirect + size_t(tag) * offsets::UdataDirectStride;
    for (const auto& slot : g_miscMetamethodSlots) {
        const uint32_t cachedTag = miscRead<uint32_t>(handle, entry + slot.first + g_tvalueTagOff);
        const std::uintptr_t cachedValue = miscRead<std::uintptr_t>(handle, entry + slot.first + g_tvalueValueOff);
        if (cachedTag != offsets::TValueFunctionTag || cachedValue < 0x10000)
            continue;
        uint32_t fieldTag = 0;
        const std::uintptr_t node = miscBridgeNode(handle, candidate, slot.second, &fieldTag);
        if (node && fieldTag == offsets::TValueFunctionTag &&
            miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff) == cachedValue)
            return true;
    }
    return false;
}

static void miscSyncUdataMetamethodCache(HANDLE handle, std::uintptr_t global, std::uintptr_t table, bool restore)
{
    if (!miscUdataCacheInvalidationEnabled() || !global || !miscIsTable(handle, table))
        return;

    std::lock_guard<std::mutex> lock(g_miscMetamethodMutex);
    if (global != g_miscMetamethodGlobal) {
        g_miscClearedMetamethods.clear();
        g_miscMetamethodGlobal = global;
    }

    size_t touched = 0;

    if (restore) {
        for (auto item = g_miscClearedMetamethods.begin(); item != g_miscClearedMetamethods.end();) {
            if (item->table != table) {
                ++item;
                continue;
            }
            const char* name = miscMetamethodSlotName(item->slot);
            if (!name) {
                ++item;
                continue;
            }
            uint32_t fieldTag = 0;
            const std::uintptr_t node = miscBridgeNode(handle, table, name, &fieldTag);
            const std::uintptr_t current = node ? miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff) : 0;
            
            
            if (!node || fieldTag != offsets::TValueFunctionTag || current != item->closure ||
                miscRead<uint8_t>(handle, current + offsets::ClosureIsC) != 1) {
                ++item;
                continue;
            }
            const std::uintptr_t valueAddress = item->entry + item->slot + g_tvalueValueOff;
            const std::uintptr_t tagAddress = item->entry + item->slot + g_tvalueTagOff;
            
            if (write_memory<std::uintptr_t>(valueAddress, item->closure, handle) &&
                write_memory<uint32_t>(tagAddress, offsets::TValueFunctionTag, handle)) {
                ++touched;
                item = g_miscClearedMetamethods.erase(item);
            } else {
                ++item;
            }
        }
        if (touched)
            std::cerr << "[setreadonly] restored " << touched << " metamethod cache entries for 0x"
                      << std::hex << table << std::dec << "\n";
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    for (const auto& field : g_miscMetamethodSlots) {
        uint32_t fieldTag = 0;
        const std::uintptr_t node = miscBridgeNode(handle, table, field.second, &fieldTag);
        if (!node || fieldTag != offsets::TValueFunctionTag)
            continue;
        const std::uintptr_t fieldValue = miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff);
        for (uint32_t tag = 0; tag < offsets::UdataDirectSlots; ++tag) {
            const std::uintptr_t entry = global + offsets::GlobalUdatadirect + size_t(tag) * offsets::UdataDirectStride;
            const std::uintptr_t valueAddress = entry + field.first + g_tvalueValueOff;
            const std::uintptr_t tagAddress = entry + field.first + g_tvalueTagOff;
            const uint32_t cachedTag = miscRead<uint32_t>(handle, tagAddress);
            const std::uintptr_t cachedValue = miscRead<std::uintptr_t>(handle, valueAddress);
            if (cachedTag != offsets::TValueFunctionTag || cachedValue < 0x10000 || cachedValue != fieldValue)
                continue;
            
            if (write_memory<uint32_t>(tagAddress, uint32_t{ 0 }, handle) &&
                write_memory<std::uintptr_t>(valueAddress, std::uintptr_t{ 0 }, handle)) {
                g_miscClearedMetamethods.push_back({ table, entry, cachedValue, field.first, now });
                ++touched;
            }
        }
    }
    if (touched)
        std::cerr << "[setreadonly] invalidated " << touched << " metamethod cache entries for 0x"
                  << std::hex << table << std::dec << "\n";
}

static void miscHealUdataMetamethodCache(HANDLE handle, std::uintptr_t global)
{
    if (!miscUdataCacheInvalidationEnabled() || !global)
        return;

    std::lock_guard<std::mutex> lock(g_miscMetamethodMutex);
    if (global != g_miscMetamethodGlobal) {
        g_miscClearedMetamethods.clear();
        g_miscMetamethodGlobal = global;
        return;
    }
    if (g_miscClearedMetamethods.empty())
        return;

    const auto now = std::chrono::steady_clock::now();
    size_t healed = 0;
    for (auto item = g_miscClearedMetamethods.begin(); item != g_miscClearedMetamethods.end();) {
        if (now - item->stamp < std::chrono::milliseconds(1000)) {
            ++item;
            continue;
        }
        const char* name = miscMetamethodSlotName(item->slot);
        if (!name) {
            ++item;
            continue;
        }
        uint32_t fieldTag = 0;
        const std::uintptr_t node = miscBridgeNode(handle, item->table, name, &fieldTag);
        const std::uintptr_t fieldValue = node ? miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff) : 0;
        const bool native = node && fieldTag == offsets::TValueFunctionTag && fieldValue == item->closure &&
            miscRead<uint8_t>(handle, fieldValue + offsets::ClosureIsC) == 1;
        if (!native) {
            ++item;
            continue;
        }
        const std::uintptr_t valueAddress = item->entry + item->slot + g_tvalueValueOff;
        const std::uintptr_t tagAddress = item->entry + item->slot + g_tvalueTagOff;
        if (write_memory<std::uintptr_t>(valueAddress, fieldValue, handle) &&
            write_memory<uint32_t>(tagAddress, offsets::TValueFunctionTag, handle)) {
            ++healed;
            item = g_miscClearedMetamethods.erase(item);
        } else {
            ++item;
        }
    }
    if (healed)
        std::cerr << "[setreadonly] healed " << healed << " metamethod cache entries\n";
}

static size_t g_sharedMetatables = 0;
static size_t miscSharedMetatableBase(HANDLE handle, std::uintptr_t state, std::uintptr_t global)
{
    if (g_sharedMetatables)
        return g_sharedMetatables;
    const std::uintptr_t gt = miscRead<std::uintptr_t>(handle, state + offsets::LuaGt);
    const std::uintptr_t stringLib = gt ? miscBridgeValue(handle, gt, "string", offsets::TagTable) : 0;
    auto slotIsMetatable = [&](size_t base, bool requireStringIndex) {
        const std::uintptr_t candidate = miscRead<std::uintptr_t>(handle, global + base + 8ull * offsets::TagString);
        if (!miscIsTable(handle, candidate))
            return false;
        uint32_t tag = 0;
        const std::uintptr_t node = miscBridgeNode(handle, candidate, "__index", &tag);
        if (!node)
            return false;
        if (tag == offsets::TagTable)
            return !requireStringIndex || stringLib == 0 || miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff) == stringLib;
        return tag == offsets::TValueFunctionTag && !requireStringIndex;
    };
    if (slotIsMetatable(offsets::GlobalMetatables, true) || slotIsMetatable(offsets::GlobalMetatables, false)) {
        g_sharedMetatables = offsets::GlobalMetatables;
        return g_sharedMetatables;
    }
    for (size_t base = 0x80; base <= 0x800; base += 8) {
        if (slotIsMetatable(base, true) || slotIsMetatable(base, false)) {
            g_sharedMetatables = base;
            return g_sharedMetatables;
        }
    }
    return 0;
}

static std::uintptr_t miscMetatableOf(HANDLE handle, std::uintptr_t state, std::uintptr_t object, uint32_t tag)
{
    switch (tag) {
    case offsets::TagTable: {
        const std::uintptr_t candidate = miscRead<std::uintptr_t>(handle, object + offsets::TableMetatable);
        return miscIsTable(handle, candidate) ? candidate : 0;
    }
    case offsets::TagUserdata: {
        
        
        
        
        
        const std::uintptr_t field = object + offsets::UdataMetatableField;
        const std::uintptr_t stored = miscRead<std::uintptr_t>(handle, field);
        std::uintptr_t inlineMt = 0;
        if (stored) {
            if (miscIsTable(handle, stored - field))
                inlineMt = stored - field;
            else if (miscIsTable(handle, field - stored))
                inlineMt = field - stored;
            else if (miscIsTable(handle, stored))
                inlineMt = stored;
        }
        const std::uintptr_t global = miscGlobalState(handle, state);
        const uint32_t utag = miscRead<uint8_t>(handle, object + offsets::UdataTag);
        const std::uintptr_t tagged = global ? miscTaggedUdataMetatable(handle, global, utag) : 0;

        const bool inlineMatches = miscHoldsCachedMetamethods(handle, inlineMt, global, utag);
        const bool taggedMatches = miscHoldsCachedMetamethods(handle, tagged, global, utag);

        static std::unordered_set<uint32_t> reportedUdataTags;
        if (reportedUdataTags.insert(utag).second) {
            std::cerr << "[metatable_of] udata tag " << utag << ": stored=0x" << std::hex << stored
                      << " field=0x" << field << " inline=0x" << inlineMt << " tagged=0x" << tagged
                      << " cachedOnInline=" << (inlineMatches ? 1 : 0)
                      << " cachedOnTagged=" << (taggedMatches ? 1 : 0) << std::dec << "\n";
        }

        if (tagged && tagged != inlineMt) {
            
            
            
            if (!inlineMatches)
                return tagged;
        }
        if (inlineMt)
            return inlineMt;
        return tagged;
    }
    case offsets::TagObject: {
        const std::uintptr_t klass = miscRead<std::uintptr_t>(handle, object + 0x10);
        if (!klass)
            return 0;
        for (size_t off : { size_t(0x50), size_t(0x40), size_t(0x48), size_t(0x58) }) {
            const std::uintptr_t candidate = miscRead<std::uintptr_t>(handle, klass + off);
            if (miscIsInstanceMetatable(handle, candidate))
                return candidate;
        }
        for (size_t off = 0x28; off <= 0x68; off += 8) {
            const std::uintptr_t candidate = miscRead<std::uintptr_t>(handle, klass + off);
            if (miscIsInstanceMetatable(handle, candidate))
                return candidate;
        }
        return 0;
    }
    default: {
        const std::uintptr_t global = miscGlobalState(handle, state);
        if (!global || tag >= 0x40)
            return 0;
        const size_t base = miscSharedMetatableBase(handle, state, global);
        if (!base)
            return 0;
        const std::uintptr_t candidate = miscRead<std::uintptr_t>(handle, global + base + 8ull * tag);
        return miscIsTable(handle, candidate) ? candidate : 0;
    }
    }
}

static size_t g_readonlyOffset = 0;
static size_t miscReadonlyOffset(HANDLE handle, std::uintptr_t miscRoot)
{
    if (g_readonlyOffset)
        return g_readonlyOffset;
    const std::uintptr_t probe = miscBridgeValue(handle, miscRoot, "readonly_probe", offsets::TagTable);
    const std::uintptr_t writable = probe ? miscBridgeValue(handle, probe, "writable", offsets::TagTable) : 0;
    const std::uintptr_t frozen = probe ? miscBridgeValue(handle, probe, "frozen", offsets::TagTable) : 0;
    if (!writable || !frozen)
        throw std::runtime_error("setreadonly: readonly probe unavailable");
    size_t candidate = 0;
    int matches = 0;
    for (size_t off = 0x3; off < 0x10; ++off) {
        if (miscRead<uint8_t>(handle, writable + off) == 0 && miscRead<uint8_t>(handle, frozen + off) == 1) {
            candidate = off;
            ++matches;
        }
    }
    if (matches != 1)
        throw std::runtime_error("setreadonly: could not resolve the readonly flag");
    g_readonlyOffset = candidate;
    return g_readonlyOffset;
}

static bool miscValidId(const std::string& id)
{
    return id.size() == 36;
}





static std::uintptr_t miscBridgeValueWithFallback(HANDLE handle, std::uintptr_t table, const std::string& key, uint32_t expectedTag)
{
    if (std::uintptr_t value = miscBridgeValue(handle, table, key, expectedTag))
        return value;
    const std::uintptr_t mt = miscRead<std::uintptr_t>(handle, table + offsets::TableMetatable);
    if (!miscIsTable(handle, mt))
        return 0;
    uint32_t tag = 0;
    const std::uintptr_t node = miscBridgeNode(handle, mt, "__index", &tag);
    if (!node || tag != offsets::TagTable)
        return 0;
    const std::uintptr_t indexTable = miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff);
    return miscBridgeValue(handle, indexTable, key, expectedTag);
}

std::uintptr_t RBXClient::ResolveXenoEnv() const
{
    const std::uintptr_t state = m_luaState != 0 ? m_luaState : GetLuaStateForInstance();
    if (state == 0)
        return 0;
    const std::uintptr_t gt = miscRead<std::uintptr_t>(handle, state + offsets::LuaGt);
    if (!miscIsTable(handle, gt))
        return 0;
    return miscBridgeValueWithFallback(handle, gt, "__xrenv", offsets::TagTable);
}


static uint64_t miscIdentityToCapabilities(uint32_t identity)
{
    switch (identity) {
    case 0: case 2: return 0;
    case 1: case 4: return 0x2000000000000003ull;
    case 3: return 0x300000000000000bull;
    case 5: return 0x2000000000000001ull;
    case 6: return 0x700000000000000bull;
    case 7: return 0x200000000000003full;
    case 8: return offsets::MaxCapabilities;
    case 9: case 13: return 0xcull;
    case 10: return 0x6000000000000003ull;
    case 11: return 0x2000000000000000ull;
    case 12: return 0x1000000000000000ull;
    default: throw std::runtime_error("invalid identity");
    }
}


static bool miscCallAbsolute(RemoteInjector& injector, uintptr_t fnAbs, uintptr_t a1 = 0, uintptr_t a2 = 0, uintptr_t a3 = 0, uintptr_t a4 = 0, uintptr_t a5 = 0)
{
    if (!fnAbs)
        return false;
    const uintptr_t doneSlot = injector.alloc_remote(sizeof(uint64_t), PAGE_READWRITE);
    if (!doneSlot)
        return false;
    const uint64_t pending = 0;
    if (!injector.write_remote(doneSlot, &pending, sizeof(pending))) {
        injector.free_remote(doneSlot);
        return false;
    }
    std::vector<uint8_t> code;
    auto bytes = [&](std::initializer_list<uint8_t> ops) { code.insert(code.end(), ops); };
    auto qword = [&](uintptr_t v) { for (int i = 0; i < 8; ++i) code.push_back(uint8_t(v >> (i * 8))); };
    bytes({ 0x48, 0x83, 0xEC, 0x28 });
    bytes({ 0x48, 0xB9 }); qword(a1);
    bytes({ 0x48, 0xBA }); qword(a2);
    bytes({ 0x49, 0xB8 }); qword(a3);
    bytes({ 0x49, 0xB9 }); qword(a4);
    bytes({ 0x48, 0xB8 }); qword(a5);
    bytes({ 0x48, 0x89, 0x44, 0x24, 0x20 });
    bytes({ 0x48, 0xB8 }); qword(fnAbs);
    bytes({ 0xFF, 0xD0 });
    bytes({ 0x48, 0xB8 }); qword(doneSlot);
    bytes({ 0x48, 0xC7, 0x00, 0x01, 0x00, 0x00, 0x00 });
    bytes({ 0x48, 0x83, 0xC4, 0x28 });
    bytes({ 0xC3 });
    if (!injector.fire(code)) {
        injector.free_remote(doneSlot);
        return false;
    }
    uint64_t done = 0;
    for (int attempt = 0; attempt < 400 && !done; ++attempt) {
        Sleep(5);
        injector.read_remote(doneSlot, &done, sizeof(done));
    }
    injector.free_remote(doneSlot);
    return done == 1;
}

static bool miscFireClickAbsolute(RemoteInjector& injector, uintptr_t fnAbs, uintptr_t detector, float distance, uintptr_t player)
{
    if (!fnAbs || !detector || !player)
        return false;
    const uintptr_t doneSlot = injector.alloc_remote(sizeof(uint64_t), PAGE_READWRITE);
    if (!doneSlot)
        return false;
    const uint64_t pending = 0;
    if (!injector.write_remote(doneSlot, &pending, sizeof(pending))) {
        injector.free_remote(doneSlot);
        return false;
    }
    uint32_t distanceBits = 0;
    std::memcpy(&distanceBits, &distance, sizeof(distanceBits));
    std::vector<uint8_t> code;
    auto bytes = [&](std::initializer_list<uint8_t> ops) { code.insert(code.end(), ops); };
    auto dword = [&](uint32_t v) { for (int i = 0; i < 4; ++i) code.push_back(uint8_t(v >> (i * 8))); };
    auto qword = [&](uintptr_t v) { for (int i = 0; i < 8; ++i) code.push_back(uint8_t(v >> (i * 8))); };
    bytes({ 0x48, 0x83, 0xEC, 0x28 });
    bytes({ 0x48, 0xB9 }); qword(detector);
    bytes({ 0xBA }); dword(distanceBits);
    bytes({ 0x66, 0x0F, 0x6E, 0xCA }); 
    bytes({ 0x49, 0xB8 }); qword(player);
    bytes({ 0x48, 0xB8 }); qword(fnAbs);
    bytes({ 0xFF, 0xD0 });
    bytes({ 0x48, 0xB8 }); qword(doneSlot);
    bytes({ 0x48, 0xC7, 0x00, 0x01, 0x00, 0x00, 0x00 });
    bytes({ 0x48, 0x83, 0xC4, 0x28 });
    bytes({ 0xC3 });
    if (!injector.fire(code)) {
        injector.free_remote(doneSlot);
        return false;
    }
    uint64_t done = 0;
    for (int attempt = 0; attempt < 400 && !done; ++attempt) {
        Sleep(5);
        injector.read_remote(doneSlot, &done, sizeof(done));
    }
    injector.free_remote(doneSlot);
    return done == 1;
}

static std::uintptr_t miscNativeUserdata(HANDLE handle, std::uintptr_t table, const std::string& key)
{
    const std::uintptr_t userdata = miscBridgeValue(handle, table, key, offsets::TagUserdata);
    if (!miscValidPtr(userdata) || miscRead<uint8_t>(handle, userdata) != offsets::TagUserdata)
        throw std::runtime_error("signals: invalid userdata");
    const std::uintptr_t native = miscRead<std::uintptr_t>(handle, userdata + 0x10);
    if (!miscValidPtr(native))
        throw std::runtime_error("signals: native pointer unavailable");
    return native;
}

static std::uintptr_t miscArrayTable(HANDLE handle, std::uintptr_t table, size_t index, uint32_t expectedTag)
{
    const int32_t size = miscRead<int32_t>(handle, table + offsets::TableSizeArray);
    const std::uintptr_t array = miscRead<std::uintptr_t>(handle, table + offsets::TableArray);
    if (index == 0 || size < 0 || index > static_cast<size_t>(size) || !miscValidPtr(array))
        return 0;
    const std::uintptr_t slot = array + (index - 1) * g_tvalueSize;
    if (miscRead<uint32_t>(handle, slot + g_tvalueTagOff) != expectedTag)
        return 0;
    const std::uintptr_t value = miscRead<std::uintptr_t>(handle, slot + g_tvalueValueOff);
    return miscValidPtr(value) ? value : 0;
}

static std::uintptr_t miscWeakObject(HANDLE handle, std::uintptr_t connection)
{
    const std::uintptr_t wrapper = miscRead<std::uintptr_t>(handle, connection + offsets::ConnectionSlotWrapper);
    const std::uintptr_t self = miscRead<std::uintptr_t>(handle, connection + offsets::ConnectionSlotWrapperSelf);
    if (miscValidPtr(wrapper) && miscValidPtr(self) && wrapper == self + 0x18) {
        std::uintptr_t weak = miscRead<std::uintptr_t>(handle, wrapper + offsets::SlotWeakObjectRef);
        if (miscValidPtr(weak))
            return weak;
        weak = miscRead<std::uintptr_t>(handle, wrapper + 0x48);
        if (miscValidPtr(weak))
            return weak;
    }
    const std::uintptr_t first = miscRead<std::uintptr_t>(handle, connection + 0x68);
    const std::uintptr_t second = miscValidPtr(first) ? miscRead<std::uintptr_t>(handle, first + 8) : 0;
    const std::uintptr_t weak = miscValidPtr(second) ? miscRead<std::uintptr_t>(handle, second + offsets::SlotWeakObjectRef) : 0;
    return miscValidPtr(weak) ? weak : 0;
}

static std::uintptr_t miscRegistryValue(HANDLE handle, std::uintptr_t state, int32_t reference, uint32_t expectedTag)
{
    if (reference <= 0)
        return 0;
    const std::uintptr_t global = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
    if (!miscValidPtr(global))
        return 0;
    const std::uintptr_t registrySlot = global + offsets::GlobalRegistry;
    const std::uintptr_t registry = miscRead<std::uintptr_t>(handle, registrySlot + g_tvalueValueOff);
    if (!miscValidPtr(registry) || miscRead<uint32_t>(handle, registrySlot + g_tvalueTagOff) != offsets::TagTable)
        return 0;
    const std::uintptr_t array = miscRead<std::uintptr_t>(handle, registry + offsets::TableArray);
    const int32_t size = miscRead<int32_t>(handle, registry + offsets::TableSizeArray);
    if (reference > size || !miscValidPtr(array))
        return 0;
    const std::uintptr_t slot = array + static_cast<size_t>(reference - 1) * g_tvalueSize;
    if (miscRead<uint32_t>(handle, slot + g_tvalueTagOff) != expectedTag)
        return 0;
    const std::uintptr_t value = miscRead<std::uintptr_t>(handle, slot + g_tvalueValueOff);
    return miscValidPtr(value) && miscRead<uint8_t>(handle, value) == expectedTag ? value : 0;
}

static int miscClosureValueScore(HANDLE handle, std::uintptr_t closure)
{
    if (!miscValidPtr(closure) || miscRead<uint8_t>(handle, closure) != offsets::TValueFunctionTag)
        return -1;
    return miscRead<uint8_t>(handle, closure + offsets::ClosureIsC) == 0 ? 4 : 1;
}

static bool miscResolveCallbackStruct(HANDLE handle, std::uintptr_t state, std::uintptr_t globalState,
    std::int32_t reference, std::uintptr_t thread, std::uintptr_t stateField,
    std::uintptr_t& closureOut, int& scoreOut)
{
    if (reference <= 0 || reference > 1000000)
        return false;
    if (!miscValidPtr(thread) || miscRead<uint8_t>(handle, thread) != offsets::TagThread)
        return false;
    std::uintptr_t candidates[4] = { state, 0, 0, 0 };
    size_t count = 1;
    auto addState = [&](std::uintptr_t candidate) {
        if (!miscValidPtr(candidate))
            return;
        for (size_t i = 0; i < count; ++i)
            if (candidates[i] == candidate)
                return;
        if (count < 4)
            candidates[count++] = candidate;
    };
    addState(thread);
    if (miscValidPtr(stateField) && miscRead<uint8_t>(handle, stateField) == offsets::TagThread)
        addState(stateField);
    if (miscValidPtr(globalState)) {
        const std::uintptr_t mainThread = miscRead<std::uintptr_t>(handle, globalState + offsets::GlobalMainThread);
        if (miscValidPtr(mainThread) && miscRead<uint8_t>(handle, mainThread) == offsets::TagThread)
            addState(mainThread);
    }
    std::uintptr_t closure = 0;
    for (size_t i = 0; i < count && !closure; ++i)
        closure = miscRegistryValue(handle, candidates[i], reference, offsets::TValueFunctionTag);
    if (!closure)
        return false;
    const int score = miscClosureValueScore(handle, closure);
    if (score < 0)
        return false;
    int total = score;
    if (miscValidPtr(globalState)) {
        if (miscValidPtr(stateField) && stateField == globalState)
            total += 3;
        const std::uintptr_t threadGlobal = miscRead<std::uintptr_t>(handle, thread + offsets::LuaGlobal);
        if (threadGlobal == globalState)
            total += 3;
    }
    closureOut = closure;
    scoreOut = total;
    return true;
}

static bool miscReadRegionBest(HANDLE handle, std::uintptr_t address, size_t desired, std::vector<uint8_t>& out)
{
    out.clear();
    if (!miscPlausibleAddress(address))
        return false;
    static constexpr size_t fallbackSizes[] = { 0x800, 0x600, 0x400, 0x300, 0x200, 0x100, 0x80, 0x40 };
    if (desired == 0)
        desired = 0x600;
    size_t attempts[9] = { desired, 0, 0, 0, 0, 0, 0, 0, 0 };
    size_t attemptCount = 1;
    for (size_t size : fallbackSizes) {
        if (size > desired)
            continue;
        bool duplicate = false;
        for (size_t i = 0; i < attemptCount; ++i)
            if (attempts[i] == size)
                duplicate = true;
        if (!duplicate && attemptCount < 9)
            attempts[attemptCount++] = size;
    }
    for (size_t i = 0; i < attemptCount; ++i) {
        const size_t size = attempts[i];
        if (size < 0x38)
            continue;
        std::vector<uint8_t> buffer(size);
        SIZE_T got = 0;
        if (ReadProcessMemory(handle, reinterpret_cast<LPCVOID>(address), buffer.data(), size, &got) && got == size) {
            out = std::move(buffer);
            return true;
        }
    }
    return false;
}

static void miscConsiderCallbackStruct(HANDLE handle, std::uintptr_t state, std::uintptr_t globalState,
    std::uintptr_t base, std::uintptr_t& bestClosure, int& bestScore)
{
    if (!miscValidPtr(base))
        return;
    const std::int32_t reference = miscRead<std::int32_t>(handle, base + offsets::PropertiesFunctionRefIdOffset);
    if (reference <= 0 || reference > 1000000)
        return;
    const std::uintptr_t thread = miscRead<std::uintptr_t>(handle, base + offsets::PropertiesCallbackThreadOffset);
    if (!miscValidPtr(thread))
        return;
    const std::uintptr_t stateField = miscRead<std::uintptr_t>(handle, base + offsets::PropertiesLuaStateGlobalOffset);
    std::uintptr_t closure = 0;
    int score = 0;
    if (!miscResolveCallbackStruct(handle, state, globalState, reference, thread, stateField, closure, score))
        return;
    if (score > bestScore) {
        bestScore = score;
        bestClosure = closure;
    }
}

static std::uintptr_t miscFindCallbackClosure(HANDLE handle, std::uintptr_t state, std::uintptr_t instance)
{
    if (!miscValidPtr(state) || !miscValidPtr(instance))
        return 0;
    const std::uintptr_t globalState = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
    std::uintptr_t bestClosure = 0;
    int bestScore = -1;

    std::unordered_set<std::uintptr_t> scannedRegions;
    size_t regionBudget = 96;
    std::function<void(std::uintptr_t, size_t, int)> scanRegion = [&](std::uintptr_t region, size_t desired, int depth) {
        if (!miscValidPtr(region) || regionBudget == 0 || !scannedRegions.insert(region).second)
            return;
        --regionBudget;
        std::vector<uint8_t> buffer;
        if (!miscReadRegionBest(handle, region, desired, buffer) || buffer.size() < 0x38)
            return;

        for (size_t off = 0; off + 0x38 <= buffer.size(); off += 8) {
            std::int32_t reference = 0;
            std::memcpy(&reference, buffer.data() + off + offsets::PropertiesFunctionRefIdOffset, 4);
            if (reference <= 0 || reference > 1000000)
                continue;
            std::uintptr_t thread = 0;
            std::memcpy(&thread, buffer.data() + off + offsets::PropertiesCallbackThreadOffset, sizeof(thread));
            if (!miscValidPtr(thread))
                continue;
            if (miscRead<uint8_t>(handle, thread) != offsets::TagThread)
                continue;
            miscConsiderCallbackStruct(handle, state, globalState, region + off, bestClosure, bestScore);
        }

        if (depth > 0) {
            size_t children = 0;
            const size_t limit = buffer.size() < 0x500 ? buffer.size() : 0x500;
            for (size_t off = 0; off + sizeof(std::uintptr_t) <= limit && children < 8; off += 8) {
                std::uintptr_t pointer = 0;
                std::memcpy(&pointer, buffer.data() + off, sizeof(pointer));
                if (!miscValidPtr(pointer) || pointer == region || pointer >= 0x7ff000000000ULL)
                    continue;
                if (scannedRegions.find(pointer) != scannedRegions.end())
                    continue;
                ++children;
                scanRegion(pointer, 0x300, depth - 1);
            }
        }
    };

    scanRegion(instance, 0x800, 2);

    if (bestClosure == 0) {
        auto scanValues = [&](std::uintptr_t region, size_t size) {
            if (!miscValidPtr(region) || size < g_tvalueSize)
                return;
            std::vector<uint8_t> buffer;
            if (!miscReadRegionBest(handle, region, size, buffer))
                return;
            for (size_t off = 0; off + g_tvalueSize <= buffer.size(); off += 8) {
                std::uint32_t tag = 0;
                std::uintptr_t value = 0;
                std::memcpy(&tag, buffer.data() + off + g_tvalueValueOff + g_tvalueTagOff, sizeof(tag));
                if (tag != offsets::TValueFunctionTag)
                    continue;
                std::memcpy(&value, buffer.data() + off + g_tvalueValueOff, sizeof(value));
                const int score = miscClosureValueScore(handle, value);
                if (score >= 0 && score > bestScore) {
                    bestScore = score;
                    bestClosure = value;
                }
            }
        };
        scanValues(instance, 0x600);
        if (bestClosure == 0) {
            std::vector<uint8_t> first;
            if (miscReadRegionBest(handle, instance, 0x600, first)) {
                size_t children = 0;
                for (size_t off = 0; off + 8 <= first.size() && children < 32; off += 8) {
                    std::uintptr_t pointer = 0;
                    std::memcpy(&pointer, first.data() + off, sizeof(pointer));
                    if (!miscValidPtr(pointer) || pointer == instance || pointer >= 0x7ff000000000ULL)
                        continue;
                    ++children;
                    scanValues(pointer, 0x300);
                    if (bestClosure != 0)
                        break;
                }
            }
        }
    }
    return bestClosure;
}

static std::uintptr_t miscConnectionFunction(HANDLE handle, std::uintptr_t state, std::uintptr_t weak)
{
    if (!miscValidPtr(weak))
        return 0;
    const int32_t functionId = miscRead<int32_t>(handle, weak + offsets::SlotFunctionId);
    if (std::uintptr_t closure = miscRegistryValue(handle, state, functionId, offsets::TValueFunctionTag))
        return closure;
    return miscRegistryValue(handle, state, miscRead<int32_t>(handle, weak), offsets::TValueFunctionTag);
}

static bool miscReplaceField(HANDLE handle, std::uintptr_t table, const std::string& key, uint32_t expectedTag, std::uintptr_t value)
{
    if (!value)
        return false;
    const std::uintptr_t node = miscBridgeNode(handle, table, key, nullptr);
    if (!node)
        return false;
    return write_memory<std::uintptr_t>(node + g_tvalueValueOff, value, handle) &&
        write_memory<uint32_t>(node + g_tvalueValueOff + g_tvalueTagOff, expectedTag, handle);
}

static std::uintptr_t miscParseHex(const std::string& value)
{
    std::uintptr_t result = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result, 16);
    return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() ? result : 0;
}

static std::vector<std::string> miscFields(const std::string& payload)
{
    std::vector<std::string> result;
    size_t start = 0;
    while (true) {
        const size_t next = payload.find('\n', start);
        if (next == std::string::npos) {
            result.push_back(payload.substr(start));
            return result;
        }
        result.push_back(payload.substr(start, next - start));
        start = next + 1;
    }
}





static bool miscWriteNumber(HANDLE handle, std::uintptr_t table, const char* key, double value)
{
    const std::uintptr_t node = miscBridgeNode(handle, table, key, nullptr);
    if (!node || !miscValidPtr(node))
        return false;
    if (miscRead<uint32_t>(handle, node + g_tvalueValueOff + g_tvalueTagOff) != offsets::TValueNumberTag)
        return false;
    return write_memory<double>(node + g_tvalueValueOff, value, handle);
}

static bool miscReadNumber(HANDLE handle, std::uintptr_t table, const char* key, double* out)
{
    const std::uintptr_t node = miscBridgeNode(handle, table, key, nullptr);
    if (!node || !miscValidPtr(node))
        return false;
    if (miscRead<uint32_t>(handle, node + g_tvalueValueOff + g_tvalueTagOff) != offsets::TValueNumberTag)
        return false;
    if (out)
        *out = miscRead<double>(handle, node + g_tvalueValueOff);
    return true;
}




template <typename Fn>
static void miscForEachTableValue(HANDLE handle, std::uintptr_t table, Fn&& fn)
{
    if (!g_miscLayout || !miscIsTable(handle, table))
        return;
    const MiscTableLayout& layout = *g_miscLayout;
    const uint8_t logSize = miscRead<uint8_t>(handle, table + offsets::TableLsizenode);
    if (logSize > 16)
        return;
    const std::uintptr_t nodes = miscRead<std::uintptr_t>(handle, table + layout.nodesOff);
    if (!miscValidPtr(nodes))
        return;
    const size_t count = size_t{ 1 } << logSize;
    const size_t bytes = count * layout.stride;
    if (bytes == 0 || bytes > (1 << 20))
        return;
    std::vector<uint8_t> snapshot(bytes);
    if (!miscReadBytes(handle, nodes, snapshot.data(), bytes))
        return;
    for (size_t i = 0; i < count; ++i) {
        const size_t nodeOff = i * layout.stride;
        uint32_t keyTag = 0, valueTag = 0;
        uintptr_t value = 0;
        std::memcpy(&keyTag, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueTagOff, 4);
        if ((keyTag & 0xF) != offsets::TagString)
            continue;
        std::memcpy(&valueTag, snapshot.data() + nodeOff + g_tvalueValueOff + g_tvalueTagOff, 4);
        if (valueTag != offsets::TagTable)
            continue;
        std::memcpy(&value, snapshot.data() + nodeOff + g_tvalueValueOff, 8);
        if (!miscIsTable(handle, value))
            continue;
        fn(value);
    }
}



static std::uintptr_t miscFindInstanceCache(HANDLE handle, std::uintptr_t state, std::uintptr_t moduleBase, int32_t* keyExtraOut)
{
    if (!g_miscLayout)
        return 0;
    const std::uintptr_t global = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
    if (!miscValidPtr(global))
        return 0;
    const std::uintptr_t registrySlot = global + offsets::GlobalRegistry;
    if (miscRead<uint32_t>(handle, registrySlot + g_tvalueValueOff + g_tvalueTagOff) != offsets::TagTable)
        return 0;
    const std::uintptr_t registry = miscRead<std::uintptr_t>(handle, registrySlot + g_tvalueValueOff);
    if (!miscIsTable(handle, registry))
        return 0;
    const MiscTableLayout& layout = *g_miscLayout;
    const uint8_t logSize = miscRead<uint8_t>(handle, registry + offsets::TableLsizenode);
    const std::uintptr_t nodes = miscRead<std::uintptr_t>(handle, registry + layout.nodesOff);
    if (logSize > 16 || !miscValidPtr(nodes))
        return 0;
    const size_t count = size_t{ 1 } << logSize;
    const size_t bytes = count * layout.stride;
    if (bytes == 0 || bytes > (1 << 20))
        return 0;
    std::vector<uint8_t> snapshot(bytes);
    if (!miscReadBytes(handle, nodes, snapshot.data(), bytes))
        return 0;
    for (size_t i = 0; i < count; ++i) {
        const size_t nodeOff = i * layout.stride;
        uint32_t keyTag = 0, valueTag = 0;
        uintptr_t key = 0, value = 0;
        std::memcpy(&keyTag, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueTagOff, 4);
        std::memcpy(&key, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueValueOff, 8);
        if ((keyTag & 0xF) != 2 || key != moduleBase + offsets::PushInstance)
            continue;
        if (keyExtraOut)
            std::memcpy(keyExtraOut, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueValueOff + sizeof(uintptr_t), 4);
        std::memcpy(&valueTag, snapshot.data() + nodeOff + g_tvalueValueOff + g_tvalueTagOff, 4);
        std::memcpy(&value, snapshot.data() + nodeOff + g_tvalueValueOff, 8);
        if (valueTag == offsets::TagTable && miscIsTable(handle, value))
            return value;
        return 0;
    }
    return 0;
}


static std::uintptr_t miscFindCachedUserdata(HANDLE handle, std::uintptr_t state, std::uintptr_t moduleBase, std::uintptr_t native)
{
    if (!g_miscLayout || !miscValidPtr(native))
        return 0;
    const std::uintptr_t cache = miscFindInstanceCache(handle, state, moduleBase, nullptr);
    if (!cache)
        return 0;
    const MiscTableLayout& layout = *g_miscLayout;
    const uint8_t logSize = miscRead<uint8_t>(handle, cache + offsets::TableLsizenode);
    const std::uintptr_t nodes = miscRead<std::uintptr_t>(handle, cache + layout.nodesOff);
    if (logSize > 20 || !miscValidPtr(nodes))
        return 0;
    const size_t count = size_t{ 1 } << logSize;
    const size_t bytes = count * layout.stride;
    if (bytes == 0 || bytes > (8 << 20))
        return 0;
    std::vector<uint8_t> snapshot(bytes);
    if (!miscReadBytes(handle, nodes, snapshot.data(), bytes))
        return 0;
    for (size_t i = 0; i < count; ++i) {
        const size_t nodeOff = i * layout.stride;
        uint32_t keyTag = 0, valueTag = 0;
        uintptr_t key = 0, value = 0;
        std::memcpy(&keyTag, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueTagOff, 4);
        std::memcpy(&key, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueValueOff, 8);
        std::memcpy(&valueTag, snapshot.data() + nodeOff + g_tvalueValueOff + g_tvalueTagOff, 4);
        std::memcpy(&value, snapshot.data() + nodeOff + g_tvalueValueOff, 8);
        if ((keyTag & 0xF) != 2 || key != native || valueTag != offsets::TagUserdata)
            continue;
        if (miscValidPtr(value) && miscRead<uint8_t>(handle, value) == offsets::TagUserdata)
            return value;
    }
    return 0;
}



static std::uintptr_t miscResolveUserdata(RemoteInjector& injector, std::uintptr_t pushInstanceFn, std::uintptr_t loader, std::uintptr_t native)
{
    if (!pushInstanceFn || !miscValidPtr(loader) || !miscValidPtr(native))
        return 0;
    std::uintptr_t originalTop = 0;
    if (!injector.read_remote(loader + offsets::LuaTop, &originalTop, sizeof(originalTop)) || !miscValidPtr(originalTop))
        return 0;
    const std::uintptr_t nativeSlot = injector.alloc_remote(sizeof(std::uintptr_t), PAGE_READWRITE);
    if (!nativeSlot)
        return 0;
    std::uintptr_t userdata = 0;
    if (injector.write_remote(nativeSlot, &native, sizeof(native)) &&
        miscCallAbsolute(injector, pushInstanceFn, loader, nativeSlot)) {
        std::uintptr_t pushedTop = 0;
        if (injector.read_remote(loader + offsets::LuaTop, &pushedTop, sizeof(pushedTop)) &&
            pushedTop == originalTop + g_tvalueSize) {
            const std::uintptr_t slot = pushedTop - g_tvalueSize;
            uintptr_t value = 0;
            uint32_t tag = 0;
            if (injector.read_remote(slot + g_tvalueValueOff, &value, sizeof(value)) &&
                injector.read_remote(slot + g_tvalueValueOff + g_tvalueTagOff, &tag, sizeof(tag)) &&
                tag == offsets::TagUserdata && miscValidPtr(value))
                userdata = value;
        }
        std::uintptr_t restore = originalTop;
        injector.write_remote(loader + offsets::LuaTop, &restore, sizeof(restore));
    }
    injector.free_remote(nativeSlot);
    return userdata;
}



static bool miscThreadScriptUserdata(HANDLE handle, std::uintptr_t state, std::uintptr_t moduleBase,
    std::uintptr_t request, bool cachedOnly, RemoteInjector* injector,
    std::uintptr_t pushInstanceFn, std::uintptr_t& userdataOut)
{
    userdataOut = 0;
    const std::uintptr_t thread = miscBridgeValue(handle, request, "thread", 9u);
    if (!miscValidPtr(thread) || miscRead<uint8_t>(handle, thread) != 9u)
        return false;
    const std::uintptr_t extra = miscRead<std::uintptr_t>(handle, thread + offsets::LuaUserdata);
    if (!miscValidPtr(extra))
        return false;
    const std::uintptr_t script = miscRead<std::uintptr_t>(handle, extra + offsets::ExtraScript);
    const std::uintptr_t reference = miscRead<std::uintptr_t>(handle, extra + offsets::ExtraScriptRef);
    const int32_t uses = miscValidPtr(reference) ? miscRead<int32_t>(handle, reference + offsets::RefUses) : 0;

    if (!miscValidPtr(script) || !miscValidPtr(reference) || uses <= 0)
        return false;
    std::uintptr_t userdata = miscFindCachedUserdata(handle, state, moduleBase, script);
    if (!userdata && !cachedOnly && injector && injector->ready()) {
        const std::uintptr_t loader = miscBridgeValue(handle, request, "loader", 9u);
        if (miscValidPtr(loader) && miscRead<uint8_t>(handle, loader) == 9u)
            userdata = miscResolveUserdata(*injector, pushInstanceFn, loader, script);
    }
    userdataOut = userdata;
    return userdata != 0;
}

static bool miscPublishThreadScript(HANDLE handle, std::uintptr_t state, std::uintptr_t moduleBase,
    std::uintptr_t request, bool cachedOnly, RemoteInjector* injector, std::uintptr_t pushInstanceFn)
{
    std::uintptr_t userdata = 0;
    if (!miscThreadScriptUserdata(handle, state, moduleBase, request, cachedOnly, injector, pushInstanceFn, userdata))
        return false;
    const std::uintptr_t resultNode = miscBridgeNode(handle, request, "result", nullptr);
    return resultNode &&
        write_memory<std::uintptr_t>(resultNode + g_tvalueValueOff, userdata, handle) &&
        write_memory<uint32_t>(resultNode + g_tvalueValueOff + g_tvalueTagOff, offsets::TagUserdata, handle);
}



static bool miscPublishNamecallMethod(HANDLE handle, std::uintptr_t request, int32_t& lengthOut)
{
    lengthOut = 0;
    const std::uintptr_t thread = miscBridgeValue(handle, request, "thread", 9u);
    if (!miscValidPtr(thread) || miscRead<uint8_t>(handle, thread) != 9u)
        throw std::runtime_error("getnamecallmethod: thread expected");
    const std::uintptr_t stringObject = miscRead<std::uintptr_t>(handle, thread + offsets::LuaNamecall);
    if (!miscValidPtr(stringObject))
        return true;
    const int32_t rawLength = miscRead<int32_t>(handle, stringObject + offsets::TStringLen);
    if (rawLength <= 0 || rawLength > 256)
        return true;
    const std::uintptr_t result = miscBridgeValue(handle, request, "result", offsets::TagTable);
    if (!miscIsTable(handle, result))
        throw std::runtime_error("getnamecallmethod: result buffer unavailable");
    const int32_t capacity = miscRead<int32_t>(handle, result + offsets::TableSizeArray);
    const std::uintptr_t array = miscRead<std::uintptr_t>(handle, result + offsets::TableArray);
    if (capacity < rawLength || !miscValidPtr(array))
        throw std::runtime_error("getnamecallmethod: the result buffer is too small");
    std::string bytes(static_cast<size_t>(rawLength), '\0');
    if (!miscReadBytes(handle, stringObject + offsets::TStringData, bytes.data(), bytes.size()))
        throw std::runtime_error("getnamecallmethod: the name could not be read");
    for (int32_t index = 0; index < rawLength; ++index) {
        const std::uintptr_t target = array + static_cast<size_t>(index) * g_tvalueSize;
        const double byteValue = static_cast<double>(static_cast<uint8_t>(bytes[static_cast<size_t>(index)]));
        if (!write_memory<double>(target + g_tvalueValueOff, byteValue, handle) ||
            !write_memory<uint32_t>(target + g_tvalueValueOff + g_tvalueTagOff, offsets::TValueNumberTag, handle))
            throw std::runtime_error("getnamecallmethod: the name could not be delivered");
    }
    lengthOut = rawLength;
    return true;
}

static std::unordered_map<std::uint64_t, std::uintptr_t> g_knownConnections;
static std::unordered_set<std::uint64_t> g_suppressedConnections;







struct MiscOnceRegion
{
    int region = 0;
    size_t offset = 0;
    size_t size = 0;
    std::array<uint8_t, 4> normal{};
    std::array<uint8_t, 4> once{};
    bool strong = false;
};

static std::uintptr_t miscOnceRegionBase(HANDLE handle, std::uintptr_t connection, int region)
{
    if (region == 0)
        return connection;
    if (region == 1)
        return miscRead<std::uintptr_t>(handle, connection + offsets::ConnectionSlotWrapperSelf);
    if (region == 2)
        return miscWeakObject(handle, connection);
    return 0;
}

static void miscCollectOnceRegions(HANDLE handle, const std::array<std::uintptr_t, 4>& bases,
    int region, size_t limit, std::vector<MiscOnceRegion>& out)
{
    std::array<std::vector<uint8_t>, 4> blobs;
    for (size_t i = 0; i < 4; ++i) {
        if (!miscValidPtr(bases[i]))
            return;
        blobs[i].resize(limit);
        if (!miscReadBytes(handle, bases[i], blobs[i].data(), limit))
            return;
    }
    
    for (size_t off = 0; off + 4 <= limit; off += 4) {
        uint32_t n1 = 0, n2 = 0, o1 = 0, o2 = 0;
        std::memcpy(&n1, blobs[0].data() + off, 4);
        std::memcpy(&n2, blobs[1].data() + off, 4);
        std::memcpy(&o1, blobs[2].data() + off, 4);
        std::memcpy(&o2, blobs[3].data() + off, 4);
        if (n1 != n2 || o1 != o2 || n1 == o1)
            continue;
        if (n1 > 8 || o1 > 8)
            continue;
        MiscOnceRegion candidate;
        candidate.region = region;
        candidate.offset = off;
        candidate.size = 4;
        std::memcpy(candidate.normal.data(), &n1, 4);
        std::memcpy(candidate.once.data(), &o1, 4);
        candidate.strong = (n1 == 0 && o1 == 1);
        out.push_back(candidate);
    }
    
    for (size_t off = 0; off < limit; ++off) {
        const uint8_t n1 = blobs[0][off], n2 = blobs[1][off];
        const uint8_t o1 = blobs[2][off], o2 = blobs[3][off];
        if (n1 != n2 || o1 != o2 || n1 == o1)
            continue;
        if (n1 > 8 || o1 > 8)
            continue;
        MiscOnceRegion candidate;
        candidate.region = region;
        candidate.offset = off;
        candidate.size = 1;
        candidate.normal[0] = n1;
        candidate.once[0] = o1;
        candidate.strong = (n1 == 0 && o1 == 1);
        out.push_back(candidate);
    }
}

static std::vector<MiscOnceRegion> miscDetectOnceRegions(HANDLE handle, std::uintptr_t probeTable)
{
    std::vector<MiscOnceRegion> all;
    if (!miscIsTable(handle, probeTable))
        return all;
    std::array<std::uintptr_t, 4> probes{};
    try {
        probes[0] = miscNativeUserdata(handle, probeTable, "n1");
        probes[1] = miscNativeUserdata(handle, probeTable, "n2");
        probes[2] = miscNativeUserdata(handle, probeTable, "o1");
        probes[3] = miscNativeUserdata(handle, probeTable, "o2");
    } catch (const std::exception&) {
        return all;
    }
    for (int region = 0; region < 3; ++region) {
        std::array<std::uintptr_t, 4> bases{};
        for (size_t i = 0; i < 4; ++i)
            bases[i] = miscOnceRegionBase(handle, probes[i], region);
        miscCollectOnceRegions(handle, bases, region, region == 1 ? 0x180 : 0x100, all);
    }
    bool hasStrong = false;
    for (const auto& candidate : all)
        if (candidate.strong)
            hasStrong = true;
    std::vector<MiscOnceRegion> result;
    for (const auto& candidate : all)
        if (candidate.strong == hasStrong)
            result.push_back(candidate);
    return result;
}

static bool miscConnectionIsOnce(HANDLE handle, std::uintptr_t connection,
    const std::vector<MiscOnceRegion>& regions)
{
    if (regions.empty())
        return false;
    for (const auto& region : regions) {
        const std::uintptr_t base = miscOnceRegionBase(handle, connection, region.region);
        if (!miscValidPtr(base))
            return false;
        std::array<uint8_t, 4> bytes{};
        if (!miscReadBytes(handle, base + region.offset, bytes.data(), region.size))
            return false;
        if (std::memcmp(bytes.data(), region.once.data(), region.size) != 0)
            return false;
    }
    return true;
}



static bool miscReadLuaString(HANDLE handle, std::uintptr_t text, std::string& out)
{
    out.clear();
    if (!miscValidPtr(text) || miscRead<uint8_t>(handle, text) != offsets::TagString)
        return false;
    const uint32_t length = miscRead<uint32_t>(handle, text + offsets::TStringLen);
    if (length > 10u * 1024u * 1024u)
        return false;
    out.assign(length, '\0');
    return length == 0 || miscReadBytes(handle, text + offsets::TStringData, out.data(), length);
}



static bool miscReadProtectedString(HANDLE handle, std::uintptr_t stringObject, std::string& out)
{
    out.clear();
    if (!miscValidPtr(stringObject))
        return false;
    const uint64_t length = miscRead<uint64_t>(handle, stringObject + 0x10);
    const uint64_t capacity = miscRead<uint64_t>(handle, stringObject + 0x18);
    if (length == 0 || length > 10ull * 1024ull * 1024ull || capacity < length)
        return false;
    std::uintptr_t data = stringObject;
    if (capacity > 0xf) {
        data = miscRead<std::uintptr_t>(handle, stringObject);
        if (!miscValidPtr(data))
            return false;
    }
    out.assign(static_cast<size_t>(length), '\0');
    if (!miscReadBytes(handle, data, out.data(), out.size()))
        return false;
    
    return miscRead<uint64_t>(handle, stringObject + 0x10) == length &&
        miscRead<uint64_t>(handle, stringObject + 0x18) == capacity &&
        (capacity <= 0xf || miscRead<std::uintptr_t>(handle, stringObject) == data);
}

static uint8_t miscConsumerBytecodeVersion()
{
    static const uint8_t version = [] {
        const std::string probe = Luau::compile("return 0");
        return probe.empty() ? uint8_t{ 0 } : static_cast<uint8_t>(probe.front());
    }();
    return version;
}




static bool miscDecodeHolderPayload(std::string_view raw, std::string& bytecodeOut)
{
    bytecodeOut.clear();
    if (raw.empty())
        return false;
    static constexpr uint8_t holderHeader[8] = { 0x52, 0x7a, 0x10, 0x4a, 0x5b, 0x32, 0x09, 0xe0 };
    std::string payload;
    if (raw.size() > sizeof(holderHeader) && std::memcmp(raw.data(), holderHeader, sizeof(holderHeader)) == 0)
        payload.assign(raw.data() + sizeof(holderHeader), raw.size() - sizeof(holderHeader));
    else {
        std::string decoded = decompress(raw);
        if (!decoded.empty())
            payload = std::move(decoded);
        else
            payload.assign(raw.data(), raw.size());
    }
    if (payload.empty())
        return false;
    const uint8_t version = static_cast<uint8_t>(payload[0]);
    if (version < 3 || version > 31)
        return false;
    if (version >= 4 && payload.size() > 1) {
        const uint8_t typesVersion = static_cast<uint8_t>(payload[1]);
        if (typesVersion < 1 || typesVersion > 31)
            return false;
    }
    bytecodeOut = std::move(payload);
    return true;
}

static bool miscReadScriptBytecode(HANDLE handle, std::uintptr_t instance, const std::string& className, std::string& bytecodeOut)
{
    bytecodeOut.clear();
    const std::uintptr_t holderOffset = (className == "ModuleScript") ? offsets::ModuleScriptEmbedded
        : offsets::LocalScriptEmbedded;
    auto tryInstance = [&](std::uintptr_t holderOffsetCandidate) -> bool {
        const std::uintptr_t holder = miscRead<std::uintptr_t>(handle, instance + holderOffsetCandidate);
        if (!miscValidPtr(holder))
            return false;
        
        
        for (const std::uintptr_t stringObjectOffset : { std::uintptr_t(0x18), std::uintptr_t(0x10) }) {
            std::string raw;
            if (!miscReadProtectedString(handle, holder + stringObjectOffset, raw))
                continue;
            if (miscDecodeHolderPayload(raw, bytecodeOut)) {
                if (const uint8_t consumer = miscConsumerBytecodeVersion())
                    bytecodeOut[0] = static_cast<char>(consumer);
                return true;
            }
        }
        return false;
    };
    if (tryInstance(holderOffset))
        return true;
    
    for (std::uintptr_t offset = 0x100; offset <= 0x240; offset += sizeof(std::uintptr_t)) {
        if (offset == holderOffset)
            continue;
        if (tryInstance(offset))
            return true;
    }
    return false;
}

static bool miscReadScriptContainer(HANDLE handle, std::uintptr_t instance, const std::string& className, std::string& containerOut)
{
    containerOut.clear();
    const std::uintptr_t preferred = className == "ModuleScript" ? offsets::ModuleScriptEmbedded : offsets::LocalScriptEmbedded;
    auto tryHolder = [&](std::uintptr_t offset) -> bool {
        const std::uintptr_t holder = miscRead<std::uintptr_t>(handle, instance + offset);
        if (!miscValidPtr(holder))
            return false;
        std::string raw;
        if (!miscReadProtectedString(handle, holder + 0x18, raw) &&
            !miscReadProtectedString(handle, holder + 0x10, raw))
            return false;
        std::string decoded;
        if (raw.empty() || !miscDecodeHolderPayload(raw, decoded))
            return false;
        containerOut = std::move(raw);
        return true;
    };
    if (tryHolder(preferred))
        return true;
    for (std::uintptr_t offset = 0x100; offset <= 0x240; offset += sizeof(std::uintptr_t)) {
        if (offset != preferred && tryHolder(offset))
            return true;
    }
    return false;
}




static bool miscWriteBytes(HANDLE handle, std::uintptr_t address, const void* data, size_t size)
{
    if (size == 0)
        return true;
    DWORD oldProtection = 0;
    if (!VirtualProtectEx(handle, reinterpret_cast<LPVOID>(address), size, PAGE_READWRITE, &oldProtection))
        return false;
    SIZE_T written = 0;
    const bool ok = NtWriteVirtualMemory(handle, reinterpret_cast<PVOID>(address), const_cast<void*>(data), size, &written) == 0 && written == size;
    DWORD restored = 0;
    VirtualProtectEx(handle, reinterpret_cast<LPVOID>(address), size, oldProtection, &restored);
    return ok;
}



struct MiscGcPause
{
    HANDLE handle = nullptr;
    std::uintptr_t global = 0;
    uint64_t threshold = 0;
    uint8_t disabled = 0;
    bool active = false;

    MiscGcPause(HANDLE h, std::uintptr_t state) : handle(h)
    {
        if (!miscValidPtr(state))
            return;
        const std::uintptr_t g = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
        if (!miscValidPtr(g))
            return;
        const uint64_t t = miscRead<uint64_t>(handle, g + offsets::GCthreshold);
        const uint8_t d = miscRead<uint8_t>(handle, g + offsets::GCdisabled);
        if (d > 1)
            return;
        if (!write_memory<uint8_t>(g + offsets::GCdisabled, uint8_t{ 1 }, handle) ||
            !write_memory<uint64_t>(g + offsets::GCthreshold, (std::numeric_limits<uint64_t>::max)(), handle))
            return;
        global = g;
        threshold = t;
        disabled = d;
        active = true;
    }

    ~MiscGcPause()
    {
        if (!active)
            return;
        write_memory<uint64_t>(global + offsets::GCthreshold, threshold, handle);
        write_memory<uint8_t>(global + offsets::GCdisabled, disabled, handle);
    }

    MiscGcPause(const MiscGcPause&) = delete;
    MiscGcPause& operator=(const MiscGcPause&) = delete;
};

struct MiscGcLeaseState
{
    std::mutex mutex;
    std::unordered_set<std::string> leases;
    std::uintptr_t state = 0;
    HANDLE process = nullptr;
    bool paused = false;
    std::uintptr_t global = 0;
    uint64_t threshold = 0;
    uint8_t disabled = 0;
};
static MiscGcLeaseState g_miscGcLeases;

static std::string miscGcLeaseRequest(HANDLE handle, std::uintptr_t state, std::string_view id, bool resume)
{
    if (id.size() != 36)
        throw std::runtime_error("gc: invalid lease id");
    std::lock_guard<std::mutex> lock(g_miscGcLeases.mutex);
    if (g_miscGcLeases.state != state || g_miscGcLeases.process != handle)
    {
        g_miscGcLeases.leases.clear();
        g_miscGcLeases.state = state;
        g_miscGcLeases.process = handle;
        g_miscGcLeases.paused = false;
    }
    if (!resume)
    {
        if (g_miscGcLeases.leases.insert(std::string(id)).second && !g_miscGcLeases.paused)
        {
            const std::uintptr_t global = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
            if (miscValidPtr(global))
            {
                const uint64_t threshold = miscRead<uint64_t>(handle, global + offsets::GCthreshold);
                const uint8_t disabled = miscRead<uint8_t>(handle, global + offsets::GCdisabled);
                if (disabled <= 1 &&
                    write_memory<uint8_t>(global + offsets::GCdisabled, uint8_t{ 1 }, handle) &&
                    write_memory<uint64_t>(global + offsets::GCthreshold, (std::numeric_limits<uint64_t>::max)(), handle))
                {
                    g_miscGcLeases.paused = true;
                    g_miscGcLeases.global = global;
                    g_miscGcLeases.threshold = threshold;
                    g_miscGcLeases.disabled = disabled;
                }
            }
        }
    }
    else
    {
        g_miscGcLeases.leases.erase(std::string(id));
        if (g_miscGcLeases.leases.empty() && g_miscGcLeases.paused)
        {
            write_memory<uint64_t>(g_miscGcLeases.global + offsets::GCthreshold, g_miscGcLeases.threshold, handle);
            write_memory<uint8_t>(g_miscGcLeases.global + offsets::GCdisabled, g_miscGcLeases.disabled, handle);
            g_miscGcLeases.paused = false;
        }
    }
    return "1";
}

static bool miscBridgeNumber(HANDLE handle, std::uintptr_t table, const char* key, double& out, uint32_t* tagOut = nullptr)
{
    uint32_t tag = 0;
    const std::uintptr_t node = miscBridgeNode(handle, table, key, &tag);
    if (tagOut)
        *tagOut = tag;
    if (!node || tag != offsets::TagNumber)
        return false;
    out = miscRead<double>(handle, node + g_tvalueValueOff);
    return true;
}

static std::uint32_t miscReadableTag(HANDLE handle, std::uintptr_t value, std::uint32_t tag)
{
    switch (tag)
    {
    case offsets::TagNil:
    case offsets::TagBoolean:
    case offsets::TagNumber:
    case offsets::TagVector:
        return tag;
    case offsets::TagLightuserdata:
        return value >= 0x10 ? tag : 0;
    case offsets::TagString:
    case offsets::TagTable:
    case offsets::TValueFunctionTag:
    case offsets::TagUserdata:
    case offsets::TagThread:
    case offsets::TagBuffer:
        return miscValidPtr(value) && miscRead<uint8_t>(handle, value) == tag ? tag : 0;
    default:
        return 0;
    }
}

static void miscCopyDebugValue(HANDLE handle, std::uintptr_t source, std::uintptr_t target, bool strict = false)
{
    std::vector<uint8_t> bytes(g_tvalueSize);
    if (!miscReadBytes(handle, source, bytes.data(), bytes.size()))
        throw std::runtime_error("debug: could not read value");
    std::uintptr_t value = 0;
    std::uint32_t tag = 0;
    std::memcpy(&value, bytes.data() + g_tvalueValueOff, sizeof(value));
    std::memcpy(&tag, bytes.data() + g_tvalueValueOff + g_tvalueTagOff, sizeof(tag));
    const std::uint32_t checked = miscReadableTag(handle, value, tag);
    if (strict && checked != tag)
        throw std::runtime_error("debug: replacement is not a live Lua value");
    if (checked != tag || tag == offsets::TagNil)
        std::fill(bytes.begin(), bytes.end(), uint8_t{ 0 });
    if (!miscWriteBytes(handle, target, bytes.data(), bytes.size()))
        throw std::runtime_error("debug: could not write value");
}

static int miscClosureUpvalueCount(HANDLE handle, std::uintptr_t closure)
{
    if (miscRead<uint8_t>(handle, closure + offsets::ClosureIsC) != 0)
        return -1;
    const int count = miscRead<uint8_t>(handle, closure + offsets::ClosureNupvalues);
    const std::uintptr_t proto = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureProto);
    if (!miscValidPtr(proto) || count > 200)
        throw std::runtime_error("debug upvalues: invalid closure storage");
    const uint8_t fromProto = miscRead<uint8_t>(handle, proto + offsets::ProtoNups);
    if (fromProto > count)
        throw std::runtime_error("debug upvalues: invalid closure storage");
    return fromProto;
}



static std::uintptr_t miscUpvalueSlot(HANDLE handle, std::uintptr_t slot)
{
    const uint32_t tag = miscRead<uint32_t>(handle, slot + g_tvalueValueOff + g_tvalueTagOff);
    if (tag < offsets::TagCount)
        return slot;
    const std::uintptr_t upval = miscRead<std::uintptr_t>(handle, slot + g_tvalueValueOff);
    if (!miscValidPtr(upval))
        return slot;
    if (miscRead<uint8_t>(handle, upval) != tag)
        return slot;
    const std::uintptr_t value = miscRead<std::uintptr_t>(handle, upval + 8);
    return miscValidPtr(value) ? value : slot;
}

struct MiscStackFrame
{
    std::uintptr_t base = 0;
    std::uintptr_t top = 0;
    std::uintptr_t function = 0;
};

static MiscStackFrame miscStackFrame(HANDLE handle, std::uintptr_t thread, std::uintptr_t wanted, int occurrence)
{
    if (!miscValidPtr(thread) || miscRead<uint8_t>(handle, thread) != offsets::TagThread ||
        !miscValidPtr(wanted) || miscRead<uint8_t>(handle, wanted) != offsets::TValueFunctionTag ||
        occurrence < 1 || occurrence > 256 ||
        miscRead<uint8_t>(handle, wanted + offsets::ClosureIsC) != 0)
        throw std::runtime_error("debug stack: a live Lua frame is required");

    const std::uintptr_t ci = miscRead<std::uintptr_t>(handle, thread + offsets::LuaCi);
    const std::uintptr_t baseCi = miscRead<std::uintptr_t>(handle, thread + offsets::LuaBaseCi);
    const std::uintptr_t endCi = miscRead<std::uintptr_t>(handle, thread + offsets::LuaEndCi);
    const int32_t sizeCi = miscRead<int32_t>(handle, thread + offsets::LuaSizeCi);
    const std::uintptr_t currentBase = miscRead<std::uintptr_t>(handle, thread + offsets::LuaBase);
    const std::uintptr_t stack = miscRead<std::uintptr_t>(handle, thread + offsets::LuaStack);
    const std::uintptr_t stackLast = miscRead<std::uintptr_t>(handle, thread + offsets::LuaStackLast);
    const size_t stride = offsets::CallInfoSize;
    if (!miscValidPtr(baseCi) || ci < baseCi || endCi < ci || sizeCi < 1 || sizeCi > 65536 ||
        (ci - baseCi) % stride || (endCi - baseCi) % stride ||
        ci - baseCi >= size_t(sizeCi) * stride || endCi - baseCi > size_t(sizeCi) * stride ||
        endCi - baseCi < size_t(sizeCi - 1) * stride ||
        !miscValidPtr(stack) || currentBase < stack || stackLast < currentBase)
        throw std::runtime_error("debug stack: CallInfo storage is unavailable");

    const size_t frames = (std::min)(size_t{ 256 }, size_t((ci - baseCi) / stride + 1));
    const std::uintptr_t begin = ci - (frames - 1) * stride;
    const std::uintptr_t end = ci + stride;
    std::vector<uint8_t> snapshot(size_t(end - begin));
    if (!miscReadBytes(handle, begin, snapshot.data(), snapshot.size()))
        throw std::runtime_error("debug stack: CallInfo snapshot failed");
    const auto word = [&](std::uintptr_t address) -> std::uintptr_t {
        std::uintptr_t value = 0;
        if (address >= begin && address + sizeof(value) <= end)
            std::memcpy(&value, snapshot.data() + (address - begin), sizeof(value));
        return value;
    };
    MiscStackFrame found;
    int remaining = occurrence;
    for (size_t depth = 0; depth < frames; ++depth)
    {
        const std::uintptr_t address = ci - depth * stride;
        const MiscStackFrame frame{ word(address + offsets::CallInfoBase), word(address + offsets::CallInfoTop),
            word(address + offsets::CallInfoFunc) };
        if (frame.function < stack || frame.function > stackLast - g_tvalueSize ||
            frame.base < frame.function + g_tvalueSize || frame.top < frame.base || frame.top > stackLast ||
            (frame.top - frame.base) % g_tvalueSize)
            continue;
        const std::uintptr_t closure = miscRead<std::uintptr_t>(handle, frame.function + g_tvalueValueOff);
        if (miscRead<uint32_t>(handle, frame.function + g_tvalueValueOff + g_tvalueTagOff) != offsets::TValueFunctionTag ||
            closure != wanted || --remaining != 0)
            continue;
        if (word(address + offsets::CallInfoProto) != miscRead<std::uintptr_t>(handle, wanted + offsets::ClosureProto) ||
            (frame.top - frame.base) / g_tvalueSize != miscRead<uint8_t>(handle, wanted + offsets::ClosureStackSize))
            throw std::runtime_error("debug stack: inconsistent CallInfo prototype or bounds");
        found = frame;
        break;
    }
    if (!found.base ||
        miscRead<std::uintptr_t>(handle, thread + offsets::LuaCi) != ci ||
        miscRead<std::uintptr_t>(handle, thread + offsets::LuaBase) != currentBase)
        throw std::runtime_error("debug stack: the requested frame could not be verified");
    return found;
}

static std::string miscReadIdentifierString(HANDLE handle, std::uintptr_t stringObject)
{
    if (!miscValidPtr(stringObject))
        return {};
    const int32_t length = miscRead<int32_t>(handle, stringObject + offsets::TStringLen);
    if (length < 0 || length > 256)
        return {};
    std::string text(static_cast<size_t>(length), '\0');
    if (length && !miscReadBytes(handle, stringObject + offsets::TStringData, text.data(), text.size()))
        return {};
    for (const char character : text)
        if (character < 0x20 || character > 0x7E)
            return {};
    return text;
}

static bool miscPlausibleIdentifier(std::string_view text)
{
    if (text.empty() || !(text.front() >= 'a' && text.front() <= 'z' || text.front() >= 'A' && text.front() <= 'Z' || text.front() == '_'))
        return false;
    for (const char character : text.substr(1))
        if (!(character >= 'a' && character <= 'z' || character >= 'A' && character <= 'Z' ||
              character >= '0' && character <= '9' || character == '_'))
            return false;
    return true;
}

static std::uintptr_t g_miscUpvalueProto = 0;
static std::uintptr_t g_miscUpvalueArray = 0;

static std::uintptr_t miscProtoUpvalueArray(HANDLE handle, std::uintptr_t proto, int names)
{
    if (g_miscUpvalueProto == proto && g_miscUpvalueArray)
        return g_miscUpvalueArray;
    const std::uintptr_t field = proto + offsets::ProtoUpvalues;
    const std::uintptr_t data = field + miscRead<std::uintptr_t>(handle, field);
    if (!miscValidPtr(data))
        return 0;
    for (int entry = 0; entry < names && entry < 4; ++entry)
    {
        const std::uintptr_t name = miscRead<std::uintptr_t>(handle, data + size_t(entry) * sizeof(std::uintptr_t));
        if (!miscValidPtr(name) || miscRead<uint8_t>(handle, name) != offsets::TagString)
            return 0;
        const std::string text = miscReadIdentifierString(handle, name);
        if (text.empty() || !miscPlausibleIdentifier(text))
            return 0;
    }
    g_miscUpvalueProto = proto;
    g_miscUpvalueArray = data;
    return data;
}

static std::string miscUpvalueName(HANDLE handle, std::uintptr_t proto, int index)
{
    const int names = miscRead<int32_t>(handle, proto + offsets::ProtoSizeUpvalues);
    if (names <= 0 || names > 250 || index < 0 || index >= names)
        return {};
    const std::uintptr_t data = miscProtoUpvalueArray(handle, proto, names);
    if (!data)
        return {};
    return miscReadIdentifierString(handle, miscRead<std::uintptr_t>(handle, data + size_t(index) * sizeof(std::uintptr_t)));
}


struct MiscLuaPage
{
    std::uintptr_t list_previous;
    std::uintptr_t list_next;
    std::uintptr_t previous;
    std::uintptr_t next;
    int32_t size;
    int32_t block_size;
    std::uintptr_t free_list;
    int32_t free_next;
    int32_t busy_blocks;
    int32_t flags;
    int32_t padding;
};
static_assert(sizeof(MiscLuaPage) == 0x40, "Lua page header layout");
static_assert(sizeof(MiscLuaPage) == offsets::PageData, "Lua page header size");

static bool miscPageBounds(const MiscLuaPage& page, size_t& start, size_t& finish)
{
    constexpr int32_t data = sizeof(MiscLuaPage);
    if (page.size < data || page.block_size < 8 || page.block_size > page.size - data)
        return false;
    const int32_t count = (page.size - data) / page.block_size;
    if ((count > 1 && page.block_size % 8) || page.busy_blocks < 0 || page.busy_blocks > count ||
        page.free_next < -page.block_size || page.free_next > (count - 1) * page.block_size ||
        page.free_next % page.block_size)
        return false;
    start = size_t(data) + size_t(page.free_next + page.block_size);
    finish = size_t(data) + size_t(count) * size_t(page.block_size);
    return start <= finish && finish <= size_t(page.size);
}

static std::uintptr_t miscResolveUdataMetatable(HANDLE handle, std::uintptr_t object)
{
    const std::uintptr_t field = object + offsets::UdataMetatableField;
    const std::uintptr_t stored = miscRead<std::uintptr_t>(handle, field);
    if (!stored)
        return 0;
    if (miscIsTable(handle, stored))
        return stored;
    if (miscIsTable(handle, stored - field))
        return stored - field;
    if (miscIsTable(handle, field - stored))
        return field - stored;
    return 0;
}

template <typename Visit>
static void miscWalkLiveObjects(HANDLE handle, std::uintptr_t state, Visit&& visit, bool tolerant = false)
{
    MiscGcPause paused(handle, state);
    constexpr size_t maximumPages = 65536;
    constexpr size_t maximumRead = 1024 * 1024;
    const std::uintptr_t global = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
    if (!miscValidPtr(global))
        throw std::runtime_error("gc: state unavailable");
    const uint8_t white = miscRead<uint8_t>(handle, global + offsets::GCurrentWhite);
    const auto pointer = [](std::uintptr_t value) {
        return value >= 0x10000 && value < 0x7fffffffffffULL && (value & 7) == 0;
    };
    std::array<std::uintptr_t, 2 + offsets::TaggedPagesetCount> heads{};
    heads[0] = miscRead<std::uintptr_t>(handle, global + offsets::GAllGcPages);
    heads[1] = miscRead<std::uintptr_t>(handle, global + offsets::GAllGcPagesCage);
    for (size_t index = 0; index < offsets::TaggedPagesetCount; ++index)
    {
        const std::uintptr_t slot = global + offsets::GTaggedPagesets +
            index * offsets::TaggedPagesetStride + offsets::TaggedPagesetAllPages;
        heads[index + 2] = miscRead<std::uintptr_t>(handle, slot);
    }
    std::unordered_set<std::uintptr_t> visited;
    visited.reserve(1024);
    std::vector<uint8_t> snapshot;
    for (size_t list = 0; list < heads.size(); ++list)
    {
        std::unordered_set<std::uintptr_t> chain;
        std::uintptr_t page = heads[list];
        while (page)
        {
            if (!pointer(page) || visited.size() >= maximumPages || !chain.insert(page).second)
            {
                if (tolerant)
                    break;
                throw std::runtime_error("gc: invalid or cyclic GC page list " + std::to_string(list));
            }
            if (!visited.insert(page).second)
                break;
            MiscLuaPage header{};
            size_t start = 0, finish = 0;
            bool valid = false;
            for (int attempt = 0; attempt < 3; ++attempt)
            {
                if (!miscReadBytes(handle, page, &header, sizeof(header)))
                {
                    if (tolerant)
                        break;
                    throw std::runtime_error("gc: could not read GC page header");
                }
                if (miscPageBounds(header, start, finish))
                {
                    valid = true;
                    break;
                }
                Sleep(1);
            }
            if (!valid)
            {
                if (!tolerant)
                    throw std::runtime_error("gc: invalid GC page header");
                page = pointer(header.list_next) ? header.list_next : 0;
                continue;
            }
            std::uintptr_t data = page + sizeof(MiscLuaPage);
            if (header.flags == 1)
            {
                const std::uintptr_t split = miscRead<std::uintptr_t>(handle, data);
                if (!pointer(split))
                {
                    if (!tolerant)
                        throw std::runtime_error("gc: split page data pointer unavailable");
                    page = pointer(header.list_next) ? header.list_next : 0;
                    continue;
                }
                data = split;
            }
            start -= sizeof(MiscLuaPage);
            finish -= sizeof(MiscLuaPage);
            if (!pointer(data) || finish > 0x7fffffffffffULL - data)
            {
                if (!tolerant)
                    throw std::runtime_error("gc: page data outside the address space");
                page = pointer(header.list_next) ? header.list_next : 0;
                continue;
            }
            const auto inspect = [&](const uint8_t* object, std::uintptr_t address) {
                const uint8_t tag = object[0];
                if (!tag || (object[2] & 3) == ((white ^ 3) & 3))
                    return true;
                return visit(address, static_cast<std::uint32_t>(tag));
            };
            const size_t block = static_cast<size_t>(header.block_size);
            if (block > maximumRead)
            {
                for (size_t position = start; position < finish; position += block)
                {
                    std::array<uint8_t, 3> object{};
                    if (!miscReadBytes(handle, data + position, object.data(), object.size()))
                    {
                        if (tolerant)
                            break;
                        throw std::runtime_error("gc: object header unavailable");
                    }
                    if (!inspect(object.data(), data + position))
                        return;
                }
            }
            else
            {
                const size_t perRead = (std::max)(size_t{ 1 }, maximumRead / block);
                for (size_t position = start; position < finish;)
                {
                    const size_t count = (std::min)(perRead, (finish - position) / block);
                    snapshot.resize(count * block);
                    if (!miscReadBytes(handle, data + position, snapshot.data(), snapshot.size()))
                    {
                        if (tolerant)
                            break;
                        throw std::runtime_error("gc: page contents unavailable");
                    }
                    for (size_t offset = 0; offset < snapshot.size(); offset += block)
                        if (!inspect(snapshot.data() + offset, data + position + offset))
                            return;
                    position += snapshot.size();
                }
            }
            page = header.list_next;
        }
    }
}

static std::uintptr_t miscScanScriptEnvironment(HANDLE handle, std::uintptr_t state, std::uintptr_t script)
{
    const std::uintptr_t global = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
    if (!miscValidPtr(global))
        return 0;
    std::uintptr_t found = 0;
    size_t threadHits = 0;
    std::array<size_t, 16> tagCounts{};
    std::string threadDetails;
    try {
        miscWalkLiveObjects(handle, state, [&](std::uintptr_t live, std::uint32_t tag) {
            if (tag < tagCounts.size())
                ++tagCounts[tag];
            if (tag != offsets::TagThread)
                return true;
            if (miscRead<std::uintptr_t>(handle, live + offsets::LuaGlobal) != global)
                return true;
            const std::uintptr_t extra = miscRead<std::uintptr_t>(handle, live + offsets::LuaUserdata);
            if (!miscValidPtr(extra) || miscRead<std::uintptr_t>(handle, extra + offsets::ExtraScript) != script)
                return true;
            ++threadHits;
            const std::uintptr_t reference = miscRead<std::uintptr_t>(handle, extra + offsets::ExtraScriptRef);
            const std::uintptr_t environment = miscRead<std::uintptr_t>(handle, live + offsets::LuaGt);
            const int32_t uses = miscValidPtr(reference) ? miscRead<int32_t>(handle, reference + offsets::RefUses) : -1;
            const uint8_t envTag = miscValidPtr(environment) ? miscRead<uint8_t>(handle, environment) : 0;
            if (threadDetails.size() < 512)
                threadDetails += " {uses=" + std::to_string(uses) + " env=0x" +
                    [&] { std::ostringstream s; s << std::hex << environment; return s.str(); }() +
                    " envTag=" + std::to_string(envTag) + "}";
            if (!miscValidPtr(reference) || uses <= 0 || !miscIsTable(handle, environment))
                return true;
            found = environment;
            return false;
        }, true);
    } catch (...) {
    }
    if (found)
        return found;
    std::unordered_set<std::uintptr_t> inspected;
    inspected.reserve(1024);
    try {
        miscWalkLiveObjects(handle, state, [&](std::uintptr_t live, std::uint32_t tag) {
            if (tag != offsets::TValueFunctionTag)
                return true;
            const std::uintptr_t environment = miscRead<std::uintptr_t>(handle, live + offsets::ClosureEnv);
            if (!miscIsTable(handle, environment) || !inspected.insert(environment).second)
                return true;
            const std::uintptr_t userdata = miscBridgeValue(handle, environment, "script", offsets::TagUserdata);
            if (!miscValidPtr(userdata) || miscRead<uint8_t>(handle, userdata) != offsets::TagUserdata)
                return true;
            if (miscRead<std::uintptr_t>(handle, userdata + 0x10) != script)
                return true;
            found = environment;
            return false;
        }, true);
    } catch (...) {
    }
    std::cerr << "[getsenv] " << (found ? "found via closure" : "no environment") << " script 0x" << std::hex << script << std::dec
              << " threadHits=" << threadHits << threadDetails
              << " threads=" << tagCounts[offsets::TagThread] << " functions=" << tagCounts[offsets::TValueFunctionTag]
              << " tables=" << tagCounts[offsets::TagTable] << " closureEnvs=" << inspected.size() << "\n";
    return found;
}

static bool miscIsLiveProto(HANDLE handle, std::uintptr_t candidate);

static std::uintptr_t miscFindLiveScriptRoot(HANDLE handle, std::uintptr_t state, std::uintptr_t script)
{
    std::uintptr_t found = 0;
    try {
        miscWalkLiveObjects(handle, state, [&](std::uintptr_t live, std::uint32_t tag) {
            if (tag != offsets::TagThread)
                return true;
            const std::uintptr_t extra = miscRead<std::uintptr_t>(handle, live + offsets::LuaUserdata);
            if (!miscValidPtr(extra) || miscRead<std::uintptr_t>(handle, extra + offsets::ExtraScript) != script)
                return true;
            const std::uintptr_t reference = miscRead<std::uintptr_t>(handle, extra + offsets::ExtraScriptRef);
            if (!miscValidPtr(reference) || miscRead<int32_t>(handle, reference + offsets::RefUses) <= 0)
                return true;
            const std::uintptr_t first = miscRead<std::uintptr_t>(handle, live + offsets::LuaBaseCi);
            const std::uintptr_t current = miscRead<std::uintptr_t>(handle, live + offsets::LuaCi);
            const int32_t capacity = miscRead<int32_t>(handle, live + offsets::LuaSizeCi);
            const std::uintptr_t stack = miscRead<std::uintptr_t>(handle, live + offsets::LuaStack);
            const std::uintptr_t last = miscRead<std::uintptr_t>(handle, live + offsets::LuaStackLast);
            if (!miscValidPtr(first) || current < first || capacity < 1 || capacity > 65536 ||
                (current - first) % offsets::CallInfoSize || current - first >= size_t(capacity) * offsets::CallInfoSize ||
                !miscValidPtr(stack) || last < stack + g_tvalueSize)
                return true;
            for (std::uintptr_t frame = first; frame <= current; frame += offsets::CallInfoSize) {
                const std::uintptr_t slot = miscRead<std::uintptr_t>(handle, frame + offsets::CallInfoFunc);
                if (slot < stack || slot > last - g_tvalueSize ||
                    miscRead<uint32_t>(handle, slot + g_tvalueTagOff) != offsets::TValueFunctionTag)
                    continue;
                const std::uintptr_t closure = miscRead<std::uintptr_t>(handle, slot + g_tvalueValueOff);
                if (!miscValidPtr(closure) || miscRead<uint8_t>(handle, closure) != offsets::TValueFunctionTag ||
                    miscRead<uint8_t>(handle, closure + offsets::ClosureIsC) != 0)
                    continue;
                const std::uintptr_t proto = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureProto);
                if (!miscIsLiveProto(handle, proto) ||
                    miscRead<std::uintptr_t>(handle, frame + offsets::CallInfoProto) != proto ||
                    miscRead<int32_t>(handle, proto + offsets::ProtoLineDefined) != 0)
                    continue;
                found = closure;
                return false;
            }
            return true;
        }, true);
    } catch (...) {
    }
    return found;
}

static bool miscIsLiveProto(HANDLE handle, std::uintptr_t candidate)
{
    return miscValidPtr(candidate) && miscRead<uint8_t>(handle, candidate) == offsets::TagProto;
}

static std::uintptr_t miscProtoNestedArray(HANDLE handle, std::uintptr_t proto, int count, std::uintptr_t& storedOut)
{
    const std::uintptr_t field = proto + offsets::ProtoNested;
    storedOut = miscRead<std::uintptr_t>(handle, field);
    const std::uintptr_t forms[] = { storedOut, storedOut - field, field - storedOut, field ^ storedOut, field + storedOut };
    const int entries = count < 2 ? count : 2;
    for (const std::uintptr_t data : forms)
    {
        if (!miscValidPtr(data))
            continue;
        bool plausible = entries > 0;
        for (int entry = 0; entry < entries; ++entry)
        {
            if (!miscIsLiveProto(handle, miscRead<std::uintptr_t>(handle, data + size_t(entry) * sizeof(std::uintptr_t))))
            {
                plausible = false;
                break;
            }
        }
        if (plausible)
            return data;
    }
    return 0;
}

static bool miscWriteProtoClosure(HANDLE handle, std::uintptr_t shell, std::uintptr_t nested, std::uintptr_t environment)
{
    const int nups = miscRead<uint8_t>(handle, nested + offsets::ProtoNups);
    const int maxstack = miscRead<uint8_t>(handle, nested + offsets::ProtoMaxStackSize);
    if (nups < 0 || nups > 200)
        return false;
    const size_t capacity = offsets::ClosureUpvalues + g_tvalueSize * 200;
    const size_t first = offsets::ClosureStackSize;
    std::vector<uint8_t> bytes(capacity - first);
    if (!miscReadBytes(handle, shell + first, bytes.data(), bytes.size()))
        return false;
    const std::vector<uint8_t> original = bytes;
    std::fill(bytes.begin() + (offsets::ClosureUpvalues - first), bytes.end(), uint8_t{ 0 });
    const auto put = [&](size_t offset, const void* source, size_t length) {
        if (offset < first || offset + length > capacity)
            return false;
        std::memcpy(bytes.data() + (offset - first), source, length);
        return true;
    };
    const uint8_t isC = 0;
    const uint8_t allocated = static_cast<uint8_t>((capacity - offsets::ClosureUpvalues) / g_tvalueSize);
    const uint8_t preload = 0;
    const uint8_t stacksize = static_cast<uint8_t>(maxstack);
    if (!put(offsets::ClosureIsC, &isC, 1) ||
        !put(offsets::ClosureNupvalues, &allocated, 1) ||
        !put(offsets::ClosurePreload, &preload, 1) ||
        !put(offsets::ClosureStackSize, &stacksize, 1) ||
        !put(offsets::ClosureEnv, &environment, sizeof(environment)) ||
        !put(offsets::ClosureProto, &nested, sizeof(nested)))
        return false;
    if (!miscWriteBytes(handle, shell + first, bytes.data(), bytes.size()))
    {
        miscWriteBytes(handle, shell + first, original.data(), original.size());
        return false;
    }
    return true;
}

struct MiscClosureState
{
    bool isC = false;
    int nups = 0;
    int allocated = 0;
    uint8_t preload = 0;
    uint8_t stacksize = 0;
    std::uintptr_t env = 0;
    std::uintptr_t pointer = 0;
    std::uintptr_t cont = 0;
    std::uintptr_t debugname = 0;
    size_t capacity = 0;
    std::vector<uint8_t> upvalues;
};

static constexpr size_t MiscMaximumUpvalues = 200;

static MiscClosureState miscReadClosureState(HANDLE handle, std::uintptr_t closure, int logicalNups = -1)
{
    if (!miscValidPtr(closure) || (closure & 7) || miscRead<uint8_t>(handle, closure) != offsets::TValueFunctionTag)
        throw std::runtime_error("hookfunction: function expected");

    MiscClosureState state;
    const uint8_t isC = miscRead<uint8_t>(handle, closure + offsets::ClosureIsC);
    const uint8_t count = miscRead<uint8_t>(handle, closure + offsets::ClosureNupvalues);
    if (isC > 1 || count > MiscMaximumUpvalues)
        throw std::runtime_error("hookfunction: invalid closure header");
    state.isC = isC != 0;
    state.nups = count;
    state.allocated = count;
    const size_t base = state.isC ? offsets::ClosureCUpvalues : offsets::ClosureUpvalues;
    state.capacity = base + size_t(count) * g_tvalueSize;
    state.preload = miscRead<uint8_t>(handle, closure + offsets::ClosurePreload);
    state.stacksize = miscRead<uint8_t>(handle, closure + offsets::ClosureStackSize);
    state.env = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureEnv);
    state.pointer = miscRead<std::uintptr_t>(handle, closure + (state.isC ? offsets::ClosureFunction : offsets::ClosureProto));
    if (!miscValidPtr(state.pointer))
        throw std::runtime_error("hookfunction: function has no code");

    if (state.isC) {
        if (logicalNups >= 0) {
            if (logicalNups > count)
                throw std::runtime_error("hookfunction: upvalue count exceeds allocation");
            state.nups = logicalNups;
        }
        state.cont = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureCont);
        state.cont = (closure + offsets::ClosureCont) - state.cont;
        state.debugname = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureDebugName);
    } else {
        const uint8_t nups = miscRead<uint8_t>(handle, state.pointer + offsets::ProtoNups);
        if (nups > count)
            throw std::runtime_error("hookfunction: invalid prototype upvalue count");
        state.nups = nups;
    }

    state.upvalues.resize(size_t(state.nups) * g_tvalueSize);
    if (!state.upvalues.empty() &&
        !miscReadBytes(handle, closure + base, state.upvalues.data(), state.upvalues.size()))
        throw std::runtime_error("hookfunction: could not read upvalues");
    return state;
}

static bool miscWriteClosureState(HANDLE handle, std::uintptr_t closure, const MiscClosureState& state, size_t capacity)
{
    const size_t first = offsets::ClosureStackSize;
    const size_t base = state.isC ? offsets::ClosureCUpvalues : offsets::ClosureUpvalues;
    if (state.nups < 0 || capacity < base || (capacity - base) % g_tvalueSize ||
        (capacity - base) / g_tvalueSize > MiscMaximumUpvalues ||
        state.upvalues.size() != size_t(state.nups) * g_tvalueSize ||
        state.upvalues.size() > capacity - base)
        return false;

    std::vector<uint8_t> bytes(capacity - first);
    if (!miscReadBytes(handle, closure + first, bytes.data(), bytes.size()))
        return false;
    const std::vector<uint8_t> original = bytes;
    std::fill(bytes.begin() + (base - first), bytes.end(), uint8_t{ 0 });
    const auto put = [&](size_t offset, const void* source, size_t length) {
        if (offset < first || offset + length > capacity)
            return false;
        std::memcpy(bytes.data() + (offset - first), source, length);
        return true;
    };

    const uint8_t isC = state.isC ? 1 : 0;
    const uint8_t allocated = static_cast<uint8_t>((capacity - base) / g_tvalueSize);
    if (!put(offsets::ClosureIsC, &isC, 1) ||
        !put(offsets::ClosureNupvalues, &allocated, 1) ||
        !put(offsets::ClosurePreload, &state.preload, 1) ||
        !put(offsets::ClosureStackSize, &state.stacksize, 1) ||
        !put(offsets::ClosureEnv, &state.env, sizeof(state.env)))
        return false;

    if (state.isC) {
        const std::uintptr_t cont = (closure + offsets::ClosureCont) - state.cont;
        if (!put(offsets::ClosureFunction, &state.pointer, sizeof(state.pointer)) ||
            !put(offsets::ClosureCont, &cont, sizeof(cont)) ||
            !put(offsets::ClosureDebugName, &state.debugname, sizeof(state.debugname)))
            return false;
    } else if (!put(offsets::ClosureProto, &state.pointer, sizeof(state.pointer))) {
        return false;
    }

    if (!state.upvalues.empty())
        std::memcpy(bytes.data() + (base - first), state.upvalues.data(), state.upvalues.size());
    if (!miscWriteBytes(handle, closure + first, bytes.data(), bytes.size())) {
        miscWriteBytes(handle, closure + first, original.data(), original.size());
        return false;
    }
    return true;
}

static int miscBridgeInt(HANDLE handle, std::uintptr_t table, const char* key, int fallback)
{
    double value = 0;
    if (!miscBridgeNumber(handle, table, key, value) || !std::isfinite(value) || std::floor(value) != value ||
        value < -1 || value > double(MiscMaximumUpvalues))
        return fallback;
    return static_cast<int>(value);
}

static void miscApplyHook(HANDLE handle, std::uintptr_t state, std::uintptr_t target, std::uintptr_t hook,
    std::uintptr_t shell, int targetNups, int hookNups, int& targetNupsOut, int& slotNupsOut)
{
    MiscGcPause paused(handle, state);
    if (target == hook || target == shell || hook == shell)
        throw std::runtime_error("hookfunction: target, hook and backup must be different functions");

    const MiscClosureState targetState = miscReadClosureState(handle, target, targetNups);
    const MiscClosureState hookState = miscReadClosureState(handle, hook, hookNups);
    const MiscClosureState slotState = miscReadClosureState(handle, shell);
    const size_t targetCapacity = targetState.capacity;
    const size_t hookNeed = (hookState.isC ? offsets::ClosureCUpvalues : offsets::ClosureUpvalues) + hookState.upvalues.size();
    if (hookNeed > targetCapacity)
        throw std::runtime_error("hookfunction: hook has more upvalues than the target can hold");
    if (slotState.isC || slotState.capacity < offsets::ClosureUpvalues + g_tvalueSize)
        throw std::runtime_error("hookfunction: invalid backup shell (isC=" + std::to_string(slotState.isC ? 1 : 0) +
            ", allocated=" + std::to_string(slotState.allocated) + ", nups=" + std::to_string(slotState.nups) +
            ", capacity=" + std::to_string(slotState.capacity) + ")");
    const size_t slotCapacity = slotState.capacity;
    const size_t originalNeed = (targetState.isC ? offsets::ClosureCUpvalues : offsets::ClosureUpvalues) + targetState.upvalues.size();
    if (originalNeed > slotCapacity)
        throw std::runtime_error("hookfunction: original exceeds backup byte capacity");

    const size_t first = offsets::ClosureStackSize;
    std::vector<uint8_t> targetBytes(targetCapacity - first);
    std::vector<uint8_t> shellBytes(slotCapacity - first);
    if (!miscReadBytes(handle, target + first, targetBytes.data(), targetBytes.size()) ||
        !miscReadBytes(handle, shell + first, shellBytes.data(), shellBytes.size()))
        throw std::runtime_error("hookfunction: could not save state before write");

    if (!miscWriteClosureState(handle, shell, targetState, slotCapacity) ||
        !miscWriteClosureState(handle, target, hookState, targetCapacity)) {
        miscWriteBytes(handle, target + first, targetBytes.data(), targetBytes.size());
        miscWriteBytes(handle, shell + first, shellBytes.data(), shellBytes.size());
        throw std::runtime_error("hookfunction: write failed");
    }

    targetNupsOut = hookState.nups;
    slotNupsOut = targetState.nups;
}

static int miscRestoreClosure(HANDLE handle, std::uintptr_t state, std::uintptr_t target, std::uintptr_t source,
    int targetNups, int sourceNups)
{
    MiscGcPause paused(handle, state);
    const MiscClosureState current = miscReadClosureState(handle, target, targetNups);
    const MiscClosureState original = miscReadClosureState(handle, source, sourceNups);
    if (!original.pointer)
        throw std::runtime_error("restorefunction: the saved closure has no code");
    if (!miscWriteClosureState(handle, target, original, current.capacity))
        throw std::runtime_error("restorefunction: write failed");
    return original.nups;
}

std::string RBXClient::HandleMiscRequest(const std::string& operation, const std::string& payload) const
{
    const std::uintptr_t state = GetLuaStateForInstance();
    if (state == 0)
        throw std::runtime_error(operation + ": Lua state unavailable");

    const std::uintptr_t globalState = miscGlobalState(handle, state);
    if (globalState)
        miscHealUdataMetamethodCache(handle, globalState);

    const std::uintptr_t gt = miscRead<std::uintptr_t>(handle, state + offsets::LuaGt);
    if (!miscIsTable(handle, gt))
        throw std::runtime_error(operation + ": globals unavailable");
    const std::uintptr_t miscRoot = miscBridgeValueWithFallback(handle, gt, "__xeno_misc", offsets::TagTable);
    if (!miscRoot)
        throw std::runtime_error(operation + ": __xeno_misc bridge not found in globals");

    auto pendingTable = [&](const char* name) -> std::uintptr_t {
        const std::uintptr_t pending = miscBridgeValue(handle, miscRoot, name, offsets::TagTable);
        if (!pending)
            throw std::runtime_error(operation + ": pending table '" + name + "' not found");
        return pending;
    };

    if (operation == "getreg") {
        
        
        uint32_t tag = 0;
        const std::uintptr_t slot = miscBridgeNode(handle, miscRoot, "registry_ref", &tag);
        if (!slot || tag != offsets::TagTable)
            throw std::runtime_error("getreg: registry slot unavailable");
        const std::uintptr_t global = miscGlobalState(handle, state);
        const std::uintptr_t registrySlot = global ? global + offsets::GlobalRegistry : 0;
        if (!registrySlot ||
            miscRead<uint32_t>(handle, registrySlot + g_tvalueValueOff + g_tvalueTagOff) != offsets::TagTable)
            throw std::runtime_error("getreg: registry unavailable");
        const std::uintptr_t registry = miscRead<std::uintptr_t>(handle, registrySlot + g_tvalueValueOff);
        if (!miscIsTable(handle, registry))
            throw std::runtime_error("getreg: registry unavailable");
        if (!write_memory<std::uintptr_t>(slot + g_tvalueValueOff, registry, handle))
            throw std::runtime_error("getreg: expose failed");
        return "1";
    }

    if (operation == "getrenv") {
        
        
        uint32_t tag = 0;
        const std::uintptr_t slot = miscBridgeNode(handle, miscRoot, "renv_ref", &tag);
        if (!slot || tag != offsets::TagTable)
            throw std::runtime_error("getrenv: environment slot unavailable");
        const std::uintptr_t global = miscGlobalState(handle, state);
        const std::uintptr_t mainThread = global ? miscRead<std::uintptr_t>(handle, global + offsets::GlobalMainThread) : 0;
        if (!miscValidPtr(mainThread) || miscRead<uint8_t>(handle, mainThread) != 9u)
            throw std::runtime_error("getrenv: main thread unavailable");
        const std::uintptr_t environment = miscRead<std::uintptr_t>(handle, mainThread + offsets::LuaGt);
        if (!miscIsTable(handle, environment))
            throw std::runtime_error("getrenv: main-thread globals unavailable");
        if (!write_memory<std::uintptr_t>(slot + g_tvalueValueOff, environment, handle))
            throw std::runtime_error("getrenv: environment delivery failed");
        return "1";
    }

    if (operation == "getsenv") {
        if (!miscValidId(payload))
            throw std::runtime_error("getsenv: invalid request id");
        const std::uintptr_t pending = pendingTable("senv_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("getsenv: pending entry not found");
        const std::uintptr_t userdata = miscBridgeValue(handle, request, "script", offsets::TagUserdata);
        if (!miscValidPtr(userdata) || miscRead<uint8_t>(handle, userdata) != offsets::TagUserdata)
            throw std::runtime_error("getsenv: invalid script userdata");
        const std::uintptr_t script = miscRead<std::uintptr_t>(handle, userdata + 0x10);
        if (!miscValidPtr(script))
            throw std::runtime_error("getsenv: invalid script Instance");
        uint32_t environmentTag = 0;
        const std::uintptr_t slot = miscBridgeNode(handle, request, "environment", &environmentTag);
        if (!slot || environmentTag != offsets::TagTable)
            throw std::runtime_error("getsenv: environment slot unavailable");
        const std::uintptr_t environment = miscScanScriptEnvironment(handle, state, script);
        if (!environment)
            return "0";
        if (!write_memory<std::uintptr_t>(slot + g_tvalueValueOff, environment, handle) ||
            !write_memory<uint32_t>(slot + g_tvalueValueOff + g_tvalueTagOff, offsets::TagTable, handle))
            throw std::runtime_error("getsenv: environment delivery failed");
        return "1";
    }

    if (operation == "getrawmetatable") {
        if (!miscValidId(payload))
            throw std::runtime_error("getrawmetatable: invalid request id");
        const std::uintptr_t pending = pendingTable("rawmt_pending");
        uint32_t tag = 0;
        const std::uintptr_t node = miscBridgeNode(handle, pending, payload, &tag);
        if (!node)
            throw std::runtime_error("getrawmetatable: pending entry not found");
        const std::uintptr_t object = miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff);
        const std::uintptr_t mt = miscMetatableOf(handle, state, object, tag);
        if (mt && !miscIsTable(handle, mt))
            throw std::runtime_error("getrawmetatable: resolved metatable is invalid");
        if (!write_memory<std::uintptr_t>(node + g_tvalueValueOff, mt, handle) ||
            !write_memory<uint32_t>(node + g_tvalueValueOff + g_tvalueTagOff, mt ? offsets::TagTable : 0u, handle))
            throw std::runtime_error("getrawmetatable: write failed");
        return "1";
    }

    if (operation == "setreadonly") {
        if (payload.size() < 38 || payload[36] != '\n')
            throw std::runtime_error("setreadonly: invalid request");
        const std::string id = payload.substr(0, 36);
        const std::string value = payload.substr(37);
        if (value != "0" && value != "1")
            throw std::runtime_error("setreadonly: invalid value");
        const std::uintptr_t pending = pendingTable("readonly_pending");
        uint32_t tag = 0;
        const std::uintptr_t node = miscBridgeNode(handle, pending, id, &tag);
        if (!node)
            throw std::runtime_error("setreadonly: pending entry not found");
        const std::uintptr_t table = miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff);
        if (tag != offsets::TagTable || !miscIsTable(handle, table))
            throw std::runtime_error("setreadonly: table expected");
        if (!write_memory<uint8_t>(table + miscReadonlyOffset(handle, miscRoot), value == "1" ? uint8_t{ 1 } : uint8_t{ 0 }, handle))
            throw std::runtime_error("setreadonly: write failed");
        miscSyncUdataMetamethodCache(handle, globalState, table, value == "1");
        write_memory<std::uintptr_t>(node + g_tvalueValueOff, 0, handle);
        write_memory<uint32_t>(node + g_tvalueValueOff + g_tvalueTagOff, 0, handle);
        return "1";
    }

    if (operation == "scriptable") {
        const std::vector<std::string> fields = miscFields(payload);
        if (fields.size() < 3 || !miscValidId(fields[0]))
            throw std::runtime_error("scriptable: invalid request");
        const std::string& mode = fields[1];
        const std::string& property = fields[2];
        if ((mode != "get" && mode != "set") || property.empty() || property.size() > 128)
            throw std::runtime_error("scriptable: invalid request");
        if (mode == "set" && (fields.size() != 4 || (fields[3] != "0" && fields[3] != "1")))
            throw std::runtime_error("scriptable: invalid state");
        if (mode == "get" && fields.size() != 3)
            throw std::runtime_error("scriptable: invalid request");

        const std::uintptr_t pending = pendingTable("scriptable_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, fields[0], offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("scriptable: pending entry not found");
        const std::uintptr_t userdata = miscBridgeValue(handle, request, "instance", offsets::TagUserdata);
        if (!miscValidPtr(userdata) || miscRead<uint8_t>(handle, userdata) != offsets::TagUserdata)
            throw std::runtime_error("scriptable: Instance expected");
        const std::uintptr_t instance = miscRead<std::uintptr_t>(handle, userdata + 0x10);
        if (!miscValidPtr(instance))
            throw std::runtime_error("scriptable: Instance unavailable");

        const std::uintptr_t descriptor = miscFindPropertyDescriptor(handle, instance, property);
        if (!descriptor)
            return "0";

        const std::uintptr_t flagsAddress = descriptor + offsets::PropertyDescriptorBitFlags;
        const std::uint32_t current = miscRead<std::uint32_t>(handle, flagsAddress);
        if (mode == "get")
            return (current & 0x10u) ? "1" : "0";

        const std::uint32_t updated = fields[3] == "1" ? (current | 0x10u) : (current & ~0x10u);
        bool writeOk = true;
        if (updated != current)
            writeOk = write_memory<std::uint32_t>(flagsAddress, updated, handle);
        if (!writeOk)
            throw std::runtime_error("scriptable: flag write failed");
        return (current & 0x10u) ? "1" : "0";
    }

    if (operation == "setreadonly_freeze_async") {
        
        
        
        
        if (!miscValidId(payload))
            throw std::runtime_error("setreadonly_freeze_async: invalid request id");
        const std::uintptr_t pending = pendingTable("readonly_freeze_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("setreadonly_freeze_async: pending entry not found");
        if (!miscWriteNumber(handle, request, "status", 3.0))
            throw std::runtime_error("setreadonly_freeze_async: could not claim request");
        try {
            const std::uintptr_t table = miscBridgeValue(handle, request, "target", offsets::TagTable);
            if (!miscIsTable(handle, table))
                throw std::runtime_error("setreadonly_freeze_async: table expected");
            if (!write_memory<uint8_t>(table + miscReadonlyOffset(handle, miscRoot), uint8_t{ 1 }, handle))
                throw std::runtime_error("setreadonly_freeze_async: write failed");
            miscSyncUdataMetamethodCache(handle, globalState, table, true);
            if (!miscWriteNumber(handle, request, "status", 1.0))
                throw std::runtime_error("setreadonly_freeze_async: could not publish result");
            return "1";
        } catch (...) {
            miscWriteNumber(handle, request, "status", 4.0);
            throw;
        }
    }

    if (operation == "setrawmetatable") {
        if (!miscValidId(payload))
            throw std::runtime_error("setrawmetatable: invalid request id");
        const std::uintptr_t pending = pendingTable("rawmt_set_pending");
        uint32_t requestTag = 0;
        const std::uintptr_t requestNode = miscBridgeNode(handle, pending, payload, &requestTag);
        if (!requestNode)
            throw std::runtime_error("setrawmetatable: pending entry not found");
        const std::uintptr_t request = miscRead<std::uintptr_t>(handle, requestNode + g_tvalueValueOff);
        if (requestTag != offsets::TagTable || !miscIsTable(handle, request))
            throw std::runtime_error("setrawmetatable: invalid request");

        uint32_t targetTag = 0;
        const std::uintptr_t targetNode = miscBridgeNode(handle, request, "target", &targetTag);
        const std::uintptr_t target = targetNode ? miscRead<std::uintptr_t>(handle, targetNode + g_tvalueValueOff) : 0;
        uint32_t metatableTag = 0;
        const std::uintptr_t metatableNode = miscBridgeNode(handle, request, "metatable", &metatableTag);
        const std::uintptr_t metatable = metatableNode ? miscRead<std::uintptr_t>(handle, metatableNode + g_tvalueValueOff) : 0;
        if (metatableTag != offsets::TagTable || !miscIsTable(handle, metatable))
            throw std::runtime_error("setrawmetatable: table metatable expected");
        if (!targetNode || !miscValidPtr(target))
            throw std::runtime_error("setrawmetatable: invalid target");

        if (targetTag == offsets::TagTable) {
            if (!miscIsTable(handle, target))
                throw std::runtime_error("setrawmetatable: invalid table");
            if (!write_memory<std::uintptr_t>(target + offsets::TableMetatable, metatable, handle))
                throw std::runtime_error("setrawmetatable: write failed");
            write_memory<uint8_t>(target + offsets::TableTmcache, uint8_t{ 0 }, handle);
        } else if (targetTag == offsets::TagUserdata) {
            const std::uintptr_t field = target + offsets::UdataMetatableField;
            const std::uintptr_t oldStored = miscRead<std::uintptr_t>(handle, field);
            std::uintptr_t encoded = field - metatable;
            if (oldStored) {
                if (miscIsTable(handle, oldStored - field))
                    encoded = metatable + field;
                else if (miscIsTable(handle, oldStored))
                    encoded = metatable;
            }
            if (!write_memory<std::uintptr_t>(field, encoded, handle))
                throw std::runtime_error("setrawmetatable: write failed");
        } else {
            const std::uintptr_t global = miscGlobalState(handle, state);
            if (!global)
                throw std::runtime_error("setrawmetatable: global state unavailable");
            const size_t base = miscSharedMetatableBase(handle, state, global);
            if (!base || targetTag >= 0x40)
                throw std::runtime_error("setrawmetatable: shared metatables unavailable (tag=" + std::to_string(targetTag) +
                    ", base=" + std::to_string(base) + ")");
            if (!write_memory<std::uintptr_t>(global + base + 8ull * targetTag, metatable, handle))
                throw std::runtime_error("setrawmetatable: write failed");
        }
        write_memory<std::uintptr_t>(requestNode + g_tvalueValueOff, 0, handle);
        write_memory<uint32_t>(requestNode + g_tvalueValueOff + g_tvalueTagOff, 0, handle);
        return "1";
    }

    if (operation == "debug_nups") {
        if (!miscValidId(payload))
            throw std::runtime_error("debug_nups: invalid request id");
        const std::uintptr_t pending = pendingTable("debug_pending");
        uint32_t tag = 0;
        const std::uintptr_t node = miscBridgeNode(handle, pending, payload, &tag);
        if (!node)
            throw std::runtime_error("debug_nups: pending entry not found");
        const std::uintptr_t closure = miscRead<std::uintptr_t>(handle, node + g_tvalueValueOff);
        if (tag != offsets::TValueFunctionTag || !miscValidPtr(closure))
            throw std::runtime_error("debug_nups: function expected");
        if (miscRead<uint8_t>(handle, closure + offsets::ClosureIsC) != 0)
            return "-1";
        const uint8_t count = miscRead<uint8_t>(handle, closure + offsets::ClosureNupvalues);
        const std::uintptr_t proto = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureProto);
        if (miscValidPtr(proto)) {
            const uint8_t fromProto = miscRead<uint8_t>(handle, proto + offsets::ProtoNups);
            if (fromProto <= count)
                return std::to_string(fromProto);
        }
        return std::to_string(count);
    }

    if (operation == "gc_pause" || operation == "gc_resume")
        return miscGcLeaseRequest(handle, state, payload, operation == "gc_resume");

    if (operation == "debug_upvalues") {
        if (!miscValidId(payload))
            throw std::runtime_error("debug_upvalues: invalid request id");
        const std::uintptr_t pending = pendingTable("upvalue_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("debug_upvalues: request expected");
        uint32_t functionTag = 0;
        const std::uintptr_t functionNode = miscBridgeNode(handle, request, "fn", &functionTag);
        const std::uintptr_t closure = functionNode ? miscRead<std::uintptr_t>(handle, functionNode + g_tvalueValueOff) : 0;
        if (functionTag != offsets::TValueFunctionTag || closure < 0x10000)
            throw std::runtime_error("debug_upvalues: function expected");
        const int count = miscClosureUpvalueCount(handle, closure);
        if (count < 0)
            throw std::runtime_error("debug.getupvalues: C closures are not supported");
        if (count == 0)
            return "1";
        const std::uintptr_t result = miscBridgeValue(handle, request, "result", offsets::TagTable);
        if (!miscIsTable(handle, result))
            throw std::runtime_error("debug_upvalues: result buffer unavailable");
        const int32_t sizeArray = miscRead<int32_t>(handle, result + offsets::TableSizeArray);
        const std::uintptr_t array = miscRead<std::uintptr_t>(handle, result + offsets::TableArray);
        if (sizeArray < count || !miscValidPtr(array))
            return std::to_string(count);
        MiscGcPause paused(handle, state);
        for (int index = 0; index < count; ++index) {
            const std::uintptr_t source = miscUpvalueSlot(handle, closure + offsets::ClosureUpvalues + size_t(index) * g_tvalueSize);
            const std::uintptr_t target = array + size_t(index) * g_tvalueSize;
            miscCopyDebugValue(handle, source, target);
        }
        return "1";
    }

    if (operation == "debug_constants") {
        if (!miscValidId(payload))
            throw std::runtime_error("debug_constants: invalid request id");
        const std::uintptr_t pending = pendingTable("constants_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("debug_constants: request expected");
        uint32_t functionTag = 0;
        const std::uintptr_t functionNode = miscBridgeNode(handle, request, "fn", &functionTag);
        const std::uintptr_t closure = functionNode ? miscRead<std::uintptr_t>(handle, functionNode + g_tvalueValueOff) : 0;
        if (functionTag != offsets::TValueFunctionTag || closure < 0x10000)
            throw std::runtime_error("debug.getconstants: function expected");
        if (miscRead<uint8_t>(handle, closure + offsets::ClosureIsC) != 0)
            throw std::runtime_error("debug.getconstants: C closures have no constants");
        const std::uintptr_t proto = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureProto);
        if (!miscValidPtr(proto))
            throw std::runtime_error("debug.getconstants: invalid function");
        const int count = miscRead<int32_t>(handle, proto + offsets::ProtoSizeK);
        const std::uintptr_t sourceArray = miscRead<std::uintptr_t>(handle, proto + offsets::ProtoK);
        if (count < 0 || count > 4096 || (count && !miscValidPtr(sourceArray)))
            throw std::runtime_error("debug.getconstants: invalid constant array");
        const std::uintptr_t result = miscBridgeValue(handle, request, "result", offsets::TagTable);
        if (!miscIsTable(handle, result))
            throw std::runtime_error("debug.getconstants: result buffer unavailable");
        const int32_t sizeArray = miscRead<int32_t>(handle, result + offsets::TableSizeArray);
        const std::uintptr_t array = miscRead<std::uintptr_t>(handle, result + offsets::TableArray);
        if (sizeArray < count || !miscValidPtr(array))
            throw std::runtime_error("debug.getconstants: the result buffer is too small");
        MiscGcPause paused(handle, state);
        for (int index = 0; index < count; ++index) {
            const std::uintptr_t source = sourceArray + size_t(index) * g_tvalueSize;
            const std::uintptr_t target = array + size_t(index) * g_tvalueSize;
            miscCopyDebugValue(handle, source, target);
        }
        return std::to_string(count);
    }

    if (operation == "debug_slot") {
        const size_t separator = payload.find('\n');
        if (separator == std::string::npos)
            throw std::runtime_error("debug slot: invalid request");
        const std::string id = payload.substr(0, separator);
        const std::string mode = payload.substr(separator + 1);
        if (!miscValidId(id) ||
            (mode != "upvalue_get" && mode != "upvalue_set" && mode != "constant_get" &&
             mode != "constant_set" && mode != "stack_get" && mode != "stack_set" && mode != "stack_all"))
            throw std::runtime_error("debug slot: invalid request");
        const std::uintptr_t pending = pendingTable("slot_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, id, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("debug slot: request expected");
        double rawIndex = 0;
        if (!miscBridgeNumber(handle, request, "index", rawIndex) || !std::isfinite(rawIndex) ||
            rawIndex < (mode == "stack_all" ? 0.0 : 1.0) || rawIndex > 4096 || std::floor(rawIndex) != rawIndex)
            throw std::runtime_error("debug slot: index out of range");
        const int index = static_cast<int>(rawIndex);
        MiscGcPause paused(handle, state);
        std::uintptr_t slot = 0;
        int count = 0;
        std::uintptr_t proto = 0;
        if (mode == "stack_get" || mode == "stack_set" || mode == "stack_all") {
            const std::uintptr_t thread = miscBridgeValue(handle, request, "thread", offsets::TagThread);
            if (thread < 0x10000)
                throw std::runtime_error("debug slot: thread expected");
            const std::uintptr_t fn = miscBridgeValue(handle, request, "fn", offsets::TValueFunctionTag);
            double rawOccurrence = 0;
            if (!miscBridgeNumber(handle, request, "occurrence", rawOccurrence) || !std::isfinite(rawOccurrence) ||
                rawOccurrence < 1 || rawOccurrence > 256 || std::floor(rawOccurrence) != rawOccurrence)
                throw std::runtime_error("debug stack: invalid frame occurrence");
            const MiscStackFrame frame = miscStackFrame(handle, thread, fn, static_cast<int>(rawOccurrence));
            count = static_cast<int>((frame.top - frame.base) / g_tvalueSize);
            slot = frame.base + (index > 0 ? size_t(index - 1) * g_tvalueSize : 0);
            if (mode == "stack_all") {
                const std::uintptr_t result = miscBridgeValue(handle, request, "result", offsets::TagTable);
                if (!miscIsTable(handle, result))
                    throw std::runtime_error("debug stack: result buffer unavailable");
                const int32_t capacity = miscRead<int32_t>(handle, result + offsets::TableSizeArray);
                const std::uintptr_t array = miscRead<std::uintptr_t>(handle, result + offsets::TableArray);
                if (count > capacity || !miscValidPtr(array) || count > 256)
                    throw std::runtime_error("debug stack: result buffer is too small");
                for (int position = 0; position < count; ++position)
                    miscCopyDebugValue(handle, slot + size_t(position) * g_tvalueSize, array + size_t(position) * g_tvalueSize);
                return std::to_string(count);
            }
        } else {
            const std::uintptr_t closure = miscBridgeValue(handle, request, "fn", offsets::TValueFunctionTag);
            if (closure < 0x10000)
                throw std::runtime_error("debug slot: function expected");
            if (miscRead<uint8_t>(handle, closure + offsets::ClosureIsC) != 0)
                throw std::runtime_error("debug slot: C closures are not supported");
            proto = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureProto);
            if (!miscValidPtr(proto))
                throw std::runtime_error("debug slot: invalid function");
            if (mode == "upvalue_get" || mode == "upvalue_set") {
                count = miscClosureUpvalueCount(handle, closure);
                if (index <= count)
                    slot = miscUpvalueSlot(handle, closure + offsets::ClosureUpvalues + size_t(index - 1) * g_tvalueSize);
            } else {
                count = miscRead<int32_t>(handle, proto + offsets::ProtoSizeK);
                const std::uintptr_t array = miscRead<std::uintptr_t>(handle, proto + offsets::ProtoK);
                if (count < 0 || count > 4096 || (count && !miscValidPtr(array)))
                    throw std::runtime_error("debug slot: invalid constant array");
                slot = array + size_t(index - 1) * g_tvalueSize;
            }
        }
        if (index > count) {
            if (mode == "constant_get")
                return std::to_string(count) + "\n0";
            if (mode == "upvalue_get" || mode == "stack_get")
                throw std::runtime_error("debug slot: index is past the end (" + std::to_string(index) + " of " + std::to_string(count) + ")");
            return "0";
        }
        const auto arraySlot = [&](const char* key) -> std::uintptr_t {
            const std::uintptr_t holder = miscBridgeValue(handle, request, key, offsets::TagTable);
            if (!miscIsTable(handle, holder))
                throw std::runtime_error("debug slot: the value buffer is unusable");
            const int32_t size = miscRead<int32_t>(handle, holder + offsets::TableSizeArray);
            const std::uintptr_t array = miscRead<std::uintptr_t>(handle, holder + offsets::TableArray);
            if (size < 1 || !miscValidPtr(array))
                throw std::runtime_error("debug slot: the value buffer is unusable");
            return array;
        };
        const auto emitName = [&]() -> size_t {
            const std::string name = mode == "upvalue_get" ? miscUpvalueName(handle, proto, index - 1) : std::string();
            const std::uintptr_t holder = miscBridgeValue(handle, request, "named", offsets::TagTable);
            if (!miscIsTable(handle, holder))
                throw std::runtime_error("debug slot: the name buffer is unusable");
            const int32_t holderSize = miscRead<int32_t>(handle, holder + offsets::TableSizeArray);
            const std::uintptr_t holderArray = miscRead<std::uintptr_t>(handle, holder + offsets::TableArray);
            if (holderSize < static_cast<int32_t>(name.size()) || (name.size() && !miscValidPtr(holderArray)))
                throw std::runtime_error("debug slot: the name buffer is too small");
            for (size_t offset = 0; offset < name.size(); ++offset) {
                const double byteValue = static_cast<double>(static_cast<unsigned char>(name[offset]));
                const std::uintptr_t target = holderArray + offset * g_tvalueSize;
                if (!write_memory<double>(target + g_tvalueValueOff, byteValue, handle) ||
                    !write_memory<uint32_t>(target + g_tvalueValueOff + g_tvalueTagOff, offsets::TagNumber, handle))
                    throw std::runtime_error("debug slot: the name could not be delivered");
            }
            return name.size();
        };
        if (mode == "upvalue_get" || mode == "constant_get" || mode == "stack_get") {
            const std::uintptr_t target = arraySlot("result");
            miscCopyDebugValue(handle, slot, target);
            return std::to_string(count) + "\n" + std::to_string(emitName());
        }
        const std::uintptr_t source = arraySlot("value");
        miscCopyDebugValue(handle, source, slot, true);
        return std::to_string(count);
    }

    if (operation == "debug_proto") {
        const size_t separator = payload.find('\n');
        if (separator == std::string::npos)
            throw std::runtime_error("debug.getproto: invalid request");
        const std::string id = payload.substr(0, separator);
        const std::string mode = payload.substr(separator + 1);
        if (!miscValidId(id))
            throw std::runtime_error("debug.getproto: invalid request");
        const std::uintptr_t pending = pendingTable("proto_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, id, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("debug.getproto: request expected");
        const std::uintptr_t closure = miscBridgeValue(handle, request, "fn", offsets::TValueFunctionTag);
        if (closure < 0x10000)
            throw std::runtime_error("debug.getproto: function expected");
        if (miscRead<uint8_t>(handle, closure + offsets::ClosureIsC) != 0)
            throw std::runtime_error("debug.getproto: C closures are not supported");
        const std::uintptr_t proto = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureProto);
        if (!miscIsLiveProto(handle, proto))
            throw std::runtime_error("debug.getproto: invalid function");
        const int count = miscRead<int32_t>(handle, proto + offsets::ProtoSizeP);
        if (count < 0 || count > 512)
            throw std::runtime_error("debug.getproto: implausible prototype count");
        if (mode == "proto_count")
            return std::to_string(count);
        std::uintptr_t stored = 0;
        const std::uintptr_t nestedArray = miscProtoNestedArray(handle, proto, count, stored);
        if (!nestedArray)
            throw std::runtime_error("debug.getproto: no prototype array");
        const auto nestedProto = [&](int index) -> std::uintptr_t {
            if (index < 0 || index >= count)
                return 0;
            const std::uintptr_t candidate = miscRead<std::uintptr_t>(handle, nestedArray + size_t(index) * sizeof(std::uintptr_t));
            return miscIsLiveProto(handle, candidate) ? candidate : 0;
        };
        if (mode == "proto_fill") {
            const std::uintptr_t shells = miscBridgeValue(handle, request, "shells", offsets::TagTable);
            if (!miscIsTable(handle, shells))
                throw std::runtime_error("debug.getproto: the shell buffer is unusable");
            const int32_t capacity = miscRead<int32_t>(handle, shells + offsets::TableSizeArray);
            const std::uintptr_t array = miscRead<std::uintptr_t>(handle, shells + offsets::TableArray);
            if (capacity < count || !miscValidPtr(array))
                throw std::runtime_error("debug.getproto: the shell buffer is too small");
            const std::uintptr_t environment = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureEnv);
            for (int index = 0; index < count; ++index) {
                const std::uintptr_t target = nestedProto(index);
                if (!target)
                    throw std::runtime_error("debug.getproto: prototype is not readable");
                const std::uintptr_t slot = array + size_t(index) * g_tvalueSize;
                if (miscRead<uint32_t>(handle, slot + g_tvalueValueOff + g_tvalueTagOff) != offsets::TValueFunctionTag)
                    throw std::runtime_error("debug.getproto: a shell is missing");
                const std::uintptr_t shell = miscRead<std::uintptr_t>(handle, slot + g_tvalueValueOff);
                if (shell < 0x10000 || miscRead<uint8_t>(handle, shell + offsets::ClosureIsC) != 0 ||
                    miscRead<uint8_t>(handle, shell + offsets::ClosureNupvalues) != 200)
                    throw std::runtime_error("debug.getproto: invalid proto shell");
                if (!miscWriteProtoClosure(handle, shell, target, environment))
                    throw std::runtime_error("debug.getproto: a prototype needs more upvalues than the shell can hold");
            }
            return "1";
        }
        const auto readIndex = [&]() -> int {
            double rawIndex = 0;
            if (!miscBridgeNumber(handle, request, "index", rawIndex) || !std::isfinite(rawIndex) || rawIndex < 1 ||
                rawIndex > count || std::floor(rawIndex) != rawIndex)
                throw std::runtime_error("debug.getproto: no prototype at that index");
            return static_cast<int>(rawIndex);
        };
        if (mode == "proto_one") {
            const std::uintptr_t target = nestedProto(readIndex() - 1);
            if (!target)
                throw std::runtime_error("debug.getproto: no prototype at that index");
            const std::uintptr_t shell = miscBridgeValue(handle, request, "shell", offsets::TValueFunctionTag);
            if (shell < 0x10000 || miscRead<uint8_t>(handle, shell + offsets::ClosureIsC) != 0 ||
                miscRead<uint8_t>(handle, shell + offsets::ClosureNupvalues) != 200)
                throw std::runtime_error("debug.getproto: invalid proto shell");
            const std::uintptr_t environment = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureEnv);
            if (!miscWriteProtoClosure(handle, shell, target, environment))
                throw std::runtime_error("debug.getproto: a prototype needs more upvalues than the shell can hold");
            return "1";
        }
        const std::uintptr_t wanted = nestedProto(readIndex() - 1);
        if (!wanted)
            throw std::runtime_error("debug.getproto: no prototype at that index");
        const std::uintptr_t result = miscBridgeValue(handle, request, "result", offsets::TagTable);
        if (!miscIsTable(handle, result))
            throw std::runtime_error("debug.getproto: invalid result buffer");
        const int32_t capacity = miscRead<int32_t>(handle, result + offsets::TableSizeArray);
        const std::uintptr_t array = miscRead<std::uintptr_t>(handle, result + offsets::TableArray);
        if (capacity <= 0 || !miscValidPtr(array))
            throw std::runtime_error("debug.getproto: invalid result buffer");
        size_t output = 0;
        miscWalkLiveObjects(handle, state, [&](std::uintptr_t live, std::uint32_t tag) {
            if (tag != offsets::TValueFunctionTag)
                return true;
            if (miscRead<std::uintptr_t>(handle, live + offsets::ClosureProto) != wanted)
                return true;
            const std::uintptr_t target = array + output * g_tvalueSize;
            if (!write_memory<std::uintptr_t>(target + g_tvalueValueOff, live, handle) ||
                !write_memory<uint32_t>(target + g_tvalueValueOff + g_tvalueTagOff, offsets::TValueFunctionTag, handle))
                throw std::runtime_error("debug.getproto: the result could not be delivered");
            ++output;
            return output < static_cast<size_t>(capacity);
        }, true);
        return std::to_string(output);
    }

    if (operation == "hookfunction" || operation == "restorefunction") {
        if (!miscValidId(payload))
            throw std::runtime_error(operation + ": invalid request id");
        const std::uintptr_t pending = pendingTable(operation == "hookfunction" ? "hook_pending" : "restore_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error(operation + ": pending entry not found");
        if (!miscWriteNumber(handle, request, "status", 3.0))
            throw std::runtime_error(operation + ": could not claim request");
        try {
            if (operation == "hookfunction") {
                const std::uintptr_t target = miscBridgeValue(handle, request, "target", offsets::TValueFunctionTag);
                const std::uintptr_t hook = miscBridgeValue(handle, request, "hook", offsets::TValueFunctionTag);
                const std::uintptr_t shell = miscBridgeValue(handle, request, "shell", offsets::TValueFunctionTag);
                if (!target || !hook || !shell)
                    throw std::runtime_error("hookfunction: function expected");
                int nups1 = 0;
                int nups2 = 0;
                miscApplyHook(handle, state, target, hook, shell,
                    miscBridgeInt(handle, request, "target_nups", -1),
                    miscBridgeInt(handle, request, "hook_nups", -1), nups1, nups2);
                if (!miscWriteNumber(handle, request, "nups1", double(nups1)) ||
                    !miscWriteNumber(handle, request, "nups2", double(nups2)) ||
                    !miscWriteNumber(handle, request, "status", 1.0))
                    throw std::runtime_error("hookfunction: could not publish the result");
            } else {
                const std::uintptr_t target = miscBridgeValue(handle, request, "target", offsets::TValueFunctionTag);
                const std::uintptr_t source = miscBridgeValue(handle, request, "source", offsets::TValueFunctionTag);
                if (!target || !source)
                    throw std::runtime_error("restorefunction: function expected");
                const int nups = miscRestoreClosure(handle, state, target, source,
                    miscBridgeInt(handle, request, "target_nups", -1),
                    miscBridgeInt(handle, request, "source_nups", -1));
                if (!miscWriteNumber(handle, request, "nups1", double(nups)) ||
                    !miscWriteNumber(handle, request, "status", 1.0))
                    throw std::runtime_error("restorefunction: could not publish the result");
            }
            return "1";
        } catch (...) {
            miscWriteNumber(handle, request, "status", 4.0);
            throw;
        }
    }

    if (operation == "getthreadidentity" || operation == "setthreadidentity") {
        const size_t sep = payload.find('\n');
        const std::string id = payload.substr(0, sep);
        if (!miscValidId(id) || (operation == "setthreadidentity" && sep == std::string::npos) ||
            (operation == "getthreadidentity" && sep != std::string::npos))
            throw std::runtime_error(operation + ": invalid request");
        const std::uintptr_t pending = pendingTable("identity_pending");
        const std::uintptr_t entry = miscBridgeValue(handle, pending, id, offsets::TagTable);
        if (!miscIsTable(handle, entry))
            throw std::runtime_error(operation + ": pending entry not found");
        const std::uintptr_t thread = miscBridgeValue(handle, entry, "thread", 9u);
        if (!miscValidPtr(thread) || miscRead<uint8_t>(handle, thread) != 9u)
            throw std::runtime_error("calling thread unavailable");
        const std::uintptr_t extra = miscRead<std::uintptr_t>(handle, thread + offsets::LuaUserdata);
        if (!miscValidPtr(extra))
            throw std::runtime_error("calling thread unavailable");
        const uint32_t current = miscRead<uint32_t>(handle, extra + offsets::ExtraIdentity);
        if (operation == "getthreadidentity")
            return std::to_string(current);
        const std::string requested = payload.substr(sep + 1);
        uint32_t identity = 0;
        const auto parsed = std::from_chars(requested.data(), requested.data() + requested.size(), identity);
        if (parsed.ec != std::errc{} || parsed.ptr != requested.data() + requested.size())
            throw std::runtime_error("invalid identity");
        const uint64_t capabilities = identity == 8 ? offsets::MaxCapabilities
            : (0xffffffffffffff00ull | miscIdentityToCapabilities(identity));
        const bool capsOk = write_memory<uint64_t>(extra + offsets::ExtraCapabilities, capabilities, handle);
        const bool idOk = write_memory<uint32_t>(extra + offsets::ExtraIdentity, identity, handle);
        if (!capsOk || !idOk)
            throw std::runtime_error("could not update thread");
        return "";
    }

    if (operation == "lz4compress") {
        constexpr size_t maxData = 10 * 1024 * 1024;
        if (payload.size() > maxData)
            throw std::runtime_error("lz4compress: data exceeds 10 MiB");
        const int capacity = LZ4_compressBound(static_cast<int>(payload.size()));
        if (!capacity)
            throw std::runtime_error("lz4compress: invalid input size");
        std::string compressed(static_cast<size_t>(capacity), '\0');
        const int size = LZ4_compress_default(payload.data(), compressed.data(), static_cast<int>(payload.size()), capacity);
        if (!size)
            throw std::runtime_error("lz4compress: compression failed");
        compressed.resize(static_cast<size_t>(size));
        return compressed;
    }

    if (operation == "lz4decompress") {
        constexpr size_t maxData = 10 * 1024 * 1024;
        const size_t end = payload.find('\n');
        if (end == std::string::npos || end > 8 || end == 0)
            throw std::runtime_error("lz4decompress: invalid size");
        size_t expected = 0;
        const auto parsed = std::from_chars(payload.data(), payload.data() + end, expected);
        if (parsed.ec != std::errc{} || parsed.ptr != payload.data() + end || expected > maxData)
            throw std::runtime_error("lz4decompress: invalid size");
        const std::string data = payload.substr(end + 1);
        if (data.size() > static_cast<size_t>(LZ4_compressBound(static_cast<int>(maxData))))
            throw std::runtime_error("lz4decompress: data exceeds limit");
        std::string decompressed(expected, '\0');
        const int size = LZ4_decompress_safe(data.data(), decompressed.data(), static_cast<int>(data.size()), static_cast<int>(expected));
        if (size < 0 || static_cast<size_t>(size) != expected)
            throw std::runtime_error("lz4decompress: invalid data or size");
        return decompressed;
    }

    if (operation == "getnilinstances") {
        static constexpr const char* kLease = "00000000-0000-0000-0000-000000000001";
        miscGcLeaseRequest(handle, state, kLease, false);
        try {
            const std::uintptr_t result = miscBridgeValue(handle, miscRoot, "nilinstances_ref", offsets::TagTable);
            if (!miscIsTable(handle, result))
                throw std::runtime_error("getnilinstances: result buffer unavailable");
            const int32_t capacity = miscRead<int32_t>(handle, result + offsets::TableSizeArray);
            const std::uintptr_t array = miscRead<std::uintptr_t>(handle, result + offsets::TableArray);
            if (capacity <= 0 || capacity > 262144 || !miscValidPtr(array))
                throw std::runtime_error("getnilinstances: invalid result buffer");

            const std::uintptr_t global = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
            const std::uintptr_t registrySlot = global + offsets::GlobalRegistry;
            const std::uintptr_t registry = miscValidPtr(global)
                ? miscRead<std::uintptr_t>(handle, registrySlot + g_tvalueValueOff) : 0;
            if (!miscValidPtr(registry) || miscRead<uint32_t>(handle, registrySlot + g_tvalueTagOff) != offsets::TagTable ||
                !g_miscLayout)
                throw std::runtime_error("getnilinstances: lua registry unavailable");
            const MiscTableLayout& layout = *g_miscLayout;

            std::uintptr_t cache = 0;
            {
                const uint8_t logSize = miscRead<uint8_t>(handle, registry + offsets::TableLsizenode);
                const std::uintptr_t nodes = miscRead<std::uintptr_t>(handle, registry + layout.nodesOff);
                if (logSize <= 16 && miscValidPtr(nodes)) {
                    const size_t nodeCount = size_t{ 1 } << logSize;
                    std::vector<uint8_t> snapshot(nodeCount * layout.stride);
                    if (miscReadBytes(handle, nodes, snapshot.data(), snapshot.size())) {
                        for (size_t i = 0; i < nodeCount; ++i) {
                            const size_t nodeOff = i * layout.stride;
                            uint32_t keyTag = 0, valueTag = 0;
                            uintptr_t key = 0, value = 0;
                            std::memcpy(&keyTag, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueTagOff, 4);
                            std::memcpy(&key, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueValueOff, 8);
                            std::memcpy(&valueTag, snapshot.data() + nodeOff + g_tvalueValueOff + g_tvalueTagOff, 4);
                            std::memcpy(&value, snapshot.data() + nodeOff + g_tvalueValueOff, 8);
                            if ((keyTag & 0xF) == 2 && key == ModuleBase() + offsets::PushInstance &&
                                valueTag == offsets::TagTable && miscIsTable(handle, value)) {
                                cache = value;
                                break;
                            }
                        }
                    }
                }
            }
            if (!cache)
                throw std::runtime_error("getnilinstances: instance cache unavailable");

            size_t count = 0;
            const uint8_t logSize = miscRead<uint8_t>(handle, cache + offsets::TableLsizenode);
            const std::uintptr_t nodes = miscRead<std::uintptr_t>(handle, cache + layout.nodesOff);
            if (logSize > 16 || !miscValidPtr(nodes))
                throw std::runtime_error("getnilinstances: invalid instance cache");
            const size_t nodeCount = size_t{ 1 } << logSize;
            std::vector<uint8_t> snapshot(nodeCount * layout.stride);
            if (!miscReadBytes(handle, nodes, snapshot.data(), snapshot.size()))
                throw std::runtime_error("getnilinstances: could not read instance cache");
            for (size_t i = 0; i < nodeCount; ++i) {
                const size_t nodeOff = i * layout.stride;
                uint32_t keyTag = 0, valueTag = 0;
                uintptr_t value = 0;
                std::memcpy(&keyTag, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueTagOff, 4);
                std::memcpy(&valueTag, snapshot.data() + nodeOff + g_tvalueValueOff + g_tvalueTagOff, 4);
                std::memcpy(&value, snapshot.data() + nodeOff + g_tvalueValueOff, 8);
                if ((keyTag & 0xF) != 2 || valueTag != offsets::TagUserdata || !miscValidPtr(value))
                    continue;
                if (count >= static_cast<size_t>(capacity))
                    break;
                const std::uintptr_t target = array + count * size_t(g_tvalueSize);
                if (!write_memory<std::uintptr_t>(target + g_tvalueValueOff, value, handle) ||
                    !write_memory<std::uint32_t>(target + g_tvalueValueOff + g_tvalueTagOff, offsets::TagUserdata, handle))
                    throw std::runtime_error("getnilinstances: result write failed");
                ++count;
            }
            return std::to_string(count);
        } catch (...) {
            miscGcLeaseRequest(handle, state, kLease, true);
            throw;
        }
    }

    if (operation == "getrunningscripts") {
        if (!miscValidId(payload))
            throw std::runtime_error("getrunningscripts: invalid request");
        const std::uintptr_t request = miscBridgeValue(handle, pendingTable("runningscripts_pending"), payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("getrunningscripts: pending entry not found");
        const std::uintptr_t result = miscBridgeValue(handle, request, "result", offsets::TagTable);
        if (!miscIsTable(handle, result))
            throw std::runtime_error("getrunningscripts: result buffer unavailable");
        const int32_t capacity = miscRead<int32_t>(handle, result + offsets::TableSizeArray);
        const std::uintptr_t array = miscRead<std::uintptr_t>(handle, result + offsets::TableArray);
        if (capacity <= 0 || capacity > 262144 || !miscValidPtr(array))
            throw std::runtime_error("getrunningscripts: invalid result buffer");

        std::unordered_map<std::uintptr_t, std::uintptr_t> cacheMap;
        if (g_miscLayout) {
            const std::uintptr_t cache = miscFindInstanceCache(handle, state, ModuleBase(), nullptr);
            const MiscTableLayout& layout = *g_miscLayout;
            const uint8_t logSize = cache ? miscRead<uint8_t>(handle, cache + offsets::TableLsizenode) : 0;
            const std::uintptr_t nodes = cache ? miscRead<std::uintptr_t>(handle, cache + layout.nodesOff) : 0;
            if (logSize <= 20 && miscValidPtr(nodes)) {
                const size_t nodeCount = size_t{ 1 } << logSize;
                const size_t bytes = nodeCount * layout.stride;
                if (bytes != 0 && bytes <= (8 << 20)) {
                    std::vector<uint8_t> snapshot(bytes);
                    if (miscReadBytes(handle, nodes, snapshot.data(), bytes)) {
                        for (size_t i = 0; i < nodeCount; ++i) {
                            const size_t nodeOff = i * layout.stride;
                            uint32_t keyTag = 0, valueTag = 0;
                            uintptr_t key = 0, value = 0;
                            std::memcpy(&keyTag, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueTagOff, 4);
                            std::memcpy(&key, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueValueOff, 8);
                            std::memcpy(&valueTag, snapshot.data() + nodeOff + g_tvalueValueOff + g_tvalueTagOff, 4);
                            std::memcpy(&value, snapshot.data() + nodeOff + g_tvalueValueOff, 8);
                            if ((keyTag & 0xF) == 2 && valueTag == offsets::TagUserdata && miscValidPtr(key) && miscValidPtr(value))
                                cacheMap.emplace(key, value);
                        }
                    }
                }
            }
        }

        std::vector<std::uintptr_t> scripts;
        miscWalkLiveObjects(handle, state, [&](std::uintptr_t live, std::uint32_t tag) {
            if (tag != 9u)
                return true;
            const std::uintptr_t extra = miscRead<std::uintptr_t>(handle, live + offsets::LuaUserdata);
            if (!miscValidPtr(extra))
                return true;
            const std::uintptr_t script = miscRead<std::uintptr_t>(handle, extra + offsets::ExtraScript);
            const std::uintptr_t reference = miscRead<std::uintptr_t>(handle, extra + offsets::ExtraScriptRef);
            const int32_t uses = miscValidPtr(reference) ? miscRead<int32_t>(handle, reference + offsets::RefUses) : 0;
            if (!miscValidPtr(script) || !miscValidPtr(reference) || uses <= 0)
                return true;
            const auto found = cacheMap.find(script);
            if (found == cacheMap.end())
                return true;
            if (std::find(scripts.begin(), scripts.end(), found->second) != scripts.end())
                return true;
            scripts.push_back(found->second);
            return true;
        }, true);

        size_t count = 0;
        for (; count < scripts.size() && count < static_cast<size_t>(capacity); ++count) {
            const std::uintptr_t target = array + count * size_t(g_tvalueSize);
            if (!write_memory<std::uintptr_t>(target + g_tvalueValueOff, scripts[count], handle) ||
                !write_memory<std::uint32_t>(target + g_tvalueValueOff + g_tvalueTagOff, offsets::TagUserdata, handle))
                throw std::runtime_error("getrunningscripts: could not deliver scripts");
        }
        return std::to_string(count);
    }

    if (operation == "functionhash") {
        if (!miscValidId(payload))
            throw std::runtime_error("getfunctionhash: invalid request");
        const std::uintptr_t pending = pendingTable("hash_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("getfunctionhash: pending entry not found");
        const std::uintptr_t fn = miscBridgeValue(handle, request, "fn", offsets::TValueFunctionTag);
        if (!fn)
            throw std::runtime_error("getfunctionhash: function expected");
        const std::uintptr_t proto = miscRead<std::uintptr_t>(handle, fn + offsets::ClosureProto);
        if (!miscValidPtr(proto))
            throw std::runtime_error("getfunctionhash: prototype unavailable");

        XXH64_state_t* hash = XXH64_createState();
        if (!hash)
            throw std::runtime_error("getfunctionhash: hasher unavailable");
        XXH64_reset(hash, 0);
        const uint8_t isVararg = miscRead<uint8_t>(handle, proto + 3);
        const uint8_t numparams = miscRead<uint8_t>(handle, proto + 7);
        XXH64_update(hash, &isVararg, sizeof(isVararg));
        XXH64_update(hash, &numparams, sizeof(numparams));

        const int32_t sizeCode = miscRead<int32_t>(handle, proto + offsets::ProtoSizeCode);
        const std::uintptr_t code = miscRead<std::uintptr_t>(handle, proto + offsets::ProtoCode);
        if (sizeCode <= 0 || sizeCode > (1 << 24) || !miscValidPtr(code))
        {
            XXH64_freeState(hash);
            throw std::runtime_error("getfunctionhash: code unavailable");
        }
        {
            std::vector<uint8_t> bytes(size_t(sizeCode) * sizeof(std::uint32_t));
            if (!miscReadBytes(handle, code, bytes.data(), bytes.size()))
            {
                XXH64_freeState(hash);
                throw std::runtime_error("getfunctionhash: code unreadable");
            }
            XXH64_update(hash, bytes.data(), bytes.size());
        }

        const int32_t sizeK = miscRead<int32_t>(handle, proto + offsets::ProtoSizeK);
        const std::uintptr_t constants = miscRead<std::uintptr_t>(handle, proto + offsets::ProtoK);
        if (sizeK > 0 && sizeK < (1 << 20) && miscValidPtr(constants)) {
            for (int32_t index = 0; index < sizeK; ++index) {
                const std::uintptr_t slot = constants + size_t(index) * g_tvalueSize;
                const uint32_t tag = miscRead<uint32_t>(handle, slot + g_tvalueTagOff) & 0xF;
                const std::uintptr_t value = miscRead<std::uintptr_t>(handle, slot + g_tvalueValueOff);
                XXH64_update(hash, &tag, sizeof(tag));
                if (tag == 5u) {
                    const uint32_t length = miscRead<uint32_t>(handle, value + offsets::TStringLen);
                    if (length > 0 && length < (1u << 24) && miscValidPtr(value)) {
                        std::vector<uint8_t> text(length);
                        if (miscReadBytes(handle, value + offsets::TStringData, text.data(), text.size()))
                            XXH64_update(hash, text.data(), text.size());
                    }
                } else if (tag == 3u || tag == 1u) {
                    XXH64_update(hash, &value, sizeof(value));
                }
            }
        }
        const XXH64_hash_t digest = XXH64_digest(hash);
        XXH64_freeState(hash);
        char text[17] = {};
        std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(digest));
        return std::string(text);
    }

    if (operation == "getcallbackvalue") {
        const size_t separator = payload.find('\n');
        if (separator != 36)
            throw std::runtime_error("getcallbackvalue: invalid request");
        const std::string id = payload.substr(0, separator);
        if (!miscValidId(id))
            throw std::runtime_error("getcallbackvalue: invalid request id");
        const std::string property = payload.substr(separator + 1);
        const std::uintptr_t pending = pendingTable("callback_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, id, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("getcallbackvalue: pending entry not found");
        const std::uintptr_t userdata = miscBridgeValue(handle, request, "instance", offsets::TagUserdata);
        if (!miscValidPtr(userdata) || miscRead<uint8_t>(handle, userdata) != offsets::TagUserdata)
            throw std::runtime_error("getcallbackvalue: Instance expected");
        const std::uintptr_t instance = miscRead<std::uintptr_t>(handle, userdata + 0x10);
        if (!miscValidPtr(instance))
            throw std::runtime_error("getcallbackvalue: Instance unavailable");

        const std::uintptr_t closure = miscFindCallbackClosure(handle, state, instance);
        if (!closure)
            return "0";
        if (!miscReplaceField(handle, request, "callback", offsets::TValueFunctionTag, closure))
            return "0";
        return "1";
    }

    if (operation == "getgc") {
        const size_t separator = payload.find('\n');
        if (separator != 36 || (payload.size() != separator + 2) || (payload.back() != '0' && payload.back() != '1'))
            throw std::runtime_error("getgc: invalid request");
        const std::string id = payload.substr(0, separator);
        if (!miscValidId(id))
            throw std::runtime_error("getgc: invalid request id");
        const bool include_tables = payload.back() == '1';
        const std::uintptr_t pending = pendingTable("gc_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, id, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("getgc: pending entry not found");
        const std::uintptr_t result = miscBridgeValue(handle, request, "result", offsets::TagTable);
        if (!miscIsTable(handle, result))
            throw std::runtime_error("getgc: result buffer unavailable");
        const int32_t capacity = miscRead<int32_t>(handle, result + offsets::TableSizeArray);
        const std::uintptr_t array = miscRead<std::uintptr_t>(handle, result + offsets::TableArray);
        if (capacity <= 0 || capacity > 262144 || !miscValidPtr(array))
            throw std::runtime_error("getgc: invalid result capacity");

        MiscGcPause paused(handle, state);
        std::vector<uint8_t> output;
        output.reserve(static_cast<size_t>(capacity) * g_tvalueSize);
        size_t count = 0;
        std::vector<uint8_t> entry(g_tvalueSize, 0);
        miscWalkLiveObjects(handle, state, [&](std::uintptr_t live, std::uint32_t tag) {
            bool take = tag == offsets::TValueFunctionTag;
            if (!take && include_tables && (tag == offsets::TagTable || tag == offsets::TagUserdata))
                take = true;
            if (!take)
                return true;
            if (count >= static_cast<size_t>(capacity))
                return false;
            std::fill(entry.begin(), entry.end(), uint8_t{ 0 });
            const std::uintptr_t value = live;
            std::memcpy(entry.data() + g_tvalueValueOff, &value, sizeof(value));
            const std::uint32_t tvalTag = tag;
            std::memcpy(entry.data() + g_tvalueValueOff + g_tvalueTagOff, &tvalTag, sizeof(tvalTag));
            output.insert(output.end(), entry.begin(), entry.end());
            ++count;
            return true;
        }, true);
        if (count && !miscWriteBytes(handle, array, output.data(), output.size()))
            throw std::runtime_error("getgc: could not deliver objects");
        return std::to_string(count);
    }

    if (operation == "cache_prepare") {
        if (!miscValidId(payload))
            throw std::runtime_error("cache: invalid request id");
        const std::uintptr_t global = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
        const std::uintptr_t registrySlot = global + offsets::GlobalRegistry;
        const std::uintptr_t registry = miscValidPtr(global) ? miscRead<std::uintptr_t>(handle, registrySlot + g_tvalueValueOff) : 0;
        if (!miscValidPtr(registry) || miscRead<uint32_t>(handle, registrySlot + g_tvalueTagOff) != offsets::TagTable)
            throw std::runtime_error("cache: lua registry unavailable");

        const std::uintptr_t pending = pendingTable("cache_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("cache: pending entry not found");
        const std::uintptr_t userdata = miscBridgeValue(handle, request, "instance", offsets::TagUserdata);
        if (!miscValidPtr(userdata) || miscRead<uint8_t>(handle, userdata) != offsets::TagUserdata)
            throw std::runtime_error("cache: invalid instance userdata");
        const std::uintptr_t native = miscRead<std::uintptr_t>(handle, userdata + 0x10);
        if (!miscValidPtr(native))
            throw std::runtime_error("cache: invalid instance userdata");

        
        
        std::uintptr_t cached = 0;
        int32_t keyExtra = 0;
        bool foundCache = false;
        if (g_miscLayout) {
            const MiscTableLayout& layout = *g_miscLayout;
            const uint8_t logSize = miscRead<uint8_t>(handle, registry + offsets::TableLsizenode);
            const std::uintptr_t nodes = miscRead<std::uintptr_t>(handle, registry + layout.nodesOff);
            if (logSize <= 16 && miscValidPtr(nodes)) {
                const size_t count = size_t{ 1 } << logSize;
                std::vector<uint8_t> snapshot(count * layout.stride);
                if (miscReadBytes(handle, nodes, snapshot.data(), snapshot.size())) {
                    for (size_t i = 0; i < count && !foundCache; ++i) {
                        const size_t nodeOff = i * layout.stride;
                        uint32_t keyTag = 0, valueTag = 0;
                        uintptr_t key = 0, value = 0;
                        std::memcpy(&keyTag, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueTagOff, 4);
                        std::memcpy(&key, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueValueOff, 8);
                        std::memcpy(&valueTag, snapshot.data() + nodeOff + g_tvalueValueOff + g_tvalueTagOff, 4);
                        std::memcpy(&value, snapshot.data() + nodeOff + g_tvalueValueOff, 8);
                        if ((keyTag & 0xF) == 2 && key == ModuleBase() + offsets::PushInstance) {
                            std::memcpy(&keyExtra, snapshot.data() + nodeOff + layout.keyBaseOff + g_tvalueValueOff + sizeof(uintptr_t), 4);
                            if (valueTag == offsets::TagTable && miscIsTable(handle, value)) {
                                cached = value;
                                foundCache = true;
                            }
                        }
                    }
                }
            }
        }
        if (!foundCache)
            throw std::runtime_error("cache: instance cache table not found");

        const std::uintptr_t cacheNode = miscBridgeNode(handle, miscRoot, "cache_ref", nullptr);
        const std::uintptr_t keyNode = miscBridgeNode(handle, request, "key", nullptr);
        if (!cacheNode || !keyNode ||
            !write_memory<std::uintptr_t>(cacheNode + g_tvalueValueOff, cached, handle) ||
            !write_memory<std::uintptr_t>(keyNode + g_tvalueValueOff, native, handle) ||
            !write_memory<int32_t>(keyNode + g_tvalueValueOff + sizeof(uintptr_t), keyExtra, handle) ||
            !write_memory<uint32_t>(keyNode + g_tvalueValueOff + g_tvalueTagOff, 2u, handle))
            throw std::runtime_error("cache: could not prepare luau values");
        return "";
    }

    if (operation == "getconnections") {
        if (!miscValidId(payload))
            throw std::runtime_error("getconnections: invalid request");
        if (g_knownConnections.size() > 8192)
            g_knownConnections.clear();
        if (g_suppressedConnections.size() > 8192)
            g_suppressedConnections.clear();
        const std::uintptr_t pending = pendingTable("connections_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("getconnections: pending entry not found");
        const std::uintptr_t sentinel = miscNativeUserdata(handle, request, "sentinel");
        const std::uintptr_t entries = miscBridgeValue(handle, request, "entries", offsets::TagTable);
        if (!miscIsTable(handle, entries))
            throw std::runtime_error("getconnections: entries unavailable");
        const int32_t capacity = miscRead<int32_t>(handle, entries + offsets::TableSizeArray);
        if (capacity <= 0 || capacity > 1024)
            throw std::runtime_error("getconnections: invalid result capacity");

        std::vector<std::uintptr_t> walked;
        std::uintptr_t current = miscRead<std::uintptr_t>(handle, sentinel + offsets::ConnectionNext);
        while (miscValidPtr(current) && current != sentinel && walked.size() < static_cast<size_t>(capacity)) {
            if (std::find(walked.begin(), walked.end(), current) != walked.end())
                break;
            walked.push_back(current);
            current = miscRead<std::uintptr_t>(handle, current + offsets::ConnectionNext);
        }

        const std::uintptr_t callerGlobal = miscRead<std::uintptr_t>(handle, state + offsets::LuaGlobal);
        const std::uintptr_t onceProbe = miscBridgeValue(handle, request, "once_probe", offsets::TagTable);
        const std::vector<MiscOnceRegion> onceRegions = miscDetectOnceRegions(handle, onceProbe);
        std::string body;
        size_t output = 0;
        for (const std::uintptr_t connection : walked) {
            const std::uint64_t connectionKey = connection ^ (static_cast<std::uint64_t>(PID) * 0x9e3779b97f4a7c15ULL);
            if (g_suppressedConnections.find(connectionKey) != g_suppressedConnections.end())
                continue;
            const std::uintptr_t record = miscArrayTable(handle, entries, output + 1, offsets::TagTable);
            if (!record)
                break;
            const std::uintptr_t weak = miscWeakObject(handle, connection);
            const std::uintptr_t thread = miscValidPtr(weak) ? miscRead<std::uintptr_t>(handle, weak + offsets::SlotThread) : 0;
            const bool threadValid = miscValidPtr(thread) && miscRead<uint8_t>(handle, thread) == 9u;
            const std::uintptr_t function = miscConnectionFunction(handle, state, weak);
            const std::uintptr_t threadGlobal = threadValid ? miscRead<std::uintptr_t>(handle, thread + offsets::LuaGlobal) : 0;
            const bool foreign = threadValid && miscValidPtr(callerGlobal) && threadGlobal != callerGlobal;
            const bool luaFunction = !foreign && function != 0 && miscRead<uint8_t>(handle, function + offsets::ClosureIsC) == 0;
            const bool hasFunction = luaFunction && miscReplaceField(handle, record, "fn", offsets::TValueFunctionTag, function);
            const bool hasThread = threadValid && miscReplaceField(handle, record, "thread", 9u, thread);
            const std::uintptr_t enabledValue = miscRead<std::uintptr_t>(handle, connection + offsets::ConnectionEnabled);
            const bool enabled = enabledValue != 0;
            const bool isOnce = miscConnectionIsOnce(handle, connection, onceRegions);
            g_knownConnections[connectionKey] = enabledValue ? enabledValue : 1;

            std::ostringstream line;
            line << std::hex << connection << std::dec << ',' << (enabled ? 1 : 0) << ','
                 << (hasFunction ? 1 : 0) << ',' << (hasThread ? 1 : 0) << ','
                 << (foreign ? 1 : 0) << ',' << (isOnce ? 1 : 0) << '\n';
            body += line.str();
            ++output;
        }
        return body;
    }

    if (operation == "connection_action") {
        const auto part = miscFields(payload);
        if (part.size() != 2)
            throw std::runtime_error("getconnections: invalid action");
        const std::uintptr_t connection = miscParseHex(part[0]);
        const std::uint64_t knownKey = connection ^ (static_cast<std::uint64_t>(PID) * 0x9e3779b97f4a7c15ULL);
        const auto known = g_knownConnections.find(knownKey);
        if (!miscValidPtr(connection) || known == g_knownConnections.end() ||
            !miscValidPtr(miscRead<std::uintptr_t>(handle, connection + offsets::ConnectionSlotWrapper)))
            throw std::runtime_error("getconnections: invalid connection");
        const std::uintptr_t field = connection + offsets::ConnectionEnabled;
        const std::uintptr_t previous = miscRead<std::uintptr_t>(handle, field);
        if (part[1] == "get")
            return previous ? "1" : "0";
        if (part[1] == "once_fired") {
            if (!write_memory<std::uintptr_t>(field, 0, handle))
                throw std::runtime_error("getconnections: write failed");
            g_suppressedConnections.insert(knownKey);
            g_knownConnections.erase(known);
            return previous ? "1" : "0";
        }
        if (part[1] == "disable" || part[1] == "disconnect") {
            if (!write_memory<std::uintptr_t>(field, 0, handle))
                throw std::runtime_error("getconnections: write failed");
            if (part[1] == "disconnect")
                g_knownConnections.erase(known);
            return previous ? "1" : "0";
        }
        if (part[1] == "enable") {
            if (!write_memory<std::uintptr_t>(field, known->second ? known->second : 1, handle))
                throw std::runtime_error("getconnections: write failed");
            return previous ? "1" : "0";
        }
        throw std::runtime_error("getconnections: unknown action");
    }

    if (operation == "fireclickdetector") {
        const auto part = miscFields(payload);
        if (part.size() != 3 || !miscValidId(part[0]))
            throw std::runtime_error("fireclickdetector: invalid request");
        float distance = 0.0f;
        try {
            distance = std::stof(part[1]);
        } catch (const std::exception&) {
            throw std::runtime_error("fireclickdetector: invalid distance");
        }
        if (!std::isfinite(distance))
            throw std::runtime_error("fireclickdetector: invalid distance");
        if (!m_injector || !m_injector->ready())
            throw std::runtime_error("fireclickdetector: injector unavailable");
        const std::uintptr_t pending = pendingTable("click_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, part[0], offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("fireclickdetector: pending entry not found");
        const std::uintptr_t detector = miscNativeUserdata(handle, request, "detector");
        const std::uintptr_t player = miscNativeUserdata(handle, request, "player");
        const std::uintptr_t base = ModuleBase();
        bool ok = false;
        if (part[2] == "MouseClick")
            ok = miscFireClickAbsolute(*m_injector, base + offsets::FireMouseClick, detector, distance, player);
        else if (part[2] == "RightMouseClick")
            ok = miscFireClickAbsolute(*m_injector, base + offsets::FireRightMouseClick, detector, distance, player);
        else if (part[2] == "MouseHoverEnter")
            ok = miscCallAbsolute(*m_injector, base + offsets::FireMouseHoverEnter, detector, player);
        else if (part[2] == "MouseHoverLeave")
            ok = miscCallAbsolute(*m_injector, base + offsets::FireMouseHoverLeave, detector, player);
        else
            throw std::runtime_error("fireclickdetector: invalid event name");
        return ok ? "1" : "0";
    }

    if (operation == "replicatesignal") {
        const auto part = miscFields(payload);
        if (part.size() != 2 || !miscValidId(part[0]))
            throw std::runtime_error("replicatesignal: invalid request");
        size_t argumentCount = 0;
        const auto parsed = std::from_chars(part[1].data(), part[1].data() + part[1].size(), argumentCount);
        if (parsed.ec != std::errc{} || parsed.ptr != part[1].data() + part[1].size() || argumentCount > 64)
            throw std::runtime_error("replicatesignal: invalid argument count");
        
        
        throw std::runtime_error("replicatesignal: native replication is unavailable (unverified argument-conversion and raise ABI)");
    }

    if (operation == "getscriptfromthread" || operation == "getscriptfromthread_async") {
        
        
        
        const bool cachedOnly = operation == "getscriptfromthread_async";
        if (!miscValidId(payload))
            throw std::runtime_error("getscriptfromthread: invalid request id");
        const std::uintptr_t pending = pendingTable("thread_script_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("getscriptfromthread: pending entry not found");
        if (!miscWriteNumber(handle, request, "status", 3.0))
            throw std::runtime_error("getscriptfromthread: could not claim request");
        try {
            const bool found = miscPublishThreadScript(handle, state, ModuleBase(), request, cachedOnly,
                m_injector.get(), ModuleBase() + offsets::PushInstance);
            if (!miscWriteNumber(handle, request, "count", found ? 1.0 : 0.0) ||
                !miscWriteNumber(handle, request, "status", 1.0))
                throw std::runtime_error("getscriptfromthread: could not publish result");
            return found ? "1" : "0";
        } catch (...) {
            miscWriteNumber(handle, request, "status", 4.0);
            throw;
        }
    }

    if (operation == "namecall_method" || operation == "namecall_method_async") {
        
        
        if (!miscValidId(payload))
            throw std::runtime_error("getnamecallmethod: invalid request id");
        const std::uintptr_t pending = pendingTable("namecall_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("getnamecallmethod: pending entry not found");
        if (!miscWriteNumber(handle, request, "status", 3.0))
            throw std::runtime_error("getnamecallmethod: could not claim request");
        try {
            int32_t length = 0;
            miscPublishNamecallMethod(handle, request, length);
            if (!miscWriteNumber(handle, request, "count", static_cast<double>(length)) ||
                !miscWriteNumber(handle, request, "status", 1.0))
                throw std::runtime_error("getnamecallmethod: could not publish result");
            return std::to_string(length);
        } catch (...) {
            miscWriteNumber(handle, request, "status", 4.0);
            throw;
        }
    }

    if (operation == "loadstring") {
        if (!miscValidId(payload))
            throw std::runtime_error("loadstring: invalid request id");
        if (!m_injector || !m_injector->ready())
            throw std::runtime_error("loadstring: injector unavailable");
        const std::uintptr_t pending = pendingTable("loadstring_pending");
        const std::uintptr_t request = miscBridgeValue(handle, pending, payload, offsets::TagTable);
        if (!miscIsTable(handle, request))
            throw std::runtime_error("loadstring: pending entry not found");
        const std::uintptr_t thread = miscBridgeValue(handle, request, "thread", 9u);
        if (!miscValidPtr(thread) || miscRead<uint8_t>(handle, thread) != 9u)
            throw std::runtime_error("loadstring: invalid loader thread");
        const std::uintptr_t sourceObj = miscBridgeValue(handle, request, "source", offsets::TagString);
        std::string source;
        if (!miscReadLuaString(handle, sourceObj, source))
            throw std::runtime_error("loadstring: invalid source string");
        if (source.size() > 10u * 1024u * 1024u)
            return "0";
        std::string chunkName = "=loadstring";
        {
            const std::uintptr_t nameObj = miscBridgeValue(handle, request, "name", offsets::TagString);
            std::string name;
            if (miscReadLuaString(handle, nameObj, name) && !name.empty() && name.size() <= 256 &&
                name.find('\0') == std::string::npos)
                chunkName = name;
        }

        if (m_capsRemote == 0) {
            const std::uintptr_t caps = m_injector->alloc_remote(sizeof(uint64_t), PAGE_READWRITE);
            const uint64_t capsValue = offsets::MaxCapabilities;
            if (!caps || !m_injector->write_remote(caps, &capsValue, sizeof(capsValue)))
                throw std::runtime_error("loadstring: capabilities allocation failed");
            m_capsRemote = caps;
        }
        uint64_t capsCheck = 0;
        if (!m_injector->read_remote(m_capsRemote, &capsCheck, sizeof(capsCheck)) || capsCheck != offsets::MaxCapabilities)
            throw std::runtime_error("loadstring: capabilities unavailable");

        const std::string fullSource = "setfenv(0,getfenv(1));" + source;
        const std::string container = CompileForLuaVm(fullSource, true);
        if (container.empty()) {
            std::cerr << "[loadstring] compile failed (" << source.size() << " bytes)\n";
            return "0";
        }

        struct RemoteStringView { uintptr_t data; size_t size; };
        RemoteInjector& injector = *m_injector;
        const uintptr_t dataPtr = injector.alloc_remote(container.size(), PAGE_READWRITE);
        const uintptr_t viewPtr = injector.alloc_remote(sizeof(RemoteStringView), PAGE_READWRITE);
        const uintptr_t namePtr = injector.alloc_remote(chunkName.size() + 1, PAGE_READWRITE);
        auto cleanup = [&]() {
            injector.free_remote(dataPtr);
            injector.free_remote(viewPtr);
            injector.free_remote(namePtr);
        };
        if (!dataPtr || !viewPtr || !namePtr) {
            cleanup();
            throw std::runtime_error("loadstring: remote allocation failed");
        }
        const RemoteStringView view{ dataPtr, container.size() };
        if (!injector.write_remote(dataPtr, container.data(), container.size()) ||
            !injector.write_remote(namePtr, chunkName.c_str(), chunkName.size() + 1) ||
            !injector.write_remote(viewPtr, &view, sizeof(view))) {
            cleanup();
            throw std::runtime_error("loadstring: remote setup failed");
        }
        uint64_t loadResult = 0;
        const bool loadCalled = callRemote(injector, ModuleBase() + offsets::LuaVmLoad, thread, viewPtr, namePtr, 0, loadResult);
        cleanup();
        const int status = static_cast<int>(static_cast<uint32_t>(loadResult));
        if (!loadCalled || status != 0) {
            std::cerr << "[loadstring] luavm_load failed (called=" << loadCalled << " status=" << status
                      << " bytes=" << source.size() << ")\n";
            return "0";
        }
        
        
        
        
        const std::uintptr_t loadedTop = miscRead<std::uintptr_t>(handle, thread + offsets::LuaTop);
        if (!miscValidPtr(loadedTop) || loadedTop < g_tvalueSize)
            return "0";
        const std::uintptr_t slot = loadedTop - g_tvalueSize;
        const std::uintptr_t closure = miscRead<std::uintptr_t>(handle, slot + g_tvalueValueOff);
        const uint32_t slotTag = miscRead<uint32_t>(handle, slot + g_tvalueValueOff + g_tvalueTagOff);
        const bool closureOk = slotTag == offsets::TValueFunctionTag && miscValidPtr(closure) &&
            miscRead<uint8_t>(handle, closure + offsets::ClosureIsC) == 0;
        uint32_t fnTag = 0;
        const std::uintptr_t fnNode = miscBridgeNode(handle, request, "fn", &fnTag);
        if (!closureOk || !fnNode) {
            std::cerr << "[loadstring] loaded closure invalid (tag=" << slotTag << ")\n";
            return "0";
        }
        const std::uintptr_t proto = miscRead<std::uintptr_t>(handle, closure + offsets::ClosureProto);
        if (!miscSetProtoCaps(handle, m_capsRemote, proto)) {
            std::cerr << "[loadstring] set_proto_caps failed\n";
            return "0";
        }
        if (!write_memory<std::uintptr_t>(fnNode + g_tvalueValueOff, closure, handle) ||
            !write_memory<uint32_t>(fnNode + g_tvalueValueOff + g_tvalueTagOff, offsets::TValueFunctionTag, handle)) {
            std::cerr << "[loadstring] closure delivery failed\n";
            return "0";
        }
        std::cerr << "[loadstring] loaded '" << chunkName << "' (" << source.size() << " bytes)\n";
        return "1";
    }

    if (operation == "getscriptbytecode") {
        const size_t separator = payload.find('\n');
        if (separator != 36)
            throw std::runtime_error("getscriptbytecode: invalid request id");
        const std::string id = payload.substr(0, separator);
        if (!miscValidId(id))
            throw std::runtime_error("getscriptbytecode: invalid request id");
        const std::string className = payload.substr(separator + 1);
        if (className != "LocalScript" && className != "ModuleScript" && className != "Script" &&
            className != "CoreScript")
            throw std::runtime_error("getscriptbytecode: unsupported script class");
        const std::uintptr_t pending = pendingTable("bytecode_pending");
        const std::uintptr_t userdata = miscBridgeValue(handle, pending, id, offsets::TagUserdata);
        if (!miscValidPtr(userdata) || miscRead<uint8_t>(handle, userdata) != offsets::TagUserdata)
            throw std::runtime_error("getscriptbytecode: invalid script userdata");
        const std::uintptr_t instance = miscRead<std::uintptr_t>(handle, userdata + 0x10);
        if (!miscValidPtr(instance))
            throw std::runtime_error("getscriptbytecode: invalid script Instance");
        std::string bytecode;
        if (!miscReadScriptBytecode(handle, instance, className, bytecode))
            return "";
        return bytecode;
    }

    throw std::runtime_error("misc: unknown operation '" + operation + "'");
}






void RBXClient::RunAsyncMailboxWatcher()
{
    static const char* const pendingNames[] = { "thread_script_pending", "namecall_pending" };

    while (isProcessAlive()) {
        const std::uintptr_t state = LuaState();
        if (handle == nullptr || state == 0) {
            Sleep(10);
            continue;
        }

        const std::uintptr_t gt = miscRead<std::uintptr_t>(handle, state + offsets::LuaGt);
        if (!miscIsTable(handle, gt)) {
            Sleep(5);
            continue;
        }
        const std::uintptr_t root = miscBridgeValueWithFallback(handle, gt, "__xeno_misc", offsets::TagTable);
        if (!root) {
            Sleep(2);
            continue;
        }

        bool didWork = false;
        for (const char* name : pendingNames) {
            const std::uintptr_t pending = miscBridgeValue(handle, root, name, offsets::TagTable);
            if (!pending)
                continue;
            const bool isThreadScript = std::strcmp(name, "thread_script_pending") == 0;
            miscForEachTableValue(handle, pending, [&](std::uintptr_t request) {
                double status = 0.0;
                double queued = 0.0;
                if (!miscReadNumber(handle, request, "status", &status) || status != 0.0)
                    return;
                if (!miscReadNumber(handle, request, "queued", &queued) || queued != 1.0)
                    return;
                if (!miscWriteNumber(handle, request, "status", 3.0))
                    return;
                didWork = true;
                try {
                    if (isThreadScript) {
                        const bool found = miscPublishThreadScript(handle, state, ModuleBase(), request, true, nullptr, 0);
                        if (!miscWriteNumber(handle, request, "count", found ? 1.0 : 0.0) ||
                            !miscWriteNumber(handle, request, "status", 1.0))
                            throw std::runtime_error("mailbox: could not publish script result");
                    } else {
                        int32_t length = 0;
                        miscPublishNamecallMethod(handle, request, length);
                        if (!miscWriteNumber(handle, request, "count", static_cast<double>(length)) ||
                            !miscWriteNumber(handle, request, "status", 1.0))
                            throw std::runtime_error("mailbox: could not publish namecall result");
                    }
                } catch (...) {
                    miscWriteNumber(handle, request, "status", 4.0);
                }
            });
        }

        if (!didWork)
            Sleep(1);
    }
}

static BOOL CALLBACK EnumWindowsProcMy(HWND hwnd, LPARAM lParam)
{
    DWORD lpdwProcessId;
    GetWindowThreadProcessId(hwnd, &lpdwProcessId);

    std::pair<DWORD, HWND*>* params = reinterpret_cast<std::pair<DWORD, HWND*>*>(lParam);
    DWORD targetProcessId = params->first;
    HWND* resultHWND = params->second;

    if (lpdwProcessId == targetProcessId)
    {
        *resultHWND = hwnd;
        return FALSE;
    }

    return TRUE;
}

HWND GetHWNDFromPID(DWORD process_id) {
    HWND hwnd = nullptr;
    std::pair<DWORD, HWND*> params(process_id, &hwnd);

    EnumWindows(EnumWindowsProcMy, reinterpret_cast<LPARAM>(&params));

    return hwnd;
}

template<typename T>
T read_memory(std::uintptr_t address, HANDLE handle)
{
    T value = 0;
    MEMORY_BASIC_INFORMATION bi;

    VirtualQueryEx(handle, reinterpret_cast<LPCVOID>(address), &bi, sizeof(bi));

    NtReadVirtualMemory(handle, reinterpret_cast<LPCVOID>(address), &value, sizeof(value), nullptr);

    PVOID baddr = bi.AllocationBase;
    SIZE_T size = bi.RegionSize;
    NtUnlockVirtualMemory(handle, &baddr, &size, 1);

    return value;
}

template <typename T>
bool write_memory(std::uintptr_t address, const T& value, HANDLE handle)
{
    SIZE_T bytesWritten = 0;
    SetLastError(0);

    // Fast path: write directly. Some Roblox images are MEM_MAPPED with
    // PAGE_READWRITE already; VirtualProtectEx on those fails with error 87.
    const NTSTATUS directStatus = NtWriteVirtualMemory(handle, reinterpret_cast<PVOID>(address), (PVOID)&value, sizeof(value), &bytesWritten);
    if (directStatus == 0 && bytesWritten == sizeof(value))
        return true;

    DWORD oldProtection = 0;
    if (!VirtualProtectEx(handle, reinterpret_cast<LPVOID>(address), sizeof(value), PAGE_READWRITE, &oldProtection))
        return false;

    bytesWritten = 0;
    SetLastError(0);
    const NTSTATUS status = NtWriteVirtualMemory(handle, reinterpret_cast<PVOID>(address), (PVOID)&value, sizeof(value), &bytesWritten);
    if (status != 0 || bytesWritten != sizeof(value)) {
        VirtualProtectEx(handle, reinterpret_cast<LPVOID>(address), sizeof(value), oldProtection, nullptr);
        return false;
    }

    DWORD d;
    if (!VirtualProtectEx(handle, reinterpret_cast<LPVOID>(address), sizeof(value), oldProtection, &d))
        return false;

    return true;
}
