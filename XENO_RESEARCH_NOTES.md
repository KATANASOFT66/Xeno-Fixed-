# Xeno-Fixed Research Notes (2026-12-26)

Target: Roblox `0.751.0.7511605` (x64), project `Xeno-Fixed-master\Xeno`.
Luau sources copied from `D:\Xeno-fixed\luau-master`. -- to make luau faster some edits i did

## Working / Deployed

### Roblox offsets (`Xeno/include/worker.hpp`)
- ClientVersion = `0.751.0.7511605`
- TaskScheduler `0x939D9D8`, GetLuaStateForInstance `0x2019230`, LuaVmLoad `0x200D800`
- TaskDefer `0x21AC4F0`, PushInstance `0x1FFDBF0`
- FireMouseClick `0x4730E40`, FireRightMouseClick `0x4730FE0`
- FireMouseHoverEnter `0x47323B0`, FireMouseHoverLeave `0x4732550`
- ClientApplyDmTrackingCapabilities `0x86AEB10`, RequireBypass `0xB58`
- ClassDescriptorGetProperty `0x1DEB430`, ClassDescriptorGetPropertyData `0x1DEE5D0`
- PropertyDescriptorName `0x8`, PropertyDescriptorBitFlags `0xB4`
- ReflectionVariantFromLua `0x1F67710`, ReflectionVariantToLua `0x1F6A920`
- ReflectionSharedStringFromString `0x4FB3B80`, ReflectionCastArgs `0x1F67800`
- ReflectionVariantDestroy `0x7F4740`

### `write_memory` fix
- Fast path calls `NtWriteVirtualMemory` directly first.
- Only falls back to `VirtualProtectEx` if direct write fails.
- Fixes `ERROR_INVALID_PARAMETER (87)` on `MEM_MAPPED` pages already `PAGE_READWRITE`.
- Verified live; keep this behavior.

### Scriptable flag (`isscriptable` / `setscriptable`)
- `PropertyDescriptorBitFlags` at `descriptor + 0xB4`; mask `0x10` = scriptable.
- Live-verified: `Health_XML` flags `0xe -> 0x1e` and back; descriptor reads/writes work.
- `AeroMeshData` already has `0x1e`.
- `isscriptable` / `setscriptable` work for `isPlayerScript`, `formFactorRaw`, etc.
- Property descriptor lookup (`miscDetectPropertyLayout` / `miscFindPropertyDescriptor`):
  - Class descriptor property list at `classDescriptor + 0x40`, count at `+0x48`.
  - Entries are 16-byte stride: `entry+0x00 = descriptor ptr`, `entry+0x08 = inline StringObject name bytes`.
  - Detector tries strides 8/16/24/32; stride `0x10` live-confirmed.
  - Live class counts: `Part` 110, `BindableFunction` 23, `UnionOperation` 137, `Instance` 23.
  - Class descriptor traversal uses self-pointer at `classDescriptor + 0x60`.

### `gethiddenproperty` / `sethiddenproperty`
- Implemented in `Xeno/include/client.lua` via misc `scriptable` op + Lua indexing.
- Working for numeric hidden properties:
  - `Health_XML` reads/writes (`Health` 99/50).
  - `size_xml` on `Fire`: `sethiddenproperty(fire,"size_xml",1)` then `gethiddenproperty` and `fire.Size` return 1.
- `gethiddenproperty(part,"size_xml")` returns nil on wrong class (expected).

### SharedString hidden properties (NOT YET READABLE)
- `Tags` and `AeroMeshData` are `SharedString`-typed properties, not BinaryString.
- Even with scriptable flag set, normal Lua indexing fails: `Unable to get property Tags, type SharedString`.
- `UGCValidationService:GetPropertyValue` works for numeric hidden props but returns nil for SharedString props.
- Live observed:
  - `Tags` descriptor flags `0xe`; `setscriptable(p,"Tags",true)` sets `0x1e`.
  - `Tags` and `AeroMeshData` share type info pointer (both SharedString, Type_SharedString = `0x3F` in older header).
  - Descriptor vftable+0x80 called via `callRemote(*injector, getVariant, descriptor, instance, variantBuf, 0, callResult)` returns a property variant in 0x40-byte remote buffer.
  - Variant +0x00 = type info ptr, +0x08 = type/vftable ptr, +0x10 = pointer to SharedString value object.
  - For `Tags`, value object +0x18 = pointer to raw chars (`Nigerian prince 0/0`), +0x28 = `0x13` (19 = string length), +0x30 = `0x1f`.
  - Next step: read `SharedString` through this getter variant and deliver string via misc bridge (or `ReflectionSharedStringFromString` / TString conversion). Debug probe was removed for deployment; re-add only in a debug build.
  - `gethiddenproperty(tagged,"Tags")` currently returns nil; target `"Nigerian prince 0/0"`.
  - `gethiddenproperty(seeba,"AeroMeshData")` target `# == 11928` and base64 matches `EXPECTED_AERO_MESH_DATA` in kawaii-sUNC test.

### `getcallbackvalue` (GIVEN UP / UNFINISHED)
- Current implementation: `misc` op `getcallbackvalue` tries `miscFindCallbackClosure` + `miscReplaceField`; invalid args / non-callback tests pass.
- `BindableFunction.OnInvoke` / `RemoteFunction.OnClientInvoke` are callback/event members, not plain property descriptors.
- `miscFindCallbackClosure` returns 0 for live `BindableFunction.OnInvoke`.
- Findings for future continuation:
  - BindableFunction class descriptor: events at `+0x88` count 1 (`OnInvoke`, flags 0), methods at `+0x118` (`Invoke`), properties count 23.
  - RemoteFunction class descriptor: events `+0x160` (`OnClientInvoke`), methods `+0x118` (`InvokeClient`).
  - Live BindableFunction instance fields near `+0x68`, `+0x98`, `+0x100`, `+0x148` differed between empty and set callbacks (dump was GC-unstable; re-dump with fixture held alive via `task.wait`).
  - RemoteFunction setting `OnClientInvoke` produced diffs around instance `+0x180..+0x1a8`.
  - Callback struct reference offsets: `PropertiesCallbackThreadOffset = 0x28`, `InstanceFieldOffset = 0x88`, `Closure_BodyPtr = 0x18`, `WeakObjRef_RefId = 0x34`, `LuaStateGlobalOffset = 0x20`.
- We decided to leave this for another day; do not block deployment on it.

## Debug code cleanup (2026-12-26)
- Removed all temporary research debug code:
  - `miscDebugEnabled`, `miscDebugLog`, `miscHexWords`
  - `[layout]`, `[find]`, `[find-miss]`, `[scriptable]`, `[scriptable-result]`, `[getvariant]`, `[write_memory]` logging
  - `scriptable` getter vftable probe
  - `XENO_MISC_DEBUG` env checks and log writes
- Removed debug logging only; kept functional fixes (scriptable op, hidden property support, write_memory fast path, getcallbackvalue code).

## Build / deploy
- Build:
  `MSBuild.exe D:\Xeno-fixed\Xeno-Fixed-master\Xeno\Xeno.vcxproj /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo`
- Clean build output: `Xeno\build\Release\net8.0-windows\Xeno.dll` (last local build 1,882,624 bytes, SHA256 `DE3368364621976B5B0472D8630F5FF432649C3C748A66F303DB590D5FD4CBD4`).
- Deploy source/config to `https://github.com/KATANASOFT66/Xeno-Fixed-` (branch `main`) via:
  `node D:\Xeno-fixed\Xeno-Fixed-master\deployer.js --token=<token>`
- Build output/binaries/logs are ignored by `deployer.js`.
- Harness for future live testing: `...\Temp\opencode\XenoHarness\out\XenoHarness.exe <Xeno.dll> <pid|0> <commands-file>`.
- Fixtures from earlier harness runs are stale/GC'd; create fresh ones and keep alive with a long `task.wait` before dumping.
