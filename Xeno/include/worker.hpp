#pragma once

#include <Windows.h>
#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <unordered_set>
#include <TlHelp32.h>

#include <iostream>
#include <filesystem>
#include <memory>

#include "Luau/Compiler.h"
#include "Luau/BytecodeBuilder.h"
#include "Luau/BytecodeUtils.h"

#include "utils/ntdll.h"
#include "injector.hpp"









namespace offsets {
    inline constexpr const char* ClientVersion = "0.751.0.7511605";

    
    constexpr std::uint64_t This = 0x8;
    constexpr std::uint64_t Name = 0x68;
    constexpr std::uint64_t Children = 0x70;
    constexpr std::uint64_t ChildrenEnd = 0x8;
    constexpr std::uint64_t ChildrenStride = 0x10;
    constexpr std::uint64_t Parent = 0x60;

    constexpr std::uint64_t ClassDescriptor = 0x18;
    constexpr std::uint64_t ClassName = 0x8;

    
    
    
    
    
    
    
    constexpr std::uint64_t ModuleScriptEmbedded = 0x120;
    constexpr std::uint64_t LocalScriptEmbedded = 0x178;
    constexpr std::uint64_t IsCoreScript = 0x130;
    constexpr std::uint64_t ModuleFlags = IsCoreScript - 0x4;

    constexpr std::uint64_t Bytecode = 0x18;
    constexpr std::uint64_t BytecodeSize = 0x28;
    constexpr std::uint64_t BytecodeCapacity = 0x30;

    
    constexpr std::uint64_t RequireBypass = 0xB58;
    constexpr std::uint64_t TaskScheduler = 0x939D9D8;
    constexpr std::uint64_t JobsStart = 0xc8;
    constexpr std::uint64_t JobsEnd = 0xd0;
    constexpr std::uint64_t JobName = 0x18;
    constexpr std::uint64_t JobTypeName = 0xf8;
    constexpr std::uint64_t JobScriptContext = 0x1c0;
    constexpr std::uint64_t InstanceFacet = 0x1f0;

    
    constexpr std::uint64_t FakeDatamodelPointer = 0x940D340;
    constexpr std::uint64_t FakeDatamodelPointerLegacy = 0x940D350;
    constexpr std::uint64_t FakeToRealDatamodel = 0x1f0;
    constexpr std::uint64_t FakeToRealDatamodelEclipse = 0x1f8;

    
    constexpr std::uint64_t GetLuaStateForInstance = 0x2019230;
    constexpr std::uint64_t LuaVmLoad = 0x200D800;
    constexpr std::uint64_t TaskDefer = 0x21AC4F0;
    constexpr std::uint64_t LuaTop = 0x18;    
    constexpr std::uint64_t LuaStackLast = 0x28;
    constexpr std::uint64_t LuaBase = 0x30;
    constexpr std::uint64_t LuaStack = 0x38;
    constexpr std::uint64_t LuaCi = 0x40;
    constexpr std::uint64_t LuaSizeCi = 0x4C;
    constexpr std::uint64_t LuaGt = 0x70;     
    constexpr std::uint64_t LuaEndCi = 0x78;
    constexpr std::uint64_t LuaBaseCi = 0x80;
    constexpr std::uint64_t LuaUserdata = 0x10;
    
    constexpr std::uint64_t CallInfoBase = 0x0;
    constexpr std::uint64_t CallInfoFunc = 0x8;
    constexpr std::uint64_t CallInfoTop = 0x10;
    constexpr std::uint64_t CallInfoProto = 0x18;
    constexpr std::uint64_t CallInfoSize = 0x30;
    
    
    constexpr std::uint64_t ExtraIdentity = 0x58;
    constexpr std::uint64_t ExtraCapabilities = 0x80;
    
    constexpr std::uint64_t ClientApplyDmTrackingCapabilities = 0x86AEB10;
    constexpr std::uint64_t ClientScriptTimeoutValueMsec = 0x870DB28;
    constexpr std::uint64_t ClientScriptTimeoutValueMsecLegacy = 0x870DB38;

    
    constexpr std::uint64_t ClassDescriptorGetProperty = 0x1DEB430;
    constexpr std::uint64_t ClassDescriptorGetPropertyData = 0x1DEE5D0;
    constexpr std::uint64_t ClassDescriptorGetPropertyDataHash = 0x34F6EE0;
    constexpr std::uint64_t PropertyDescriptorName = 0x8;
    constexpr std::uint64_t PropertyDescriptorReadCapabilities = 0x38;
    constexpr std::uint64_t PropertyDescriptorBitFlags = 0xB4;
    constexpr std::uint64_t PropertiesCallbackThreadOffset = 0x28;
    constexpr std::uint64_t PropertiesFunctionRefIdOffset = 0x34;
    constexpr std::uint64_t PropertiesLuaStateGlobalOffset = 0x20;
    constexpr std::uint64_t ReflectionVariantFromLua = 0x1F67710;
    constexpr std::uint64_t ReflectionVariantToLua = 0x1F6A920;
    constexpr std::uint64_t ReflectionVariantDestroy = 0x7F4740;
    constexpr std::uint64_t ReflectionSharedStringFromString = 0x4FB3B80;
    constexpr std::uint64_t ReflectionCastArgs = 0x1F67800;
    constexpr std::uint64_t PropertyValueOperatorDelete = 0x4F938F0;
    constexpr std::uint64_t PropertyValueAssetContentMapDtor = 0xCB6060;
    constexpr std::uint64_t ProtoNested = 0x18;   
    constexpr std::uint64_t ProtoSizeP = 0xB4;    
    constexpr std::uint64_t ProtoUserdata = 0x70; 
    constexpr std::uint64_t ClosureProto = 0x18;  
    constexpr std::uint64_t ClosureDebugName = 0x18; 
    constexpr std::uint64_t ClosureCont = 0x20;      
    constexpr std::uint64_t ClosureFunction = 0x28;  
    constexpr std::uint64_t ClosureCUpvalues = 0x30; 
    constexpr std::uint32_t TValueFunctionTag = 7;
    constexpr std::uint64_t MaxCapabilities = 0x3FFFFFFFFFFFFFFFull;

    
    
    constexpr std::uint64_t LuaGlobal = 0x20;        
    constexpr std::uint64_t TableLsizenode = 0x4;    
    constexpr std::uint64_t TableMetatable = 0x10;   
    constexpr std::uint64_t TableTmcache = 0x7;      
    constexpr std::uint64_t TableNodes = 0x20;       
    constexpr std::uint64_t TStringLen = 0x14;       
    constexpr std::uint64_t TStringData = 0x18;      
    constexpr std::uint64_t ClosureIsC = 0x5;        
    constexpr std::uint64_t ClosureNupvalues = 0x6;  
    constexpr std::uint64_t ClosureStackSize = 0x3;
    constexpr std::uint64_t ClosurePreload = 0x4;
    constexpr std::uint64_t ClosureEnv = 0x10;
    constexpr std::uint64_t ClosureUpvalues = 0x20;  
    constexpr std::uint64_t ProtoNups = 0x5;         
    constexpr std::uint64_t ProtoMaxStackSize = 0x4;
    constexpr std::uint64_t ProtoDebugName = 0x40;
    constexpr std::uint64_t ProtoLineDefined = 0xA0;
    constexpr std::uint64_t ProtoK = 0x48;
    constexpr std::uint64_t ProtoCode = 0x50;
    constexpr std::uint64_t ProtoSizeCode = 0xB0;
    constexpr std::uint64_t ProtoSizeK = 0xA4;
    constexpr std::uint64_t ProtoSizeUpvalues = 0xB8;
    constexpr std::uint64_t ProtoUpvalues = 0x88;
    constexpr std::uint64_t UdataTag = 0x3;          
    constexpr std::uint64_t UdataMetatableField = 0x8; 
    constexpr std::uint64_t GlobalMetatables = 0x338;  
    constexpr std::uint64_t GlobalUdatadirect = 0x930; 
    constexpr std::uint64_t UdataDirectStride = 0x48;  
    constexpr std::uint64_t UdataDirectNamecallTm = 0x20;
    constexpr std::uint64_t UdataDirectNamecall = 0x40;
    constexpr std::uint32_t UdataDirectSlots = 130;
    constexpr std::uint64_t GlobalUdatamt = 0x4848;    
    constexpr std::uint32_t TagTable = 6;
    constexpr std::uint32_t TagString = 5;
    constexpr std::uint32_t TagUserdata = 8;
    constexpr std::uint32_t TagObject = 12;
    constexpr std::uint32_t TagNil = 0;
    constexpr std::uint32_t TagBoolean = 1;
    constexpr std::uint32_t TagLightuserdata = 2;
    constexpr std::uint32_t TagNumber = 3;
    constexpr std::uint32_t TagVector = 4;
    constexpr std::uint32_t TagThread = 9;
    constexpr std::uint32_t TagBuffer = 10;
    constexpr std::uint32_t TagCount = 13;
    constexpr std::uint32_t TagProto = 14;
    
    constexpr std::uint64_t GCthreshold = 0x0;
    constexpr std::uint64_t GCdisabled = 0x10;
    constexpr std::uint64_t GCurrentWhite = 0x12;
    constexpr std::uint64_t GAllGcPages = 0x1B8;
    constexpr std::uint64_t GAllGcPagesCage = 0x4B0;
    constexpr std::uint64_t GTaggedPagesets = 0x2dc0;
    constexpr size_t GcSizeClasses = 40;
    constexpr size_t TaggedPagesetCount = 8;
    constexpr size_t TaggedPagesetStride = (GcSizeClasses + 2) * sizeof(std::uintptr_t);
    constexpr size_t TaggedPagesetAllPages = GcSizeClasses * sizeof(std::uintptr_t);
    constexpr size_t PageData = 0x40;
    constexpr std::uint64_t TableSizeArray = 0x8;    
    constexpr std::uint64_t TableArray = 0x28;       
    constexpr std::uint64_t GlobalRegistry = 0x620;  
    constexpr std::uint64_t GlobalMainThread = 0x1E8; 
    constexpr std::uint64_t PushInstance = 0x1FFDBF0;
    
    
    constexpr std::uint64_t LuaNamecall = 0x68;    
    constexpr std::uint64_t ExtraScript = 0x90;    
    constexpr std::uint64_t ExtraScriptRef = 0x98; 
    constexpr std::uint64_t RefUses = 0x8;         
    constexpr std::uint32_t TValueNumberTag = 3;   
    
    constexpr std::uint64_t ConnectionNext = 0x10;
    constexpr std::uint64_t ConnectionEnabled = 0x20;
    constexpr std::uint64_t ConnectionSlotWrapper = 0x30;
    constexpr std::uint64_t ConnectionSlotWrapperSelf = 0x38;
    constexpr std::uint64_t SlotThread = 0x28;
    constexpr std::uint64_t SlotFunctionId = 0x34;
    constexpr std::uint64_t SlotWeakObjectRef = 0x68;
    constexpr std::uint64_t FireMouseClick = 0x4730E40;
    constexpr std::uint64_t FireRightMouseClick = 0x4730FE0;
    constexpr std::uint64_t FireMouseHoverEnter = 0x47323B0;
    constexpr std::uint64_t FireMouseHoverLeave = 0x4732550;

    
    
    constexpr std::uint64_t LocalPlayer = 0x118;
    constexpr std::uint64_t ObjectValue = 0xD8;
}

const std::string_view Xeno_Version = "1.0.8";

template<typename T>
T read_memory(std::uintptr_t address, HANDLE handle);

template <typename T>
bool write_memory(std::uintptr_t address, const T& value, HANDLE handle);

extern std::mutex clientsMtx;

namespace functions { 
    std::vector<std::uintptr_t> GetChildrenAddresses(std::uintptr_t address, HANDLE handle);
    std::string ReadRobloxString(std::uintptr_t address, HANDLE handle);
}















class Instance {
private:
    const std::uintptr_t _Self;
    HANDLE handle;
public:
    Instance(std::uintptr_t address, HANDLE handle) :
        handle(handle),
        _Self(address)
    {
    }

    
    std::vector<std::uintptr_t> GetChildrenAddresses() const {
        return functions::GetChildrenAddresses(_Self, handle);
    }

    std::vector<std::unique_ptr<Instance>> GetChildren() const {
        std::vector<std::uintptr_t> childAddresses = GetChildrenAddresses();
        std::vector<std::unique_ptr<Instance>> children;
        for (std::uintptr_t address : childAddresses) {
            children.push_back(std::make_unique<Instance>(address, handle));
        }
        return children;
    }

    std::uintptr_t FindFirstChildAddress(const std::string_view name) const {
        std::vector<std::uintptr_t> childAddresses = GetChildrenAddresses();
        for (std::uintptr_t address : childAddresses) {
            if (functions::ReadRobloxString(read_memory<std::uintptr_t>(address + offsets::Name, handle), handle) == name)
                return address;
        }
        return 0;
    }

    std::unique_ptr<Instance> FindFirstChild(const std::string_view name) const {
        std::uintptr_t childAddress = FindFirstChildAddress(name);
        if (childAddress != 0)
            return std::make_unique<Instance>(childAddress, handle);
        return nullptr;
    }

    std::uintptr_t WaitForChildAddress(const std::string_view name, int timeout = 9e9) const {
        std::uintptr_t existing = FindFirstChildAddress(name);
        if (existing != 0)
            return existing;

        std::chrono::steady_clock::time_point start_time = std::chrono::high_resolution_clock::now();
        auto timeout_duration = std::chrono::seconds(timeout);

        while (std::chrono::high_resolution_clock::now() - start_time <= timeout_duration) {
            if (FindFirstChildAddress(name))
                return FindFirstChildAddress(name);
            Sleep(100);
        }
        return 0;
    }

    std::unique_ptr<Instance> WaitForChild(const std::string_view name, int timeout = 9e9) const {
        std::uintptr_t childAddress = WaitForChildAddress(name, timeout);
        if (childAddress != 0)
            return std::make_unique<Instance>(childAddress, handle);
        return nullptr;
    }

    std::uintptr_t FindFirstChildOfClassAddress(const std::string_view className) const {
        std::vector<std::uintptr_t> childAddresses = GetChildrenAddresses();
        for (std::uintptr_t address : childAddresses) {
            if (functions::ReadRobloxString(read_memory<std::uintptr_t>(read_memory<std::uintptr_t>(address + offsets::ClassDescriptor, handle) + offsets::ClassName, handle), handle) == className)
                return address;
        }
        return 0;
    }

    std::unique_ptr<Instance> FindFirstChildOfClass(const std::string_view className) const {
        std::uintptr_t childAddress = FindFirstChildOfClassAddress(className);
        if (childAddress != 0)
            return std::make_unique<Instance>(childAddress, handle);
        return nullptr;
    }

    
    bool SetBytecode(const std::string& compressedBytecode, bool revertBytecode = false, DWORD revertDelayMs = 850) const {
        if (ClassName() != "LocalScript" && ClassName() != "ModuleScript")
            return false;

        std::uintptr_t embeddedSourceOffset = (ClassName() == "LocalScript") ? offsets::LocalScriptEmbedded : offsets::ModuleScriptEmbedded;
        std::uintptr_t embeddedPtr = read_memory<std::uintptr_t>(_Self + embeddedSourceOffset, handle);
        if (embeddedPtr == 0) {
            std::cerr << "[SetBytecode] bytecode holder is null (offset 0x" << std::hex << embeddedSourceOffset << std::dec << ")\n";
            return false;
        }

        if (revertBytecode) {
            std::uintptr_t originalBytecodePtr = read_memory<std::uintptr_t>(embeddedPtr + offsets::Bytecode, handle);
            std::uint64_t originalSize = read_memory<std::uint64_t>(embeddedPtr + offsets::BytecodeSize, handle);
            std::uint64_t originalCapacity = read_memory<std::uint64_t>(embeddedPtr + offsets::BytecodeCapacity, handle);

            std::thread([embeddedPtr, originalBytecodePtr, originalSize, originalCapacity, revertDelayMs, handle = this->handle]() {
                Sleep(revertDelayMs);
                write_memory<std::uintptr_t>(embeddedPtr + offsets::Bytecode, originalBytecodePtr, handle);
                write_memory<std::uint64_t>(embeddedPtr + offsets::BytecodeSize, originalSize, handle);
                write_memory<std::uint64_t>(embeddedPtr + offsets::BytecodeCapacity, originalCapacity, handle);
                }).detach();
        }

        LPVOID allocatedAddress = VirtualAllocEx(handle, nullptr, compressedBytecode.size(), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (allocatedAddress == 0)
            return false;

        DWORD oldProtection;
        DWORD d;

        VirtualProtectEx(handle, allocatedAddress, compressedBytecode.size(), PAGE_READWRITE, &oldProtection);
        NtWriteVirtualMemory(handle, allocatedAddress, (PVOID)compressedBytecode.data(), compressedBytecode.size(), nullptr);

        
        
        
        return VirtualProtectEx(handle, allocatedAddress, compressedBytecode.size(), oldProtection, &d)
            && write_memory<std::uintptr_t>(embeddedPtr + offsets::Bytecode, reinterpret_cast<std::uintptr_t>(allocatedAddress), handle)
            && write_memory<std::uint64_t>(embeddedPtr + offsets::BytecodeCapacity, compressedBytecode.size(), handle)
            && write_memory<std::uint64_t>(embeddedPtr + offsets::BytecodeSize, compressedBytecode.size(), handle);
    }

    std::string GetBytecode() const;

    void UnlockModule() const {
        if (ClassName() == "ModuleScript") {
            write_memory<std::uintptr_t>(Self() + offsets::ModuleFlags, 0x100000000, handle);
            write_memory<std::uintptr_t>(Self() + offsets::IsCoreScript, 0x1, handle);
        }
    }

    std::vector<std::string> GetProperties() const {
        std::vector<std::string> Properties;
        {
            std::uintptr_t ClassDescriptor = read_memory<std::uintptr_t>(_Self + offsets::ClassDescriptor, handle);

            std::uintptr_t PropertiesStart = read_memory<std::uintptr_t>(ClassDescriptor + 0x28, handle);
            std::uintptr_t PropertiesEnd = read_memory<std::uintptr_t>(ClassDescriptor + 0x30, handle);

            for (std::uintptr_t PropertyAddress = PropertiesStart; PropertyAddress < PropertiesEnd; PropertyAddress += 0x8) {
                std::uintptr_t PropertyPtr = read_memory<std::uintptr_t>(PropertyAddress, handle);
                if (PropertyPtr != 0)
                    Properties.push_back(functions::ReadRobloxString(read_memory<std::uintptr_t>(PropertyPtr + 0x8, handle), handle));
            }
        }
        return Properties;
    }

    
    inline std::uintptr_t Self() const {
        return _Self;
    }

    inline std::string Name() const {
        return functions::ReadRobloxString(read_memory<std::uintptr_t>(_Self + offsets::Name, handle), handle);
    }

    inline std::string ClassName() const {
        return functions::ReadRobloxString(read_memory<std::uintptr_t>(read_memory<std::uintptr_t>(_Self + offsets::ClassDescriptor, handle) + offsets::ClassName, handle), handle);
    }

    inline std::uintptr_t ParentAddress() const {
        return read_memory<std::uintptr_t>(_Self + offsets::Parent, handle);
    }

    inline std::unique_ptr<Instance> Parent() const {
        return std::make_unique<Instance>(ParentAddress(), handle);
    }
};

class RBXClient {
private:
    HANDLE handle;
    std::uintptr_t RenderView{};
    mutable std::uintptr_t m_moduleBase = 0;
    mutable std::uintptr_t m_dataModel = 0;
    mutable std::uintptr_t m_fakeDataModel = 0;
    mutable std::uint64_t m_fakeToRealField = 0;
    mutable std::uintptr_t m_fakeDataModelSlot = 0;
    mutable std::uintptr_t m_scriptContext = 0;
    mutable std::uintptr_t m_luaState = 0;
    mutable std::uintptr_t m_capsRemote = 0;
    mutable bool m_requireBypassPatchedFor = false;
    mutable std::unique_ptr<RemoteInjector> m_injector;
public:
    std::string Username = "N/A";
    std::string Version = "";
    std::string GUID;
    DWORD PID;

    std::string TeleportQueue;
    std::filesystem::path ClientDir;

    RBXClient(DWORD processID);

    inline bool isProcessAlive() const {
        DWORD exitCode;
        if (GetExitCodeProcess(handle, &exitCode)) {
            return exitCode == STILL_ACTIVE;
        }
        return false;
    }

    
    
    
    
    
    std::uintptr_t FetchDataModel() const;
    std::uintptr_t ModuleBase() const;
    bool DataModelMatches(std::uintptr_t dataModel) const;

    
    
    std::uintptr_t GetScriptContext() const;

    
    bool PatchRequireBypass() const;

    
    bool PatchDmTrackingCapabilities() const;
bool ExtendScriptTimeout() const;

    
    
    std::uintptr_t GetLuaStateForInstance() const;
    std::uintptr_t LuaState() const { return m_luaState; }

    
    
    
    bool BootstrapViaLuaVm(const std::string& clientScript) const;

    
    
    
    bool ExecuteViaLuaVm(const std::string& source, const std::string& chunkName, std::uintptr_t envTable = 0, bool resolveHttpGet = true) const;
    std::uintptr_t ResolveXenoEnv() const;

    
    
    
    std::string HandleMiscRequest(const std::string& operation, const std::string& payload) const;

    
    
    void RunAsyncMailboxWatcher();

    void execute(const std::string& source) const;
    bool loadstring(const std::string& source, const std::string& script_name, const std::string& chunk_name) const;

    void UnlockModule(const std::string_view objectval_name) const {
        std::uintptr_t scriptPtr = RBXClient::GetObjectValuePtr(objectval_name);
        if (scriptPtr == 0)
            return;

        return Instance(scriptPtr, handle).UnlockModule();
    }

    std::string GetBytecode(const std::string_view objectval_name) const {
        std::uintptr_t scriptPtr = RBXClient::GetObjectValuePtr(objectval_name);
        if (scriptPtr == 0)
            return "";

        return Instance(scriptPtr, handle).GetBytecode();
    }

    void SpoofInstance(const std::string_view objectval_name, std::uintptr_t new_address) const {
        std::uintptr_t instancePtr = RBXClient::GetObjectValuePtr(objectval_name);
        if (instancePtr == 0)
            return;

        write_memory<std::uintptr_t>(instancePtr + offsets::This, new_address, handle);
    }

    std::vector<std::string> GetProperties(const std::string_view objectval_name) const {
        std::uintptr_t instancePtr = RBXClient::GetObjectValuePtr(objectval_name);
        if (instancePtr == 0)
            return {};

        return Instance(instancePtr, handle).GetProperties();
    }

    std::uintptr_t GetObjectValuePtr(std::string_view objectval_name) const;
};

struct ClientInfo {
    const char* Version;
    const char* Username;
    int ProcessID;
};

class bytecode_encoder_t : public Luau::BytecodeEncoder {
    inline void encode(uint32_t* data, size_t count) override {
        for (auto i = 0u; i < count;) {
            auto& opcode = *reinterpret_cast<uint8_t*>(data + i);
            i += Luau::getOpLength(LuauOpcode(opcode));
            opcode *= 227;
        }
    }
};

std::vector<DWORD> GetProcessIDsByName(const std::wstring_view processName);
bool PatchDmTrackingCapabilitiesForProcess(DWORD processID);

std::string compilable(const std::string& source, bool returnBytecode = false);
std::string Compile(const std::string& source);
std::string compress(const std::string_view bytecode);
std::string decompress(const std::string_view compressed);



bool InitializeSigner();

HWND GetHWNDFromPID(DWORD process_id);
