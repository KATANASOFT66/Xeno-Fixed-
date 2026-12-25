

--!optimize 2

local XENO_UNIQUE = "%XENO_UNIQUE_ID%"

print("a")

local HttpService, UserInputService, InsertService = game:FindService("HttpService"), game:FindService("UserInputService"), game:FindService("InsertService")
local RunService, CoreGui, StarterGui = game:GetService("RunService"), game:FindService("CoreGui"), game:GetService("StarterGui")
local VirtualInputManager, RobloxReplicatedStorage = Instance.new("VirtualInputManager"), game:GetService("RobloxReplicatedStorage")

if RobloxReplicatedStorage:FindFirstChild("Xeno") then return end

local XenoContainer = Instance.new("Folder", RobloxReplicatedStorage)
XenoContainer.Name = "Xeno"
local objectPointerContainer, scriptsContainer = Instance.new("Folder", XenoContainer), Instance.new("Folder", XenoContainer)
objectPointerContainer.Name = "Instance Pointers"
scriptsContainer.Name = "Scripts"

local Xeno = {
	about = {
		_name = 'Xeno',
		_version = '%XENO_VERSION%',
		_publisher = ".rizve | https://rizve.us.to"
	}
}
table.freeze(Xeno.about)



pcall(rawset, getfenv(0), "Xeno", Xeno)




local gameEnv = getfenv(0)
local robloxGlobal = rawget(gameEnv, "_G") or gameEnv._G
local robloxShared = rawget(gameEnv, "shared") or gameEnv.shared
if type(robloxGlobal) ~= "table" then robloxGlobal = {} end
if type(robloxShared) ~= "table" then robloxShared = {} end
pcall(rawset, gameEnv, "_G", robloxGlobal)
pcall(rawset, gameEnv, "shared", robloxShared)



local nativeLikeClosures = setmetatable({}, { __mode = "k" })

do
	local realPrint = rawget(gameEnv, "print") or print
	local realWarn = rawget(gameEnv, "warn") or warn
	local function envPrint(...) return realPrint(...) end
	local function envWarn(...) return realWarn(...) end
	nativeLikeClosures[envPrint] = true
	nativeLikeClosures[envWarn] = true
	rawset(gameEnv, "print", envPrint)
	rawset(gameEnv, "warn", envWarn)
end
local sharedGlobals = {}
Xeno.__shared_globals = sharedGlobals


local __xrenv
local miscRequest
local cachedMethods = setmetatable({}, { __mode = "k" })
local ncMeta = setmetatable({}, { __mode = "k" })
local executorThreads = setmetatable({}, { __mode = "k" })
local executorClosures = setmetatable({}, { __mode = "k" })
local hook_names = setmetatable({}, { __mode = "k" })
local hook_original_env = setmetatable({}, { __mode = "k" })
local identityWorker = nil
local enqueueMiscRequest

local nc_pcall = pcall
local nc_pack = table.pack
local nc_unpack = table.unpack
local nc_error = error

local function nc_template()
	return function(...)
		return getfenv(1).__xeno_nc(...)
	end
end

local function nc_dispatch(record)
	return function(...)
		local results = nc_pack(nc_pcall(record.target, ...))
		if not results[1] then
			nc_error(results[2], 0)
		end
		return nc_unpack(results, 2, results.n)
	end
end

local rawGetfenv = getfenv
function Xeno.getfenv(target, ...)
	if type(target) == "function" and hook_original_env[target] ~= nil then
		return hook_original_env[target]
	end
	if type(target) == "number" and target >= 1 then
		return rawGetfenv(target + 1, ...)
	end
	return rawGetfenv(target, ...)
end







local function xenoHttpIndex(object, key)
	if typeof(object) == "Instance" and object == game then
		if key == "HttpGet" or key == "HttpGetAsync" then
			return function(self, url, ...)
				assert(self == game, "expected DataModel as self")
				return Xeno.HttpGet(url, ...)
			end
		elseif key == "HttpPost" or key == "HttpPostAsync" then
			return function(self, url, body, contentType)
				assert(self == game, "expected DataModel as self")
				return Xeno.HttpPost(url, body, contentType)
			end
		elseif key == "GetObjects" then
			return function(self, asset)
				assert(self == game, "expected DataModel as self")
				return Xeno.GetObjects(asset)
			end
		end
	end
	return object[key]
end
Xeno.__xeno_http_index = xenoHttpIndex
pcall(rawset, getfenv(0), "__xeno_http_index", xenoHttpIndex)

local coreModules, blacklistedModuleParents = {}, {
	"Common",
	"Settings",
	"PlayerList",
	"InGameMenu",
	"PublishAssetPrompt",
	"TopBar",
	"InspectAndBuy",
	"VoiceChat",
	"Chrome",
	"VR",
	"EmotesMenu",
	"FTUX"
}

local function collectCoreModules()
	for i = #coreModules, 1, -1 do
		table.remove(coreModules, i)
	end
	for _, descendant in CoreGui.RobloxGui.Modules:GetDescendants() do
		if descendant.ClassName == "ModuleScript" and
			(function()
				for i, parentName in next, blacklistedModuleParents do
					if descendant == CoreGui.RobloxGui.Modules[parentName] or descendant:IsDescendantOf(CoreGui.RobloxGui.Modules[parentName]) then
						return
					end
				end
				return true
			end)()
		then
			table.insert(coreModules, descendant)
		end
	end
	return #coreModules
end
collectCoreModules()

local libs = {
	{
		['name'] = "HashLib",
		['url'] = "https://raw.githubusercontent.com/ChimeraLle-Real/Fynex/refs/heads/main/hash"
	},
	{
		['name'] = "lz4",
		['url'] = "https://raw.githubusercontent.com/ChimeraLle-Real/Fynex/refs/heads/main/lz4"
	},
	{
		['name'] = "DrawingLib",
		['url'] = "https://raw.githubusercontent.com/ChimeraLle-Real/Fynex/refs/heads/main/drawinglib"
	}
}

if script and script.Name == "AvatarEditorPrompts" then
	StarterGui:SetCore("SendNotification", {
		Title = "[Xeno]",
		Text = "Used ingame method. When you leave the game it might crash!"
	})
end

local base64 = {}
local extract = bit32.extract

function base64.makeencoder( s62, s63, spad )
	local encoder = {}
	for b64code, char in pairs{[0]='A','B','C','D','E','F','G','H','I','J',
		'K','L','M','N','O','P','Q','R','S','T','U','V','W','X','Y',
		'Z','a','b','c','d','e','f','g','h','i','j','k','l','m','n',
		'o','p','q','r','s','t','u','v','w','x','y','z','0','1','2',
		'3','4','5','6','7','8','9',s62 or '+',s63 or'/',spad or'='} do
		encoder[b64code] = char:byte()
	end
	return encoder
end

function base64.makedecoder( s62, s63, spad )
	local decoder = {}
	for b64code, charcode in pairs( base64.makeencoder( s62, s63, spad )) do
		decoder[charcode] = b64code
	end
	return decoder
end

local DEFAULT_ENCODER = base64.makeencoder()
local DEFAULT_DECODER = base64.makedecoder()

local char, concat = string.char, table.concat

function base64.encode( str, encoder, usecaching )
	encoder = encoder or DEFAULT_ENCODER
	local t, k, n = {}, 1, #str
	local lastn = n % 3
	local cache = {}
	for i = 1, n-lastn, 3 do
		local a, b, c = str:byte( i, i+2 )
		local v = a*0x10000 + b*0x100 + c
		local s
		if usecaching then
			s = cache[v]
			if not s then
				s = char(encoder[extract(v,18,6)], encoder[extract(v,12,6)], encoder[extract(v,6,6)], encoder[extract(v,0,6)])
				cache[v] = s
			end
		else
			s = char(encoder[extract(v,18,6)], encoder[extract(v,12,6)], encoder[extract(v,6,6)], encoder[extract(v,0,6)])
		end
		t[k] = s
		k = k + 1
	end
	if lastn == 2 then
		local a, b = str:byte( n-1, n )
		local v = a*0x10000 + b*0x100
		t[k] = char(encoder[extract(v,18,6)], encoder[extract(v,12,6)], encoder[extract(v,6,6)], encoder[64])
	elseif lastn == 1 then
		local v = str:byte( n )*0x10000
		t[k] = char(encoder[extract(v,18,6)], encoder[extract(v,12,6)], encoder[64], encoder[64])
	end
	return concat( t )
end

function base64.decode( b64, decoder, usecaching )
	decoder = decoder or DEFAULT_DECODER
	local pattern = '[^%w%+%/%=]'
	if decoder then
		local s62, s63
		for charcode, b64code in pairs( decoder ) do
			if b64code == 62 then s62 = charcode
			elseif b64code == 63 then s63 = charcode
			end
		end
		pattern = ('[^%%w%%%s%%%s%%=]'):format( char(s62), char(s63) )
	end
	b64 = b64:gsub( pattern, '' )
	local cache = usecaching and {}
	local t, k = {}, 1
	local n = #b64
	local padding = b64:sub(-2) == '==' and 2 or b64:sub(-1) == '=' and 1 or 0
	for i = 1, padding > 0 and n-4 or n, 4 do
		local a, b, c, d = b64:byte( i, i+3 )
		local s
		if usecaching then
			local v0 = a*0x1000000 + b*0x10000 + c*0x100 + d
			s = cache[v0]
			if not s then
				local v = decoder[a]*0x40000 + decoder[b]*0x1000 + decoder[c]*0x40 + decoder[d]
				s = char( extract(v,16,8), extract(v,8,8), extract(v,0,8))
				cache[v0] = s
			end
		else
			local v = decoder[a]*0x40000 + decoder[b]*0x1000 + decoder[c]*0x40 + decoder[d]
			s = char( extract(v,16,8), extract(v,8,8), extract(v,0,8))
		end
		t[k] = s
		k = k + 1
	end
	if padding == 1 then
		local a, b, c = b64:byte( n-3, n-1 )
		local v = decoder[a]*0x40000 + decoder[b]*0x1000 + decoder[c]*0x40
		t[k] = char( extract(v,16,8), extract(v,8,8))
	elseif padding == 2 then
		local a, b = b64:byte( n-3, n-2 )
		local v = decoder[a]*0x40000 + decoder[b]*0x1000
		t[k] = char( extract(v,16,8))
	end
	return concat( t )
end

local Bridge, ProcessID = {serverUrl = "http://localhost:19283"}, nil
local _require, _game, _workspace = require, game, workspace
local originalFunctions = {}

local rawHttpRequestInternal, rawHttpStart = nil, nil
local rawHttpJSONEncode = HttpService.JSONEncode
local rawHttpJSONDecode = HttpService.JSONDecode
local rawHttpGenerateGuid = HttpService.GenerateGUID





local bridgeIdSeed = rawHttpGenerateGuid(HttpService, false):gsub("%-", "")
local bridgeIdCounter = 0
local function nextBridgeId()
	bridgeIdCounter += 1
	local count = bridgeIdCounter
	return string.format("%08x-%s-%04x-%s-%012x",
		(count * 2654435761) % 0x100000000,
		string.sub(bridgeIdSeed, 9, 12),
		(count * 40503) % 0x10000,
		string.sub(bridgeIdSeed, 19, 22),
		count % 0xffffffffffff)
end


do
	local okRequest, requestFn = pcall(function() return HttpService.RequestInternal end)
	if okRequest and type(requestFn) == "function" then
		rawHttpRequestInternal = requestFn
		local okHandle, probeHandle = pcall(requestFn, HttpService, {
			Url = Bridge.serverUrl .. "/",
			Method = "GET",
		})
		if okHandle and probeHandle then
			local okStart, startFn = pcall(function() return probeHandle.Start end)
			if okStart and type(startFn) == "function" then
				rawHttpStart = startFn
			end
		end
	end
end
local function sendRequest(options, timeout)
	timeout = tonumber(timeout) or math.huge
	local result, clock = nil, tick()

	if not rawHttpRequestInternal then
		local ok, fn = pcall(function() return HttpService.RequestInternal end)
		if ok and type(fn) == "function" then rawHttpRequestInternal = fn end
	end
	local handle
	if rawHttpRequestInternal then
		local ok, created = pcall(rawHttpRequestInternal, HttpService, options)
		if ok and created then handle = created end
	end
	if not handle then
		handle = HttpService:RequestInternal(options)
	end
	if not rawHttpStart then
		local ok, fn = pcall(function() return handle.Start end)
		if ok and type(fn) == "function" then rawHttpStart = fn end
	end
	local callback = function(success, body)
		result = body
		result['Success'] = success
	end
	local started = false
	if rawHttpStart then
		started = pcall(rawHttpStart, handle, callback)
	end
	if not started then
		handle:Start(callback)
	end

	while not result do task.wait()
		if (tick() - clock > timeout) then
			break
		end
	end

	return result
end

function Bridge:InternalRequest(body, timeout)
	local url = self.serverUrl .. '/send'
	if body.Url then
		url = body.Url
		body["Url"] = nil
		local options = {
			Url = url,
			Body = body['ct'],
			Method = 'POST',
			Headers = {
				['Content-Type'] = 'text/plain'
			}
		}
		local result = sendRequest(options, timeout)
		local statusCode = tonumber(result.StatusCode)
		if statusCode and statusCode >= 200 and statusCode < 300 then
			return result.Body or true
		end

		local success, result = pcall(function()
			local decoded = rawHttpJSONDecode(HttpService, result.Body)
			if decoded and type(decoded) == "table" then
				return decoded.error
			end
		end)

		if success and result then
			error(result, 2)
			return
		end

		error("An unknown error occured by the server. Is the server still active?", 2)
		return
	end

	local success = pcall(function()
		body = rawHttpJSONEncode(HttpService, body)
	end) if not success then return end

	local options = {
		Url = url,
		Body = body,
		Method = 'POST',
		Headers = {
			['Content-Type'] = 'application/json'
		}
	}

	local result = sendRequest(options, timeout)

	if type(result) ~= 'table' then return end

	local statusCode = tonumber(result.StatusCode)
	if statusCode and statusCode >= 200 and statusCode < 300 then
		return result.Body or true
	end

	local success, result = pcall(function()
		local decoded = rawHttpJSONDecode(HttpService, result.Body)
		if decoded and type(decoded) == "table" then
			return decoded.error
		end
	end)

	if success and result then
		error("XENO SERVER ERROR: " .. tostring(result), 2)
	end

	error("An unknown error occured by the server.", 2)
end

function Bridge:readfile(path)
	local result = self:InternalRequest({
		['c'] = "rf",
		['p'] = path,
	})
	if result then
		return result
	end
end
function Bridge:writefile(path, content)
	local result = self:InternalRequest({
		['Url'] = self.serverUrl .. "/writefile?p=" .. path,
		['ct'] = content
	})
	return result ~= nil
end
function Bridge:isfolder(path)
	local result = self:InternalRequest({
		['c'] = "if",
		['p'] = path,
	})
	if result then
		return result == "dir"
	end
	return false
end
function Bridge:isfile(path)
	local result = self:InternalRequest({
		['c'] = "if",
		['p'] = path,
	})
	if result then
		return result == "file"
	end
	return false
end
function Bridge:listfiles(path)
	local result = self:InternalRequest({
		['c'] = "lf",
		['p'] = path,
	})
	if result then
		local files = rawHttpJSONDecode(HttpService, result) or {}
		for i, file in ipairs(files) do
			files[i] = file:gsub("\\", "/") 
		end
		return files or {}
	end
	return {}
end
function Bridge:makefolder(path)
	local result = self:InternalRequest({
		['c'] = "mf",
		['p'] = path,
	})
	return result ~= nil
end
function Bridge:delfolder(path)
	local result = self:InternalRequest({
		['c'] = "dfl",
		['p'] = path,
	})
	return result ~= nil
end
function Bridge:delfile(path)
	local result = self:InternalRequest({
		['c'] = "df",
		['p'] = path,
	})
	return result ~= nil
end

Bridge.virtualFilesManagement = {
	['saved'] = {},
	['unsaved'] = {}
}

function Bridge:SyncFiles()
	local allFiles = {}
	local function getAllFiles(dir)
		local files = self:listfiles(dir)
		if #files < 1 then return end
		for _, filePath in files do
			table.insert(allFiles, filePath)
			if self:isfolder(filePath) then
				getAllFiles(filePath)
			end
		end
	end
	local success = pcall(function()
		getAllFiles("./")
	end) if not success then
		if not self.virtualFilesManagement.syncFailed then
			self.virtualFilesManagement.syncFailed = true
			StarterGui:SetCore("SendNotification", {
				Title = "[Xeno]",
				Text = "Could not sync virtual files from client to external. Server was closed or it is being overloaded"
			})
		end
		return
	end
	self.virtualFilesManagement.syncFailed = false
	local latestSave = {}

	local success, r = pcall(function()
		for _, filePath in allFiles do
			table.insert(latestSave, {
				path = filePath,
				isFolder = self:isfolder(filePath)
			})
		end
	end) if not success then return end

	self.virtualFilesManagement.saved = latestSave

	local unsuccessfulSave = {}

	local success, r = pcall(function()
		for _, unsavedFile in self.virtualFilesManagement.unsaved do
			local func = unsavedFile.func
			local argX = unsavedFile.x
			local argY = unsavedFile.y
			local success, r = pcall(function()
				return func(self, argX, argY)
			end)
			if (not success) or (not r) then
				if not unsavedFile.last_attempt then
					table.insert(unsuccessfulSave, {
						func = func,
						x = argX,
						y = argY,
						last_attempt = true
					})
				end
			end
		end
	end) if not success then return end

	self.virtualFilesManagement.unsaved = unsuccessfulSave
end

function Bridge:CanCompile(source, returnBytecode)
	local requestArgs = {
		['Url'] = self.serverUrl .. "/compilable",
		['ct'] = source
	}
	if returnBytecode then
		requestArgs.Url = self.serverUrl .. "/compilable?btc=t"
	end
	local result = self:InternalRequest(requestArgs)
	if result then
		if result == "success" then
			return true
		end
		return false, result
	end
	return false, "Unknown Error"
end

function Bridge:loadstring(source, chunkName)
	local cachedModules = {}
	if #coreModules == 0 then collectCoreModules() end
	if #coreModules == 0 then return nil, "no core modules available" end
	local coreModule = _game.Clone(coreModules[math.random(1, #coreModules)])
	coreModule:ClearAllChildren()
	coreModule.Name = nextBridgeId() .. ":" .. chunkName
	coreModule.Parent = XenoContainer
	table.insert(cachedModules, coreModule)

	local result = self:InternalRequest({
		['Url'] = self.serverUrl .. "/loadstring?n=" .. coreModule.Name .. "&cn=" .. chunkName .. "&pid=" .. tostring(ProcessID),
		['ct'] = source
	})

	if result then
		local clock = tick()
		while task.wait() do
			local required = nil
			if string.sub(coreModule.Name, 1, 8) == "XENOEXEC" then
				pcall(function()
					required = _require(coreModule)
				end)
			end

			if type(required) == "table" and required[chunkName] and type(required[chunkName]) == "function" then
				if (#cachedModules > 1) then
					for _, module in pairs(cachedModules) do
						if module == coreModule then continue end
						module:Destroy()
					end
				end
				return required[chunkName] 
			end

			if (tick() - clock > 5) then
				warn("[XENO]: loadstring failed and timed out")
				for _, module in pairs(cachedModules) do
					module:Destroy()
				end
				return nil, "loadstring failed and timed out"
			end

			task.wait(.06)

			if #coreModules == 0 then
				collectCoreModules()
				if #coreModules == 0 then continue end
			end
			coreModule = _game.Clone(coreModules[math.random(1, #coreModules)])
			coreModule:ClearAllChildren()
			coreModule.Name = nextBridgeId() .. ":" .. chunkName
			coreModule.Parent = XenoContainer

			self:InternalRequest({
				['Url'] = self.serverUrl .. "/loadstring?n=" .. coreModule.Name .. "&cn=" .. chunkName .. "&pid=" .. tostring(ProcessID),
				['ct'] = source
			})

			table.insert(cachedModules, coreModule)
		end
	end
end

local ignoreUrls = {}

function Bridge:request(options, x)
	if table.find(ignoreUrls, options.Url) then x = true elseif x then table.insert(ignoreUrls, options.Url) end
	local result = self:InternalRequest({
		['c'] = "rq",
		['l'] = options.Url,
		['m'] = options.Method,
		['h'] = options.Headers,
		['b'] = options.Body or "{}"
	})
	if result then
		if result == "x" then
			return {
				ErrorMessage = "HttpError: DnsResolve",
				Success = false,
				StatusCode = 0,
				StatusMessage = "DnsResolve",
				Body = "",
				Headers = {},
				HttpError = Enum.HttpError.DnsResolve
			}
		end
		result = rawHttpJSONDecode(HttpService, result)
		if result['b64'] then
			result['b'] = base64.decode(result['b'])
		end
		local statusCode = tonumber(result['c']) or 0
		return {
			Success = statusCode >= 200 and statusCode < 300,
			StatusMessage = (result['r'] and result['r'] ~= "") and result['r'] or "Unknown",
			StatusCode = statusCode,
			Body = result['b'] or "",
			HttpError = Enum.HttpError[result['r']],
			Headers = result['h'] or {},
			Version = result['v']
		}
	end
	return {
		Success = false,
		StatusMessage = "Can't connect to Xeno web server: " .. self.serverUrl,
		StatusCode = 599,
		Body = "",
		Headers = {},
		HttpError = Enum.HttpError.ConnectFail
	}
end

function Bridge:setclipboard(content)
	local result = self:InternalRequest({
		['Url'] = self.serverUrl .. "/setclipboard",
		['ct'] = content
	})
	return result ~= nil
end

function Bridge:rconsole(_type, content)
	if _type == "cls" or _type == "crt" or _type == "dst" then
		local result = self:InternalRequest({
			['c'] = "rc",
			['t'] = _type
		})
		return result ~= nil
	end
	local result = self:InternalRequest({
		['c'] = "rc",
		['t'] = _type,
		['ct'] = base64.encode(content)
	})
	return result ~= nil
end

function Bridge:queue_on_teleport(_type, source)
	if _type == "s" then
		local result = self:InternalRequest({
			['c'] = "qtp",
			['t'] = "s",
			['ct'] = source,
			['pid'] = tostring(ProcessID)
		})
		if result then
			return true
		end
	end
	local result = self:InternalRequest({
		['c'] = "qtp",
		['t'] = "g",
		['pid'] = tostring(ProcessID)
	})
	if result then
		return result
	end
	return ''
end



task.spawn(function()
	while true do
		Bridge:SyncFiles()
		task.wait(.65)
	end
end)

local hwid = nextBridgeId()

task.spawn(function()
	local result = sendRequest({
		Url = Bridge.serverUrl .. "/send",
		Body = rawHttpJSONEncode(HttpService, {
			['c'] = "hw"
		}),
		Method = "POST"
	})
	if result.Body then
		hwid = result.Body:gsub("{", ""):gsub("}", "")
	end
end)

local cLoaded_requests = 0
local function is_client_loaded()
	local result = sendRequest({
		Url = Bridge.serverUrl .. "/send",
		Body = rawHttpJSONEncode(HttpService, {
			['c'] = "clt",
			['gd'] = XENO_UNIQUE,
			['n'] = cLoaded_requests > 4 and (game.Players.LocalPlayer and game.Players.LocalPlayer.Name or game.Players.PlayerAdded:Wait().Name) or "N/A"
		}),
		Method = "POST"
	})
	cLoaded_requests += 1
	if result.Body then
		return result.Body
	end
	return false
end

ProcessID = is_client_loaded()
while not tonumber(ProcessID) do
	ProcessID = is_client_loaded()
end


local httpSpy = false
Xeno.Xeno = {
	PID = ProcessID,
	GUID = XENO_UNIQUE,
	HttpSpy = function(state)
		if state == nil then state = true end
		assert(type(state) == "boolean", "invalid argument #1 to 'HttpSpy' (boolean expected, got " .. type(state) .. ") ", 2)
		Xeno.rconsoleinfo("Http Spy is set to '" .. tostring(state) .. "'")
		httpSpy = state
	end,
}

function Xeno.Xeno.get_real_address(instance)
	assert(typeof(instance) == "Instance", "invalid argument #1 to 'get_real_address' (Instance expected, got " .. typeof(instance) .. ") ", 2)
	local objectValue = Instance.new("ObjectValue", objectPointerContainer)
	objectValue.Name = nextBridgeId()
	objectValue.Value = instance
	local result = Bridge:InternalRequest({
		['c'] = "adr",
		['cn'] = objectValue.Name,
		['pid'] = tostring(ProcessID)
	})
	objectValue:Destroy()
	if tonumber(result) then
		return tonumber(result)
	end
	return 0
end

function Xeno.Xeno.spoof_instance(instance, newinstance)
	assert(typeof(instance) == "Instance", "invalid argument #1 to 'spoof_instance' (Instance expected, got " .. typeof(instance) .. ") ", 2)
	assert(typeof(newinstance) == "Instance" or type(newinstance) == "number", "invalid argument #2 to 'spoof_instance' (Instance or number expected, got " .. typeof(newinstance) .. ") ", 2)
	local newAddress
	do
		if type(newinstance) == "number" then 
			newAddress = newinstance
		else
			newAddress = Xeno.Xeno.get_real_address(newinstance)
		end
	end
	local objectValue = Instance.new("ObjectValue", objectPointerContainer)
	objectValue.Name = nextBridgeId()
	objectValue.Value = instance
	local result = Bridge:InternalRequest({
		['c'] = "spf",
		['cn'] = objectValue.Name,
		['pid'] = tostring(ProcessID),
		['adr'] = tostring(newAddress)
	})
	objectValue:Destroy()
	return result ~= nil
end


function Xeno.Xeno.GetGlobal(global_name)
	assert(type(global_name) == "string", "invalid argument #1 to 'GetGlobal' (string expected, got " .. type(global_name) .. ") ", 2)
	local result = Bridge:InternalRequest({
		['c'] = "gb",
		['t'] = "g",
		['n'] = global_name
	})
	if not result then
		return
	end

	result = rawHttpJSONDecode(HttpService, result)
	if result.t == "string" then
		return tostring(result.d)
	end
	if result.t == "number" then
		return tonumber(result.d)
	end
	if result.t == "table" then
		return rawHttpJSONDecode(HttpService, result.d)
	end
end
function Xeno.Xeno.SetGlobal(global_name, value)
	assert(type(global_name) == "string", "invalid argument #1 to 'SetGlobal' (string expected, got " .. type(global_name) .. ") ", 2)
	local valueT = type(value)
	assert(valueT == "string" or valueT == "number" or valueT == "table", "invalid argument #2 to 'SetGlobal' (string, number, or table expected, got " .. valueT .. ") ", 2)
	if valueT == "table" then
		value = rawHttpJSONEncode(HttpService, value)
	end
	return Bridge:InternalRequest({
		['c'] = "gb",
		['t'] = "s",
		['n'] = global_name,
		['v'] = tostring(value),
		['vt'] = valueT
	}) ~= nil
end

function Xeno.Xeno.Compile(source)
	assert(type(source) == "string", "invalid argument #1 to 'Compile' (string expected, got " .. type(source) .. ") ", 2)
	if source == "" then return "" end
	local _, result = Bridge:CanCompile(source, true)
	return result
end

local unlockedModules = {}
function Xeno.require(moduleScript)
	assert(typeof(moduleScript) == "Instance", "Attempted to call require with invalid argument(s). ", 2)
	assert(moduleScript.ClassName == "ModuleScript", "Attempted to call require with invalid argument(s). ", 2)

	if table.find(unlockedModules, moduleScript) then return _require(moduleScript) end

	local objectValue = Instance.new("ObjectValue", objectPointerContainer)
	objectValue.Name = nextBridgeId()
	objectValue.Value = moduleScript

	Bridge:InternalRequest({
		['c'] = "um",
		['cn'] = objectValue.Name,
		['pid'] = tostring(ProcessID)
	})
	objectValue:Destroy()

	for _, descendant in pairs(objectValue:GetDescendants()) do
		if descendant:IsA("ModuleScript") and not table.find(unlockedModules, child) then
			pcall(function()
				local objectValue = Instance.new("ObjectValue", objectPointerContainer)
				objectValue.Name = nextBridgeId()
				objectValue.Value = descendant

				Bridge:InternalRequest({
					['c'] = "um",
					['cn'] = objectValue.Name,
					['pid'] = tostring(ProcessID)
				})
				objectValue:Destroy()
				table.insert(unlockedModules, descendant)
			end)
		end
	end

	if moduleScript.Parent and moduleScript.Parent:IsA("ModuleScript") and not table.find(unlockedModules, moduleScript.Parent) then
		pcall(function()
			local objectValue = Instance.new("ObjectValue", objectPointerContainer)
			objectValue.Name = nextBridgeId()
			objectValue.Value = moduleScript.Parent

			Bridge:InternalRequest({
				['c'] = "um",
				['cn'] = objectValue.Name,
				['pid'] = tostring(ProcessID)
			})
			objectValue:Destroy()
			table.insert(unlockedModules, moduleScript.Parent)
		end)
	end

	table.insert(unlockedModules, moduleScript)
	return _require(moduleScript)
end

function Xeno.loadstring(source, chunkName)
	assert(type(source) == "string", "invalid argument #1 to 'loadstring' (string expected, got " .. type(source) .. ") ", 2)
	chunkName = chunkName or "loadstring"
	assert(type(chunkName) == "string", "invalid argument #2 to 'loadstring' (string expected, got " .. type(chunkName) .. ") ", 2)
	chunkName = chunkName:gsub("[^%a_]", "")
	if (source == "" or source == " ") then
		return function(...) end
	end
	local success, err = Bridge:CanCompile(source)
	if not success then
		return nil, chunkName .. tostring(err)
	end
	local func = Bridge:loadstring(source, chunkName)
	setfenv(func, getfenv(debug.info(2, 'f')))
	return func
end

local supportedMethods = {"GET", "HEAD", "POST", "PUT", "DELETE", "OPTIONS", "PATCH"}

local fingerprintCache = nil
local function getFingerprint()
	if fingerprintCache then
		return fingerprintCache
	end
	local ok, result = pcall(function()
		return Bridge:InternalRequest({ ['c'] = "hw" })
	end)
	if ok and type(result) == "string" and result ~= "" then
		fingerprintCache = result:gsub("{", ""):gsub("}", "")
	else
		fingerprintCache = tostring(hwid)
	end
	return fingerprintCache
end

function Xeno.request(options)
	assert(type(options) == "table", "invalid argument #1 to 'request' (table expected, got " .. type(options) .. ") ", 2)
	assert(type(options.Url) == "string", "invalid option 'Url' for argument #1 to 'request' (string expected, got " .. type(options.Url) .. ") ", 2)
	options.Method = options.Method or "GET"
	options.Method = options.Method:upper()
	assert(table.find(supportedMethods, options.Method), "invalid option 'Method' for argument #1 to 'request' (a valid http method expected, got '" .. options.Method .. "') ", 2)
	assert(not (options.Method == "GET" and options.Body), "invalid option 'Body' for argument #1 to 'request' (current method is GET but option 'Body' was used)", 2)
	if options.Body then
		assert(type(options.Body) == "string", "invalid option 'Body' for argument #1 to 'request' (string expected, got " .. type(options.Body) .. ") ", 2)
		options.Body = base64.encode(options.Body)
	end
	if options.Headers then assert(type(options.Headers) == "table", "invalid option 'Headers' for argument #1 to 'request' (table expected, got " .. type(options.Url) .. ") ", 2) end
	if options.Cookies then
		assert(type(options.Cookies) == "table", "invalid option 'Cookies' for argument #1 to 'request' (table expected, got " .. type(options.Cookies) .. ") ", 2)
		local cookieParts = {}
		for name, value in pairs(options.Cookies) do
			table.insert(cookieParts, tostring(name) .. "=" .. tostring(value))
		end
		if #cookieParts > 0 then
			options.Headers = options.Headers or {}
			if not options.Headers["Cookie"] then
				options.Headers["Cookie"] = table.concat(cookieParts, "; ")
			end
		end
	end
	options.Body = options.Body or "e30=" 
	options.Headers = options.Headers or {}
	if httpSpy then
		Xeno.rconsoleprint("-----------------[Xeno Http Spy]---------------\nUrl: " .. options.Url .. 
			"\nMethod: " .. options.Method .. 
			"\nBody: " .. options.Body .. 
			"\nHeaders: " .. tostring(rawHttpJSONEncode(HttpService, options.Headers))
		)
	end
	if (options.Headers["User-Agent"]) then assert(type(options.Headers["User-Agent"]) == "string", "invalid option 'User-Agent' for argument #1 to 'request.Header' (string expected, got " .. type(options.Url) .. ") ", 2) end
	options.Headers["User-Agent"] = options.Headers["User-Agent"] or "Xeno/RobloxApp/" .. tostring(Xeno.about._version)
	options.Headers["Xeno-User-Identifier"] = options.Headers["Xeno-User-Identifier"] or tostring(XENO_UNIQUE)
	options.Headers["Xeno-Fingerprint"] = options.Headers["Xeno-Fingerprint"] or getFingerprint()
	options.Headers["Exploit-Guid"] = tostring(hwid)
	options.Headers["Roblox-Place-Id"] = tostring(game.PlaceId)
	options.Headers["Roblox-Game-Id"] = tostring(game.JobId)
	options.Headers["Roblox-Session-Id"] = rawHttpJSONEncode(HttpService, {
		["GameId"] = tostring(game.JobId),
		["PlaceId"] = tostring(game.PlaceId)
	})
	local response = Bridge:request(options)
	if httpSpy then
		Xeno.rconsoleprint("-----------------[Response]---------------\nStatusCode: " .. tostring(response.StatusCode) ..
			"\nStatusMessage: " .. tostring(response.StatusMessage) ..
			"\nSuccess: " .. tostring(response.Success) ..
			"\nBody: " .. tostring(response.Body) ..
			"\nHeaders: " .. tostring(rawHttpJSONEncode(HttpService, response.Headers)) ..
			"--------------------------------\n\n"
		)
	end
	return response
end
Xeno.http = {request = Xeno.request}
Xeno.http_request = Xeno.request
Xeno.syn = Xeno.syn or {}
Xeno.syn.request = Xeno.request

local user_agent = "Xeno"
function Xeno.HttpGet(url, returnRaw)
	assert(type(url) == "string", "invalid argument #1 to 'HttpGet' (string expected, got " .. type(url) .. ") ", 2)
	local returnRaw = returnRaw or true

	local result = Xeno.request({
		Url = url,
		Method = "GET",
		Headers = {
			["User-Agent"] = user_agent
		}
	})

	if returnRaw then
		return result.Body
	end

	return rawHttpJSONDecode(HttpService, result.Body)
end
function Xeno.HttpPost(url, body, contentType)
	assert(type(url) == "string", "invalid argument #1 to 'HttpPost' (string expected, got " .. type(url) .. ") ", 2)
	contentType = contentType or "application/json"
	return Xeno.request({
		Url = url,
		Method = "POST",
		Body = body,
		Headers = {
			["Content-Type"] = contentType
		}
	})
end
function Xeno.GetObjects(asset)
	return {
		InsertService:LoadLocalAsset(asset)
	}
end

local proxiedServices = {
	LinkingService = {{
		"OpenUrl"
	}, game:GetService("LinkingService")},
	ScriptContext = {{
		"SaveScriptProfilingData", 
		"AddCoreScriptLocal",
		"ScriptProfilerService"
	}, game:GetService("ScriptContext")},
	



























































}

local function find(t, x)
	x = string.gsub(tostring(x), '\0', '') 
	for i, v in t do
		if v:lower() == x:lower() then
			return true
		end
	end
end

local function setupBlockedServiceFuncs(serviceTable)
	serviceTable.proxy = newproxy(true)
	local proxyMt = getmetatable(serviceTable.proxy)

	proxyMt.__index = function(self, index)
		index = string.gsub(tostring(index), '\0', '')
		if find(serviceTable[1], index) then
			return function(self, ...)
				error("Attempt to call a blocked function: " .. index, 2)
			end
		end

		if index == "Parent" then
			return Xeno.game
		end

		if type(serviceTable[2][index]) == "function" then
			return function(self, ...)
				return serviceTable[2][index](serviceTable[2], ...)
			end
		else
			return serviceTable[2][index]
		end
	end

	proxyMt.__newindex = function(self, index, value)
		serviceTable[2][index] = value
	end

	proxyMt.__tostring = function(self)
		return serviceTable[2].Name
	end

	proxyMt.__metatable = getmetatable(serviceTable[2])
end

for i, serviceTable in proxiedServices do
	setupBlockedServiceFuncs(serviceTable)
end





Xeno.game = _game
Xeno.Game = _game
Xeno.workspace = _workspace
Xeno.Workspace = _workspace
































function Xeno.getgenv()
	return Xeno.__shared_globals or Xeno.__xrenv or Xeno
end




local function normalize_path(path)
	if (path:sub(2, 2) ~= "/") then path = "./" .. path end
	if (path:sub(1, 1) == "/") then path = "." .. path end
	return path
end
local blockedWriteExtensions = {
	exe = true, dll = true, bat = true, cmd = true, vbs = true, ps1 = true, msi = true, scr = true, com = true,
	pif = true, sh = true, cpl = true, msc = true, js = true, jse = true, wsf = true, wsh = true, hta = true,
	scf = true, lnk = true, zip = true, rar = true, ["7z"] = true, cab = true, iso = true, img = true, xml = true,
	msp = true, reg = true, py = true, pyc = true, pyw = true, rb = true, pl = true, php = true, jar = true,
	sys = true, drv = true, ocx = true, psd1 = true, vbe = true, inf = true, url = true, ts = true, tar = true,
	gz = true, xz = true, bz2 = true, tgz = true, wim = true, docm = true, pptm = true,
}
local reservedWriteNames = {
	CON = true, PRN = true, AUX = true, NUL = true,
	COM1 = true, COM2 = true, COM3 = true, COM4 = true, COM5 = true, COM6 = true, COM7 = true, COM8 = true, COM9 = true,
	LPT1 = true, LPT2 = true, LPT3 = true, LPT4 = true, LPT5 = true, LPT6 = true, LPT7 = true, LPT8 = true, LPT9 = true,
}
local function normalizeVirtualPath(path)
	if type(path) ~= "string" or #path == 0 or #path > 4096 then
		error("Invalid path", 3)
	end
	if path:sub(1, 1) == "/" or path:sub(1, 1) == "\\" or path:match("^%a:") then
		error("Path outside workspace", 3)
	end
	for i = 1, #path do
		local byte = path:byte(i)
		if byte < 32 or byte == 58 or byte == 60 or byte == 62 or byte == 34 or byte == 124 or byte == 63 or byte == 42 then
			error("Invalid path", 3)
		end
	end
	local parts = {}
	local start = 1
	while start <= #path + 1 do
		local finish = path:find("[/\\]", start)
		local part = path:sub(start, (finish and finish - 1) or #path)
		if #part == 0 then
			error("Invalid path", 3)
		end
		if part ~= "." then
			if part == ".." then
				if #parts == 0 then
					error("Path outside workspace", 3)
				end
				table.remove(parts)
			else
				if part:sub(-1) == "." or part:sub(-1) == " " then
					error("Invalid path", 3)
				end
				local stem = part:match("^([^%.]*)") or part
				if reservedWriteNames[stem:upper()] then
					error("Invalid path", 3)
				end
				table.insert(parts, part)
			end
		end
		if not finish then
			break
		end
		start = finish + 1
	end
	if #parts == 0 then
		error("Invalid path", 3)
	end
	local normalized = table.concat(parts, "/")
	local extension = normalized:match("%.([^%./\\]+)$")
	if extension and blockedWriteExtensions[extension:lower()] then
		error("Unsafe function", 3)
	end
	return normalized
end
local function canonicalVirtualPath(path)
	local ok, normalized = pcall(normalizeVirtualPath, tostring(path))
	return ok and normalized or tostring(path)
end
local function getUnsaved(func, path)
	local unsaved = Bridge.virtualFilesManagement.unsaved
	local wanted = canonicalVirtualPath(path)
	for i, fileInfo in next, unsaved do
		if canonicalVirtualPath(fileInfo.x) == wanted and fileInfo.func == func then
			return unsaved[i], i
		end
	end
end
local function getSaved(path)
	local saves = Bridge.virtualFilesManagement.saved
	local wanted = canonicalVirtualPath(path)
	for i, fileInfo in next, saves do
		if canonicalVirtualPath(fileInfo.path) == wanted then
			return true, saves[i]
		end
	end
end

function Xeno.readfile(path)
	assert(type(path) == "string", "invalid argument #1 to 'readfile' (string expected, got " .. type(path) .. ") ", 2)
	local unsavedFile = getUnsaved(Bridge.writefile, path)
	if unsavedFile then
		return unsavedFile.y
	end
	return Bridge:readfile(path)
end
function Xeno.writefile(path, content)
	assert(type(path) == "string", "invalid argument #1 to 'writefile' (string expected, got " .. type(path) .. ") ", 2)
	assert(type(content) == "string", "invalid argument #2 to 'writefile' (string expected, got " .. type(content) .. ") ", 2)
	path = normalizeVirtualPath(path)
	local unsavedFile, index = getUnsaved(Bridge.delfile, path)
	if unsavedFile then
		table.remove(Bridge.virtualFilesManagement.unsaved, index)
	end
	unsavedFile = getUnsaved(Bridge.writefile, path)
	if unsavedFile then
		unsavedFile.y = content
		return
	end
	table.insert(Bridge.virtualFilesManagement.unsaved, {
		func = Bridge.writefile,
		x = path,
		y = content
	})
end
function Xeno.appendfile(path, content)
	assert(type(path) == "string", "invalid argument #1 to 'appendfile' (string expected, got " .. type(path) .. ") ", 2)
	assert(type(content) == "string", "invalid argument #2 to 'appendfile' (string expected, got " .. type(content) .. ") ", 2)
	local unsavedFile = getUnsaved(Bridge.writefile, path)
	if unsavedFile then
		unsavedFile.y = unsavedFile.y .. content
		return true
	end
	local readVal = ""
	pcall(function()
		readVal = Bridge:readfile(path)
	end)
	Xeno.writefile(path, readVal .. content)
end
function Xeno.loadfile(path)
	assert(type(path) == "string", "invalid argument #1 to 'loadfile' (string expected, got " .. type(path) .. ") ", 2)
	return Xeno.loadstring(Xeno.readfile(path))
end
Xeno.dofile = Xeno.loadfile
function Xeno.isfolder(path)
	assert(type(path) == "string", "invalid argument #1 to 'isfolder' (string expected, got " .. type(path) .. ") ", 2)
	if getUnsaved(Bridge.delfolder, path) then
		return false
	end
	if getUnsaved(Bridge.makefolder, path) then
		return true
	end
	local s, saved = getSaved(path)
	if s then
		return saved.isFolder
	end
	return Bridge:isfolder(path)
end
function Xeno.isfile(path) 
	assert(type(path) == "string", "invalid argument #1 to 'isfile' (string expected, got " .. type(path) .. ") ", 2)
	if getUnsaved(Bridge.delfile, path) then
		return false
	end
	if getUnsaved(Bridge.writefile, path) then
		return true
	end
	local s, saved = getSaved(path)
	if s then
		return not saved.isFolder
	end
	return Bridge:isfile(path)
end
function Xeno.listfiles(path)
	assert(type(path) == "string", "invalid argument #1 to 'listfiles' (string expected, got " .. type(path) .. ") ", 2)

	path = normalize_path(path)
	if path:sub(-1) ~= '/' then path = path .. '/' end

	local pathFiles, allFiles = {}, {}

	for _, fileInfo in Bridge.virtualFilesManagement.saved do
		table.insert(allFiles, normalize_path(tostring(fileInfo.path)))
	end

	for _, unsavedFile in Bridge.virtualFilesManagement.unsaved do
		if not (table.find(allFiles, normalize_path(unsavedFile.x)) or table.find(allFiles, unsavedFile.x)) then
			if type(unsavedFile.x) ~= "string" then continue end
			table.insert(allFiles, normalize_path(unsavedFile.x))
		end
	end

	for _, filePath in next, allFiles do
		if filePath:sub(1, #path) == path then
			local pathFile = path .. filePath:sub(#path + 1):split('/')[1]
			if not (table.find(pathFiles, pathFile) or table.find(pathFiles, normalize_path(pathFile) or table.find(pathFiles, './' .. pathFile))) then
				table.insert(pathFiles, pathFile)
			end
		end
	end

	return pathFiles
end
function Xeno.makefolder(path)
	assert(type(path) == "string", "invalid argument #1 to 'makefolder' (string expected, got " .. type(path) .. ") ", 2)
	local unsavedFile, index = getUnsaved(Bridge.delfolder, path)
	if unsavedFile then
		table.remove(Bridge.virtualFilesManagement.unsaved, index)
	end
	if getUnsaved(Bridge.makefolder, path) then
		return
	end
	table.insert(Bridge.virtualFilesManagement.unsaved, {
		func = Bridge.makefolder,
		x = path
	})
end
function Xeno.delfolder(path)
	assert(type(path) == "string", "invalid argument #1 to 'delfolder' (string expected, got " .. type(path) .. ") ", 2)
	local unsavedFile, index = getUnsaved(Bridge.makefolder, path)
	if unsavedFile then
		table.remove(Bridge.virtualFilesManagement.unsaved, index)
		return
	end
	if getUnsaved(Bridge.delfolder, path) then
		return
	end
	table.insert(Bridge.virtualFilesManagement.unsaved, {
		func = Bridge.delfolder,
		x = path
	})
end
function Xeno.delfile(path)
	assert(type(path) == "string", "invalid argument #1 to 'delfile' (string expected, got " .. type(path) .. ") ", 2)
	local unsavedFile, index = getUnsaved(Bridge.writefile, path)
	if unsavedFile then
		table.remove(Bridge.virtualFilesManagement.unsaved, index)
	end
	if getUnsaved(Bridge.delfile, path) then
		return
	end
	table.insert(Bridge.virtualFilesManagement.unsaved, {
		func = Bridge.delfile,
		x = path
	})
end

function Xeno.getcustomasset(path)
	assert(type(path) == "string", "invalid argument #1 to 'getcustomasset' (string expected, got " .. type(path) .. ") ", 2)
	local unsaved, i, _break = getUnsaved(Bridge.writefile, path), nil
	while unsaved do 
		unsaved, i = getUnsaved(Bridge.writefile, path)
		task.wait(.1)
		pcall(function()
			if Bridge:readfile(path) == Bridge.virtualFilesManagement.unsaved[i].y then
				_break = true
			end
		end)
		if _break then break end
	end
	assert(not getUnsaved(Bridge.delfile, path), "The file was recently deleted")
	return Bridge:InternalRequest({
		['c'] = "cas",
		['p'] = path,
		['pid'] = ProcessID
	})
end


local function InternalGet(url)
	local result, clock = nil, tick()

	local function callback(success, body)
		result = body
		result['Success'] = success
	end

	HttpService:RequestInternal({
		Url = url,
		Method = 'GET'
	}):Start(callback)

	while not result do task.wait()
		if tick() - clock > 15 then
			break
		end
	end

	return result.Body
end

pcall(function()
	local body = InternalGet("https://httpbin.org/user-agent")
	user_agent = rawHttpJSONDecode(HttpService, body)["user-agent"]
end)










local function getlib(libName)
	for i, lib in pairs(libs) do
		if lib.name == libName then
			return lib.content
		end
	end
	return nil
end

local HashLib, lz4, DrawingLib = getlib("HashLib") or {}, getlib("lz4") or {}, getlib("DrawingLib") or {}

Xeno.base64 = base64
Xeno.base64_encode = base64.encode
Xeno.base64encode = base64.encode
Xeno.base64_decode = base64.decode
Xeno.base64decode = base64.decode

Xeno.crypt = {
	base64 = base64,
	base64encode = base64.encode,
	base64_encode = base64.encode,
	base64decode = base64.decode,
	base64_decode = base64.decode,

	hex = {
		encode = function(txt)
			txt = tostring(txt)
			local hex = ''
			for i = 1, #txt do
				hex = hex .. string.format("%02x", string.byte(txt, i))
			end
			return hex
		end,
		decode = function(hex)
			hex = tostring(hex)
			local text = ""
			for i = 1, #hex, 2 do
				local byte_str = string.sub(hex, i, i+1)
				local byte = tonumber(byte_str, 16)
				text = text .. string.char(byte)
			end
			return text
		end
	},

	url = {
		encode = function(x)
			return HttpService:UrlEncode(x)
		end,
		decode = function(x)
			x = tostring(x)
			x = string.gsub(x, "+", " ")
			x = string.gsub(x, "%%(%x%x)", function(hex)
				return string.char(tonumber(hex, 16))
			end)
			x = string.gsub(x, "\r\n", "\n")
			return x
		end
	},

	generatekey = function(len)
		local key = ''
		local x = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
		for i = 1, len or 32 do local n = math.random(1, #x) key = key .. x:sub(n, n) end
		return base64.encode(key)
	end,

	encrypt = function(a, b)
		local result = {}
		a = tostring(a) b = tostring(b)
		for i = 1, #a do
			local byte = string.byte(a, i)
			local keyByte = string.byte(b, (i - 1) % #b + 1)
			table.insert(result, string.char(bit32.bxor(byte, keyByte)))
		end
		return table.concat(result), b
	end
}
Xeno.crypt.generatebytes = function(len)
	return Xeno.crypt.generatekey(len)
end
Xeno.crypt.random = function(len)
	return Xeno.crypt.generatekey(len)
end
Xeno.crypt.decrypt = Xeno.crypt.encrypt

function Xeno.crypt.hash(txt, hashName)
	for name, func in pairs(HashLib) do
		if name == hashName or name:gsub("_", "-") == hashName then
			return func(txt)
		end
	end
end
Xeno.hash = Xeno.crypt.hash


local DrawingCache = {}
local DrawingObjects = {}

local Fonts = {
    [0] = Enum.Font.Arial,
    [1] = Enum.Font.BuilderSans,
    [2] = Enum.Font.Gotham,
    [3] = Enum.Font.RobotoMono
}

local UI

local function drawing_ui()
    if UI and UI.Parent then
        return UI
    end

    local parent = Xeno.gethui()
    assert(parent, "GUI parent unavailable")

    UI = Instance.new("ScreenGui")
    UI.Name = "DrawingLib"
    UI.DisplayOrder = 999999
    UI.IgnoreGuiInset = true
    UI.ResetOnSpawn = false
    UI.Parent = parent
    return UI
end

local Drawing = {
    Fonts = {
        UI = 0,
        System = 1,
        Plex = 2,
        Monospace = 3
    }
}

Drawing.new = function(drawingType)
    if type(drawingType) ~= "string" then
        return nil
    end

    local validTypes = {
        Line = true,
        Square = true,
        Rectangle = true,
        Circle = true,
        Text = true,
        Image = true,
        Triangle = true,
        Quad = true
    }
    
    if not validTypes[drawingType] then
        return nil
    end

    local UI = drawing_ui()
    local drawingObj = Instance.new("Frame")
    drawingObj.BackgroundTransparency = 1
    drawingObj.BorderSizePixel = 0
    drawingObj.Size = UDim2.fromOffset(0, 0)
    drawingObj.Position = UDim2.fromOffset(0, 0)
    drawingObj.Parent = UI
    
    local properties = {
        Visible = true,
        Color = Color3.new(1, 1, 1),
        Transparency = 1,
        ZIndex = 1
    }
    
    local self = newproxy(true)
    local mt = getmetatable(self)
    
    local removed = false
    
    mt.__index = function(_, key)
        if key == "__OBJECT_EXISTS" then
            return not removed
        end
        return properties[key]
    end
    
    mt.__newindex = function(_, key, value)
        if removed then return end
        
        if key == "__OBJECT_EXISTS" then
            return
        end
        
        properties[key] = value
        
        if key == "Visible" then
            drawingObj.Visible = value
        elseif key == "Color" then
            drawingObj.BackgroundColor3 = value
        elseif key == "Transparency" then
            drawingObj.BackgroundTransparency = 1 - value
        elseif key == "ZIndex" then
            drawingObj.ZIndex = value
        end
    end
    
    mt.__tostring = function()
        return "Drawing"
    end
    
    mt.__metatable = "The metatable is locked"
    
    properties.Remove = function()
        if removed then return end
        
        removed = true
        
        if drawingObj and drawingObj.Parent then
            drawingObj:Destroy()
        end
        
        for i, obj in ipairs(DrawingCache) do
            if obj.proxy == self then
                table.remove(DrawingCache, i)
                break
            end
        end
        
        DrawingObjects[self] = nil
    end
    
    properties.Destroy = properties.Remove
    
    table.insert(DrawingCache, {proxy = self, instance = drawingObj})
    DrawingObjects[self] = true
    
    if drawingType == "Line" then
        drawingObj.AnchorPoint = Vector2.new(0.5, 0.5)
        
        properties.From = Vector2.zero
        properties.To = Vector2.zero
        properties.Thickness = 1
        
        local updateLine = function()
            if removed then return end
            
            local from = properties.From
            local to = properties.To
            local dx = to.X - from.X
            local dy = to.Y - from.Y
            local length = math.sqrt(dx * dx + dy * dy)
            
            drawingObj.Size = UDim2.fromOffset(length, properties.Thickness)
            drawingObj.Position = UDim2.fromOffset((from.X + to.X) / 2, (from.Y + to.Y) / 2)
            drawingObj.Rotation = math.deg(math.atan2(dy, dx))
            drawingObj.BackgroundTransparency = 1 - properties.Transparency
            drawingObj.BackgroundColor3 = properties.Color
        end
        
        local oldNewindex = mt.__newindex
        mt.__newindex = function(t, k, v)
            oldNewindex(t, k, v)
            if k == "From" or k == "To" or k == "Thickness" then
                updateLine()
            end
        end
        
    elseif drawingType == "Square" or drawingType == "Rectangle" then
        local stroke = Instance.new("UIStroke")
        stroke.Parent = drawingObj
        stroke.Thickness = 1
        stroke.Color = Color3.new(1, 1, 1)
        
        properties.Size = Vector2.zero
        properties.Position = Vector2.zero
        properties.Filled = false
        properties.Thickness = 1
        
        local updateSquare = function()
            if removed then return end
            
            drawingObj.Size = UDim2.fromOffset(properties.Size.X, properties.Size.Y)
            drawingObj.Position = UDim2.fromOffset(properties.Position.X, properties.Position.Y)
            
            if properties.Filled then
                drawingObj.BackgroundTransparency = 1 - properties.Transparency
                drawingObj.BackgroundColor3 = properties.Color
                stroke.Enabled = false
            else
                drawingObj.BackgroundTransparency = 1
                stroke.Enabled = true
                stroke.Color = properties.Color
                stroke.Thickness = properties.Thickness
                stroke.Transparency = 1 - properties.Transparency
            end
        end
        
        local oldNewindex = mt.__newindex
        mt.__newindex = function(t, k, v)
            oldNewindex(t, k, v)
            if k == "Size" or k == "Position" or k == "Filled" or k == "Thickness" or k == "Color" or k == "Transparency" then
                updateSquare()
            end
        end
        
    elseif drawingType == "Circle" then
        local stroke = Instance.new("UIStroke")
        stroke.Parent = drawingObj
        stroke.Thickness = 1
        
        local corner = Instance.new("UICorner")
        corner.CornerRadius = UDim.new(1, 0)
        corner.Parent = drawingObj
        
        properties.Radius = 50
        properties.Position = Vector2.zero
        properties.Filled = false
        properties.Thickness = 1
        properties.NumSides = 64
        
        local updateCircle = function()
            if removed then return end
            
            local diameter = properties.Radius * 2
            drawingObj.Size = UDim2.fromOffset(diameter, diameter)
            drawingObj.Position = UDim2.fromOffset(properties.Position.X - properties.Radius, properties.Position.Y - properties.Radius)
            
            if properties.Filled then
                drawingObj.BackgroundTransparency = 1 - properties.Transparency
                drawingObj.BackgroundColor3 = properties.Color
                stroke.Enabled = false
            else
                drawingObj.BackgroundTransparency = 1
                stroke.Enabled = true
                stroke.Color = properties.Color
                stroke.Thickness = properties.Thickness
                stroke.Transparency = 1 - properties.Transparency
            end
        end
        
        local oldNewindex = mt.__newindex
        mt.__newindex = function(t, k, v)
            oldNewindex(t, k, v)
            if k == "Radius" or k == "Position" or k == "Filled" or k == "Thickness" or k == "Color" or k == "Transparency" then
                updateCircle()
            end
        end
        
    elseif drawingType == "Triangle" then
        drawingObj:Destroy()
        
        drawingObj = Instance.new("Frame")
        drawingObj.BackgroundTransparency = 1
        drawingObj.BorderSizePixel = 0
        drawingObj.Size = UDim2.fromOffset(100, 100)
        drawingObj.Parent = UI
        
        local point1Frame = Instance.new("Frame")
        point1Frame.AnchorPoint = Vector2.new(0.5, 0.5)
        point1Frame.BackgroundColor3 = Color3.new(1, 1, 1)
        point1Frame.BorderSizePixel = 0
        point1Frame.Parent = drawingObj
        
        local point2Frame = Instance.new("Frame")
        point2Frame.AnchorPoint = Vector2.new(0.5, 0.5)
        point2Frame.BackgroundColor3 = Color3.new(1, 1, 1)
        point2Frame.BorderSizePixel = 0
        point2Frame.Parent = drawingObj
        
        local point3Frame = Instance.new("Frame")
        point3Frame.AnchorPoint = Vector2.new(0.5, 0.5)
        point3Frame.BackgroundColor3 = Color3.new(1, 1, 1)
        point3Frame.BorderSizePixel = 0
        point3Frame.Parent = drawingObj
        
        properties.PointA = Vector2.zero
        properties.PointB = Vector2.new(50, 100)
        properties.PointC = Vector2.new(100, 0)
        properties.Filled = false
        properties.Thickness = 1
        
        local updateTriangle = function()
            if removed then return end
            
            local pA = properties.PointA
            local pB = properties.PointB
            local pC = properties.PointC
            
            local minX = math.min(pA.X, pB.X, pC.X)
            local minY = math.min(pA.Y, pB.Y, pC.Y)
            local maxX = math.max(pA.X, pB.X, pC.X)
            local maxY = math.max(pA.Y, pB.Y, pC.Y)
            
            drawingObj.Position = UDim2.fromOffset(minX, minY)
            drawingObj.Size = UDim2.fromOffset(maxX - minX, maxY - minY)
            
            local function drawLine(frame, p1, p2)
                local dx = p2.X - p1.X
                local dy = p2.Y - p1.Y
                local length = math.sqrt(dx * dx + dy * dy)
                
                frame.Size = UDim2.fromOffset(length, properties.Thickness)
                frame.Position = UDim2.fromOffset((p1.X + p2.X) / 2 - minX, (p1.Y + p2.Y) / 2 - minY)
                frame.Rotation = math.deg(math.atan2(dy, dx))
                frame.BackgroundColor3 = properties.Color
                frame.BackgroundTransparency = 1 - properties.Transparency
            end
            
            if properties.Filled then
                point1Frame.Visible = false
                point2Frame.Visible = false
                point3Frame.Visible = false
                drawingObj.BackgroundColor3 = properties.Color
                drawingObj.BackgroundTransparency = 1 - properties.Transparency
            else
                point1Frame.Visible = true
                point2Frame.Visible = true
                point3Frame.Visible = true
                drawingObj.BackgroundTransparency = 1
                
                drawLine(point1Frame, pA, pB)
                drawLine(point2Frame, pB, pC)
                drawLine(point3Frame, pC, pA)
            end
        end
        
        local oldNewindex = mt.__newindex
        mt.__newindex = function(t, k, v)
            oldNewindex(t, k, v)
            if k == "PointA" or k == "PointB" or k == "PointC" or k == "Filled" or k == "Thickness" or k == "Color" or k == "Transparency" then
                updateTriangle()
            end
        end
        
    elseif drawingType == "Quad" then
        drawingObj:Destroy()
        
        drawingObj = Instance.new("Frame")
        drawingObj.BackgroundTransparency = 1
        drawingObj.BorderSizePixel = 0
        drawingObj.Size = UDim2.fromOffset(100, 100)
        drawingObj.Parent = UI
        
        local line1 = Instance.new("Frame")
        line1.AnchorPoint = Vector2.new(0.5, 0.5)
        line1.BackgroundColor3 = Color3.new(1, 1, 1)
        line1.BorderSizePixel = 0
        line1.Parent = drawingObj
        
        local line2 = Instance.new("Frame")
        line2.AnchorPoint = Vector2.new(0.5, 0.5)
        line2.BackgroundColor3 = Color3.new(1, 1, 1)
        line2.BorderSizePixel = 0
        line2.Parent = drawingObj
        
        local line3 = Instance.new("Frame")
        line3.AnchorPoint = Vector2.new(0.5, 0.5)
        line3.BackgroundColor3 = Color3.new(1, 1, 1)
        line3.BorderSizePixel = 0
        line3.Parent = drawingObj
        
        local line4 = Instance.new("Frame")
        line4.AnchorPoint = Vector2.new(0.5, 0.5)
        line4.BackgroundColor3 = Color3.new(1, 1, 1)
        line4.BorderSizePixel = 0
        line4.Parent = drawingObj
        
        properties.PointA = Vector2.zero
        properties.PointB = Vector2.new(100, 0)
        properties.PointC = Vector2.new(100, 100)
        properties.PointD = Vector2.new(0, 100)
        properties.Filled = false
        properties.Thickness = 1
        
        local updateQuad = function()
            if removed then return end
            
            local pA = properties.PointA
            local pB = properties.PointB
            local pC = properties.PointC
            local pD = properties.PointD
            
            local minX = math.min(pA.X, pB.X, pC.X, pD.X)
            local minY = math.min(pA.Y, pB.Y, pC.Y, pD.Y)
            local maxX = math.max(pA.X, pB.X, pC.X, pD.X)
            local maxY = math.max(pA.Y, pB.Y, pC.Y, pD.Y)
            
            drawingObj.Position = UDim2.fromOffset(minX, minY)
            drawingObj.Size = UDim2.fromOffset(maxX - minX, maxY - minY)
            
            local function drawLine(frame, p1, p2)
                local dx = p2.X - p1.X
                local dy = p2.Y - p1.Y
                local length = math.sqrt(dx * dx + dy * dy)
                
                frame.Size = UDim2.fromOffset(length, properties.Thickness)
                frame.Position = UDim2.fromOffset((p1.X + p2.X) / 2 - minX, (p1.Y + p2.Y) / 2 - minY)
                frame.Rotation = math.deg(math.atan2(dy, dx))
                frame.BackgroundColor3 = properties.Color
                frame.BackgroundTransparency = 1 - properties.Transparency
            end
            
            if properties.Filled then
                line1.Visible = false
                line2.Visible = false
                line3.Visible = false
                line4.Visible = false
                drawingObj.BackgroundColor3 = properties.Color
                drawingObj.BackgroundTransparency = 1 - properties.Transparency
            else
                line1.Visible = true
                line2.Visible = true
                line3.Visible = true
                line4.Visible = true
                drawingObj.BackgroundTransparency = 1
                
                drawLine(line1, pA, pB)
                drawLine(line2, pB, pC)
                drawLine(line3, pC, pD)
                drawLine(line4, pD, pA)
            end
        end
        
        local oldNewindex = mt.__newindex
        mt.__newindex = function(t, k, v)
            oldNewindex(t, k, v)
            if k == "PointA" or k == "PointB" or k == "PointC" or k == "PointD" or k == "Filled" or k == "Thickness" or k == "Color" or k == "Transparency" then
                updateQuad()
            end
        end
        
    elseif drawingType == "Text" then
        drawingObj:Destroy()
        
        drawingObj = Instance.new("TextLabel")
        drawingObj.BackgroundTransparency = 1
        drawingObj.BorderSizePixel = 0
        drawingObj.TextColor3 = Color3.new(1, 1, 1)
        drawingObj.TextSize = 13
        drawingObj.Font = Enum.Font.Code
        drawingObj.Text = ""
        drawingObj.AutomaticSize = Enum.AutomaticSize.XY
        drawingObj.Parent = UI
        
        properties.Text = ""
        properties.Size = 13
        properties.Center = false
        properties.Outline = false
        properties.OutlineColor = Color3.new(0, 0, 0)
        properties.Position = Vector2.zero
        properties.Font = 2
        properties.TextBounds = Vector2.zero
        
        local updateText = function()
            if removed then return end
            
            drawingObj.Text = tostring(properties.Text)
            drawingObj.TextSize = properties.Size
            drawingObj.Position = UDim2.fromOffset(properties.Position.X, properties.Position.Y)
            drawingObj.TextColor3 = properties.Color
            drawingObj.TextTransparency = 1 - properties.Transparency
            drawingObj.Font = Fonts[properties.Font] or Enum.Font.Code
            
            if properties.Center then
                drawingObj.TextXAlignment = Enum.TextXAlignment.Center
                drawingObj.TextYAlignment = Enum.TextYAlignment.Center
            else
                drawingObj.TextXAlignment = Enum.TextXAlignment.Left
                drawingObj.TextYAlignment = Enum.TextYAlignment.Top
            end
            
            if properties.Outline then
                drawingObj.TextStrokeTransparency = 0
                drawingObj.TextStrokeColor3 = properties.OutlineColor
            else
                drawingObj.TextStrokeTransparency = 1
            end
            
            game:GetService("RunService").RenderStepped:Wait()
            properties.TextBounds = drawingObj.TextBounds
        end
        
        local oldNewindex = mt.__newindex
        mt.__newindex = function(t, k, v)
            oldNewindex(t, k, v)
            if k ~= "TextBounds" then
                task.spawn(updateText)
            end
        end
        
    elseif drawingType == "Image" then
        drawingObj:Destroy()
        
        drawingObj = Instance.new("ImageLabel")
        drawingObj.BackgroundTransparency = 1
        drawingObj.BorderSizePixel = 0
        drawingObj.Parent = UI
        
        properties.Data = ""
        properties.Size = Vector2.zero
        properties.Position = Vector2.zero
        properties.Rounding = 0
        
        local updateImage = function()
            if removed then return end
            
            drawingObj.Image = properties.Data
            drawingObj.Size = UDim2.fromOffset(properties.Size.X, properties.Size.Y)
            drawingObj.Position = UDim2.fromOffset(properties.Position.X, properties.Position.Y)
            drawingObj.ImageTransparency = 1 - properties.Transparency
            drawingObj.ImageColor3 = properties.Color
        end
        
        local oldNewindex = mt.__newindex
        mt.__newindex = function(t, k, v)
            oldNewindex(t, k, v)
            if k == "Data" or k == "Size" or k == "Position" or k == "Transparency" or k == "Color" then
                updateImage()
            end
        end
    end
    
    return self
end

Xeno.Drawing = Drawing

Xeno.isrenderobj = function(obj)
    if type(obj) ~= "userdata" then
        return false
    end
    
    local success, exists = pcall(function()
        return obj.__OBJECT_EXISTS
    end)
    
    return success and exists == true
end

Xeno.cleardrawcache = function()
    for i = #DrawingCache, 1, -1 do
        local data = DrawingCache[i]
        if data and data.proxy then
            pcall(function()
                data.proxy:Remove()
            end)
        end
    end
    
    DrawingCache = {}
    DrawingObjects = {}
end

Xeno.getrenderproperty = function(obj, prop)
    if not Xeno.isrenderobj(obj) then
        return nil
    end
    return obj[prop]
end

Xeno.setrenderproperty = function(obj, prop, value)
    if not Xeno.isrenderobj(obj) then
        return
    end
    obj[prop] = value
end


function Xeno.getproperties(instance)
	assert(typeof(instance) == "Instance", "invalid argument #1 to 'getproperties' (Instance expected, got " .. typeof(instance) .. ") ", 2)

	local objectValue = Instance.new("ObjectValue", objectPointerContainer)
	objectValue.Name = nextBridgeId()
	objectValue.Value = instance

	local result = Bridge:InternalRequest({
		['c'] = "prp",
		['cn'] = objectValue.Name,
		['pid'] = tostring(ProcessID)
	})

	objectValue:Destroy()

	local properties, filtered = rawHttpJSONDecode(HttpService, result), {}
	for _, propertyName in next, properties do
		local property, wasHidden = Xeno.gethiddenproperty(instance, propertyName)
		if not wasHidden then
			filtered[propertyName] = property
		end
	end

	return filtered
end

function Xeno.gethiddenproperties(instance)
	assert(typeof(instance) == "Instance", "invalid argument #1 to 'getproperties' (Instance expected, got " .. typeof(instance) .. ") ", 2)

	local objectValue = Instance.new("ObjectValue", objectPointerContainer)
	objectValue.Name = nextBridgeId()
	objectValue.Value = instance

	local result = Bridge:InternalRequest({
		['c'] = "prp",
		['cn'] = objectValue.Name,
		['pid'] = tostring(ProcessID)
	})

	objectValue:Destroy()

	local properties, filtered = rawHttpJSONDecode(HttpService, result), {}
	for _, propertyName in next, properties do
		local property, wasHidden = Xeno.gethiddenproperty(instance, propertyName)
		if wasHidden then
			filtered[propertyName] = property
		end
	end

	return filtered
end

local _saveinstance = nil
function Xeno.saveinstance(options)
	options = options or {}
	assert(type(options) == "table", "invalid argument #1 to 'saveinstance' (table expected, got " .. type(options) .. ") ", 2)
	print("saveinstance Powered by UniversalSynSaveInstance | AGPL-3.0 license")
	_saveinstance = _saveinstance or Xeno.loadstring(Xeno.HttpGet("https://raw.githubusercontent.com/luau/SynSaveInstance/main/saveinstance.luau", true), "saveinstance")()
	return _saveinstance(options)
end
Xeno.savegame = Xeno.saveinstance

function Xeno.getexecutorname()
	return Xeno.about._name
end
function Xeno.getexecutorversion()
	return Xeno.about._version
end

function Xeno.identifyexecutor()
	return Xeno.getexecutorname(), Xeno.getexecutorversion()
end
Xeno.whatexecutor = Xeno.identifyexecutor

function Xeno.get_hwid()
	return hwid
end
Xeno.gethwid = Xeno.get_hwid

function Xeno.getscriptbytecode(script_instance)
	assert(typeof(script_instance) == "Instance", "invalid argument #1 to 'getscriptbytecode' (Instance expected, got " .. typeof(script_instance) .. ") ", 2)
	local class_name = script_instance.ClassName
	assert(class_name == "LocalScript" or class_name == "ModuleScript" or class_name == "Script",
		"getscriptbytecode: expected LocalScript, ModuleScript, or Script")
	local id = nextBridgeId()
	Xeno.bytecode_pending[id] = script_instance
	local ok, result = pcall(miscRequest, "getscriptbytecode", id .. "\n" .. class_name)
	Xeno.bytecode_pending[id] = nil
	if not ok then
		error(string.format("getscriptbytecode(%s %q): %s", class_name, script_instance.Name, tostring(result)), 2)
	end
	if type(result) ~= "string" or #result == 0 then
		return nil
	end
	return result
end
Xeno.dumpstring = Xeno.getscriptbytecode



local last_call = 0
local function konst_call(konstantType: string, scriptPath: Script | ModuleScript | LocalScript): string
	local success: boolean, bytecode: string = pcall(Xeno.getscriptbytecode, scriptPath)

	if (not success) then
		return `-- Failed to get script bytecode, error:\n\n--[[\n{bytecode}\n--]]`
	end

	local time_elapsed = os.clock() - last_call
	if time_elapsed <= .5 then
		task.wait(.5 - time_elapsed)
	end
	local httpResult = Xeno.request({
		Url = "http://api.plusgiant5.com" .. konstantType,
		Body = bytecode,
		Method = "POST",
		Headers = {
			["Content-Type"] = "text/plain"
		},
	})
	last_call = os.clock()

	if (httpResult.StatusCode ~= 200) then
		return `-- Error occured while requesting the API, error:\n\n--[[\n{httpResult.Body}\n--]]`
	else
		return httpResult.Body
	end
end

function Xeno.Decompile(script_instance)
	if typeof(script_instance) ~= "Instance" then
		return "-- invalid argument #1 to 'Decompile' (Instance expected, got " .. typeof(script_instance) .. ")"
	end
	if script_instance.ClassName ~= "LocalScript" and script_instance.ClassName ~= "ModuleScript" then
		return "-- Only LocalScript and ModuleScript is supported but got \"" .. script_instance.ClassName .. "\""
	end
	return tostring(konst_call("/konstant/decompile", script_instance)):gsub("\t", "    ")
end
Xeno.decompile = Xeno.Decompile


function Xeno.__Disassemble(script_instance)
	if typeof(script_instance) ~= "Instance" then
		return "-- invalid argument #1 to 'disassemble' (Instance expected, got " .. typeof(script_instance) .. ")"
	end
	if script_instance.ClassName ~= "LocalScript" and script_instance.ClassName ~= "ModuleScript" then
		return "-- Only LocalScript and ModuleScript is supported but got \"" .. script_instance.ClassName .. "\""
	end
	return tostring(konst_call("/konstant/disassemble", script_instance)):gsub("\t", "    ")
end
Xeno.__disassemble = Xeno.__Disassemble

function Xeno.queue_on_teleport(source)
	assert(type(source) == "string", "invalid argument #1 to 'queue_on_teleport' (string expected, got " .. type(source) .. ") ", 2)
	return Bridge:queue_on_teleport("s", source)
end
Xeno.queueonteleport = Xeno.queue_on_teleport

function Xeno.setclipboard(content)
	assert(type(content) == "string", "invalid argument #1 to 'setclipboard' (string expected, got " .. type(content) .. ") ", 2)
	return Bridge:setclipboard(content)
end
Xeno.toclipboard = Xeno.setclipboard

function Xeno.rconsoleclear()
	return Bridge:rconsole("cls")
end
Xeno.consoleclear = Xeno.rconsoleclear

function Xeno.rconsolecreate()
	return Bridge:rconsole("crt")
end
Xeno.consolecreate = Xeno.rconsolecreate

function Xeno.rconsoledestroy()
	return Bridge:rconsole("dst")
end
Xeno.consoledestroy = Xeno.rconsoledestroy

function Xeno.rconsoleprint(...)
	local text = ""
	for _, v in {...} do
		text = text .. tostring(v) .. " "
	end
	return Bridge:rconsole("prt", "[-] " .. text)
end
Xeno.consoleprint = Xeno.rconsoleprint

function Xeno.rconsoleinfo(...)
	local text = ""
	for _, v in {...} do
		text = text .. tostring(v) .. " "
	end
	return Bridge:rconsole("prt", "[i] " .. text)
end
Xeno.consoleinfo = Xeno.rconsoleinfo

function Xeno.rconsolewarn(...)
	local text = ""
	for _, v in {...} do
		text = text .. tostring(v) .. " "
	end
	return Bridge:rconsole("prt", "[!] " .. text)
end
Xeno.consolewarn = Xeno.rconsolewarn

function Xeno.rconsolesettitle(text)
	assert(type(text) == "string", "invalid argument #1 to 'rconsolesettitle' (string expected, got " .. type(text) .. ") ", 2)
	return Bridge:rconsole("ttl", text)
end
Xeno.rconsolename = Xeno.rconsolesettitle
Xeno.consolesettitle = Xeno.rconsolesettitle
Xeno.consolename = Xeno.rconsolesettitle

function Xeno.clonefunction(func)
	assert(type(func) == "function", "invalid argument #1 to 'clonefunction' (function expected, got " .. type(func) .. ") ", 2)
	local a = func
	local b = xpcall(setfenv, function(x, y)
		return x, y
	end, func, getfenv(func))
	if b then
		return function(...)
			return a(...)
		end
	end
	return coroutine.wrap(function(...)
		while true do
			a = coroutine.yield(a(...))
		end
	end)
end

function Xeno.islclosure(func)
	assert(type(func) == "function", "invalid argument #1 to 'islclosure' (function expected, got " .. type(func) .. ") ", 2)
	return not ncMeta[func] and debug.info(func, "s") ~= "[C]"
end
function Xeno.iscclosure(func)
	assert(type(func) == "function", "invalid argument #1 to 'iscclosure' (function expected, got " .. type(func) .. ") ", 2)
	return ncMeta[func] ~= nil or debug.info(func, "s") == "[C]"
end
function Xeno.newlclosure(func)
	assert(type(func) == "function", "invalid argument #1 to 'newlclosure' (function expected, got " .. type(func) .. ") ", 2)
	return function(...)
		return func(...)
	end
end
function Xeno.newcclosure(func, name)
	assert(type(func) == "function", "invalid argument #1 to 'newcclosure' (function expected, got " .. type(func) .. ") ", 2)
	if ncMeta[func] then
		return func
	end
	local record = { target = func, name = type(name) == "string" and name or "" }
	local wrapper = nc_template()
	setfenv(wrapper, {
		getfenv = rawGetfenv,
		__xeno_nc = nc_dispatch(record),
	})
	ncMeta[wrapper] = record
	executorClosures[wrapper] = true
	return wrapper
end


function Xeno.setsimulationradius(newRadius, newMaxRadius)
	newRadius = tonumber(newRadius)
	newMaxRadius = tonumber(newMaxRadius) or newRadius
	assert(type(newRadius) == "number", "invalid argument #1 to 'setsimulationradius' (number expected, got " .. type(newRadius) .. ") ", 2)

	local lp = game:FindService("Players").LocalPlayer
	if lp then
		lp.SimulationRadius = newRadius
		lp.MaximumSimulationRadius = newMaxRadius or newRadius
	end
end






Xeno.rawmt_pending = {}
Xeno.readonly_pending = {}
Xeno.readonly_freeze_pending = {}
Xeno.rawmt_set_pending = {}
Xeno.debug_pending = {}
Xeno.identity_pending = {}
Xeno.cache_pending = {}
Xeno.connections_pending = {}
Xeno.click_pending = {}
Xeno.replicate_pending = {}
Xeno.cache_ref = {}
Xeno.nilinstances_buffer = table.create(32768, false)
Xeno.renv_ref = {}
Xeno.namecall_pending = {}
Xeno.thread_script_pending = {}
Xeno.senv_pending = {}
Xeno.gc_pending = {}
Xeno.script_closure_pending = {}
Xeno.loadstring_pending = {}
Xeno.bytecode_pending = {}
Xeno.upvalue_pending = {}
Xeno.constants_pending = {}
Xeno.slot_pending = {}
Xeno.proto_pending = {}
Xeno.hook_pending = {}
Xeno.restore_pending = {}
Xeno.hash_pending = {}
Xeno.callback_pending = {}
Xeno.scriptable_pending = {}
Xeno.runningscripts_pending = {}






local threadScriptCache = setmetatable({}, { __mode = "k" })
local threadScriptNone = {}



local miscBridgeRoot = {
	rawmt_pending = Xeno.rawmt_pending,
	readonly_pending = Xeno.readonly_pending,
	readonly_freeze_pending = Xeno.readonly_freeze_pending,
	rawmt_set_pending = Xeno.rawmt_set_pending,
	debug_pending = Xeno.debug_pending,
	identity_pending = Xeno.identity_pending,
	cache_pending = Xeno.cache_pending,
	connections_pending = Xeno.connections_pending,
	click_pending = Xeno.click_pending,
	replicate_pending = Xeno.replicate_pending,
	cache_ref = Xeno.cache_ref,
	nilinstances_ref = Xeno.nilinstances_buffer,
	nilinstances_anchor = game,
	namecall_pending = Xeno.namecall_pending,
	thread_script_pending = Xeno.thread_script_pending,
	senv_pending = Xeno.senv_pending,
	gc_pending = Xeno.gc_pending,
	script_closure_pending = Xeno.script_closure_pending,
	loadstring_pending = Xeno.loadstring_pending,
	bytecode_pending = Xeno.bytecode_pending,
	upvalue_pending = Xeno.upvalue_pending,
	constants_pending = Xeno.constants_pending,
	slot_pending = Xeno.slot_pending,
	proto_pending = Xeno.proto_pending,
	hook_pending = Xeno.hook_pending,
	restore_pending = Xeno.restore_pending,
	hash_pending = Xeno.hash_pending,
	callback_pending = Xeno.callback_pending,
	scriptable_pending = Xeno.scriptable_pending,
	runningscripts_pending = Xeno.runningscripts_pending,
	registry_ref = {},
	renv_ref = Xeno.renv_ref,
	readonly_probe = { writable = {}, frozen = table.freeze({}) },
}
Xeno.__misc_bridge = miscBridgeRoot
pcall(rawset, getfenv(0), "__xeno_misc", miscBridgeRoot)





miscRequest = function(operation, payload)
	return Bridge:InternalRequest({
		['c'] = "misc",
		['op'] = operation,
		['p'] = payload,
		['pid'] = tostring(ProcessID),
	})
end

Xeno.nilinstances_request = {
	['c'] = "misc",
	['op'] = "getnilinstances",
	['p'] = "",
	['pid'] = tostring(ProcessID),
}
local NILINSTANCE_LEASE = "00000000-0000-0000-0000-000000000001"




local function requestMiscAsync(operation, id, request)
	if coroutine.isyieldable() then
		local ok, err = pcall(miscRequest, operation, id)
		if not ok then
			request.queued = 1
			request.message = tostring(err)
		end
		return ok
	end
	if type(rawHttpRequestInternal) ~= "function" then
		local okRequest, requestFn = pcall(function() return HttpService.RequestInternal end)
		if okRequest and type(requestFn) == "function" then
			rawHttpRequestInternal = requestFn
		end
	end
	if type(rawHttpRequestInternal) ~= "function" then
		request.queued = 1
		return false
	end
	local body = '{"c":"misc","op":"' .. operation .. '","p":"' .. id .. '","pid":"' .. tostring(ProcessID) .. '"}'
	local ok, handle = pcall(rawHttpRequestInternal, HttpService, {
		Url = Bridge.serverUrl .. "/send",
		Body = body,
		Method = "POST",
		Headers = { ["Content-Type"] = "application/json" },
	})
	if not ok or not handle then
		request.queued = 1
		return false
	end
	if type(rawHttpStart) ~= "function" then
		local okStart, startFn = pcall(function() return handle.Start end)
		if okStart and type(startFn) == "function" then
			rawHttpStart = startFn
		end
	end
	if type(rawHttpStart) ~= "function" then
		request.queued = 1
		return false
	end
	local fired = pcall(rawHttpStart, handle, function() end)
	if not fired then
		request.queued = 1
	end
	return fired
end

local function awaitMiscRequest(entry, budget)
	local spinning = false
	local deadline = 0
	local expires = os.clock() + (budget or 5)
	while true do
		local status = entry.status
		if status ~= 0 and status ~= 3 then
			return true
		end
		if spinning then
			if os.clock() > deadline then
				return false
			end
		elseif os.clock() >= expires then
			return false
		else
			if not pcall(task.wait) then
				spinning = true
				deadline = os.clock() + 0.25
			end
		end
	end
end

function Xeno.mark_thread()
	local thread = coroutine.running()
	if thread ~= nil then
		executorThreads[thread] = true
	end
end

function Xeno.getscriptfromthread(thread)
	assert(type(thread) == "thread", "getscriptfromthread: thread expected")
	local cached = threadScriptCache[thread]
	if cached ~= nil then
		if cached == threadScriptNone then
			return nil
		end
		return cached
	end
	local id = nextBridgeId()
	local request = {
		thread = thread,
		loader = coroutine.create(function() end),
		result = game,
		status = 0,
		count = 0,
	}
	Xeno.thread_script_pending[id] = request
	local operation = coroutine.isyieldable() and "getscriptfromthread" or "getscriptfromthread_async"
	requestMiscAsync(operation, id, request)
	local finished = awaitMiscRequest(request, 5)
	Xeno.thread_script_pending[id] = nil
	if not finished then
		return nil
	end
	if request.status == 1 then
		if request.count == 1 then
			threadScriptCache[thread] = request.result
			return request.result
		end
		threadScriptCache[thread] = threadScriptNone
	end
	return nil
end

function Xeno.getcallingscript()
	local thread = coroutine.running()
	if thread == nil then
		return nil
	end
	local cached = threadScriptCache[thread]
	if cached ~= nil and cached ~= threadScriptNone then
		return cached
	end
	local ok, caller = pcall(Xeno.checkcaller)
	if not ok or caller then
		return nil
	end
	local fetched, script = pcall(Xeno.getscriptfromthread, thread)
	if fetched then
		return script
	end
	return nil
end

local namecallSequence = 0
function Xeno.getnamecallmethod()
	local thread = coroutine.running()
	if thread == nil or thread == identityWorker then
		return nil
	end

	local cached = rawget(cachedMethods, thread)
	if cached ~= nil then
		rawset(cachedMethods, thread, nil)
		return cached
	end

	namecallSequence += 1
	local id = nextBridgeId()
	local buffer = table.create(256, false)
	local request = {
		thread = thread,
		result = buffer,
		status = 0,
		count = 0,
	}
	Xeno.namecall_pending[id] = request
	local ok, body
	if coroutine.isyieldable() then
		ok, body = pcall(enqueueMiscRequest, "namecall_method", id, 30)
	else
		local fired, reason = pcall(requestMiscAsync, "namecall_method_async", id, request)
		if not fired then
			ok, body = false, reason
		elseif awaitMiscRequest(request, 5) and request.status == 1 then
			ok, body = true, tostring(request.count)
		else
			request.retiring = true
			task.spawn(function()
				while request.status == 0 or request.status == 3 do
					task.wait()
				end
				Xeno.namecall_pending[id] = nil
			end)
			ok, body = false, "getnamecallmethod: native read did not finish"
		end
	end
	if not request.retiring then
		Xeno.namecall_pending[id] = nil
	end
	if not ok then
		error(body, 2)
	end

	local length = tonumber(body)
	if not length or length <= 0 or length > 256 or length % 1 ~= 0 then
		return nil
	end
	local characters = table.create(length)
	for index = 1, length do
		characters[index] = buffer[index]
	end
	local charOk, result = pcall(string.char, table.unpack(characters))
	if charOk then
		return result
	end
	return nil
end

function Xeno.setnamecallmethod(method)
	assert(type(method) == "string", "invalid argument #1 to 'setnamecallmethod' (string expected, got " .. type(method) .. ")")
	rawset(cachedMethods, coroutine.running(), method)
end

function Xeno.isreadonly(t)
	assert(type(t) == "table", "isreadonly: table expected")
	return table.isfrozen(t)
end



function Xeno.setreadonly(t, value)
	assert(type(t) == "table", "setreadonly: table expected")
	assert(type(value) == "boolean", "setreadonly: boolean expected")

	local id = nextBridgeId()
	Xeno.readonly_pending[id] = t
	local ok, result = pcall(miscRequest, "setreadonly", id .. "\n" .. (value and "1" or "0"))
	Xeno.readonly_pending[id] = nil

	if not ok then
		error(result, 2)
	end
	assert(result == "1", "invalid bridge response")
end



function Xeno.getreg()
	local ok, result = pcall(miscRequest, "getreg", "")
	if not ok then
		error(result, 2)
	end
	if result ~= "1" then
		error("getreg: invalid bridge response", 2)
	end
	return Xeno.__misc_bridge.registry_ref
end







local identityQueue = {}
enqueueMiscRequest = function(operation, payload, budget)
	if coroutine.running() == identityWorker then
		error(operation .. ": cannot be requested from the bridge worker", 3)
	end
	local request = { operation = operation, payload = payload, done = false }
	table.insert(identityQueue, request)
	local deadline = os.clock() + (budget or 125) + 5
	while not request.done and os.clock() < deadline do
		task.wait()
	end
	if not request.done then
		error(operation .. ": request timed out", 3)
	end
	if not request.ok then
		error(request.result, 3)
	end
	return request.result
end

task.spawn(function()
	identityWorker = coroutine.running()
	if identityWorker ~= nil then
		executorThreads[identityWorker] = true
	end
	while true do
		local request = table.remove(identityQueue, 1)
		if request then
			request.ok, request.result = pcall(miscRequest, request.operation, request.payload)
			request.done = true
		else
			task.wait()
		end
	end
end)

local function identityRequest(operation, identity)
	local id = nextBridgeId()
	Xeno.identity_pending[id] = { thread = coroutine.running() }
	local payload = identity == nil and id or (id .. "\n" .. tostring(identity))
	local ok, result = pcall(enqueueMiscRequest, operation, payload)
	Xeno.identity_pending[id] = nil
	if not ok then
		error(result, 3)
	end
	return result
end

function Xeno.getthreadidentity()
	return tonumber(identityRequest("getthreadidentity"))
end

function Xeno.setthreadidentity(identity)
	assert(type(identity) == "number", "setthreadidentity: expected a number")
	local value = identity
	if value ~= value or value >= 8 then
		value = 8
	elseif value <= 0 then
		value = 0
	else
		value = math.floor(value)
	end
	identityRequest("setthreadidentity", value)
end

Xeno.getthreadcontext = Xeno.getthreadidentity
Xeno.setthreadcontext = Xeno.setthreadidentity
Xeno.getidentity = Xeno.getthreadidentity
Xeno.setidentity = Xeno.setthreadidentity




local function lz4compress(data)
	assert(type(data) == "string" and #data <= 10 * 1024 * 1024, "expected string up to 10Mb")
	return miscRequest("lz4compress", Xeno.crypt.base64encode(data))
end

local function lz4decompress(data, size)
	assert(type(data) == "string", "expected string")
	assert(type(size) == "number" and size >= 0 and size <= 10 * 1024 * 1024 and size % 1 == 0, "expected uncompressed size up to 10 MiB")
	return miscRequest("lz4decompress", Xeno.crypt.base64encode(tostring(size) .. "\n" .. data))
end

Xeno.lz4compress = lz4compress
Xeno.lz4decompress = lz4decompress
Xeno.crypt.lz4compress = lz4compress
Xeno.crypt.lz4decompress = lz4decompress
Xeno.crypt.lz4 = { compress = lz4compress, decompress = lz4decompress }
Xeno.lz4 = Xeno.crypt.lz4


function Xeno.rconsoleinput(text)
	task.wait()
	return "N/A"
end
Xeno.consoleinput = Xeno.rconsoleinput

local function scriptableRequest(instance, mode, property, state)
	local id = nextBridgeId()
	Xeno.scriptable_pending[id] = { instance = instance }
	local payload = id .. "\n" .. mode .. "\n" .. property
	if state ~= nil then
		payload = payload .. "\n" .. (state and "1" or "0")
	end
	local ok, result = pcall(miscRequest, "scriptable", payload)
	Xeno.scriptable_pending[id] = nil
	if not ok then
		return false, false, result
	end
	return true, result == "1"
end

local function scriptableRead(instance, property)
	local ok, state = scriptableRequest(instance, "get", property)
	return ok and state or false
end

local function scriptableWrite(instance, property, state)
	local ok, previous = scriptableRequest(instance, "set", property, state and true or false)
	if not ok then
		return false
	end
	return previous
end

local function withScriptable(instance, property, action)
	if scriptableRead(instance, property) then
		return action()
	end
	local previous = scriptableWrite(instance, property, true)
	local ok, result = pcall(action)
	scriptableWrite(instance, property, previous)
	if not ok then
		error(result, 0)
	end
	return result
end

function Xeno.gethiddenproperty(instance, property)
	assert(typeof(instance) == "Instance", "invalid argument #1 to 'gethiddenproperty' (Instance expected, got " .. typeof(instance) .. ") ", 2)
	assert(type(property) == "string", "invalid argument #2 to 'gethiddenproperty' (string expected, got " .. type(property) .. ") ", 2)
	local reported_scriptable = scriptableRead(instance, property)
	local ok, result = pcall(withScriptable, instance, property, function()
		return instance[property]
	end)
	if not ok then
		return nil, not reported_scriptable
	end
	return result, not reported_scriptable
end

function Xeno.sethiddenproperty(instance, property, value)
	assert(typeof(instance) == "Instance", "invalid argument #1 to 'sethiddenproperty' (Instance expected, got " .. typeof(instance) .. ") ", 2)
	assert(type(property) == "string", "invalid argument #2 to 'sethiddenproperty' (string expected, got " .. type(property) .. ") ", 2)
	assert(value ~= nil, "missing argument #3 to 'sethiddenproperty'")
	local was_scriptable = scriptableRead(instance, property)
	withScriptable(instance, property, function()
		instance[property] = value
		return true
	end)
	return not was_scriptable
end

Xeno.gethiddenprop = Xeno.gethiddenproperty
Xeno.sethiddenprop = Xeno.sethiddenproperty
Xeno.get_hidden_property = Xeno.gethiddenproperty
Xeno.set_hidden_property = Xeno.sethiddenproperty
Xeno.gethproperty = Xeno.gethiddenproperty
Xeno.sethproperty = Xeno.sethiddenproperty

local renv = {
	print = print, warn = warn, error = error, assert = assert, collectgarbage = collectgarbage, require = require,
	select = select, tonumber = tonumber, tostring = tostring, type = type, xpcall = xpcall,
	pairs = pairs, next = next, ipairs = ipairs, newproxy = newproxy, rawequal = rawequal, rawget = rawget,
	rawset = rawset, rawlen = rawlen, gcinfo = gcinfo,

	coroutine = {
		create = coroutine.create, resume = coroutine.resume, running = coroutine.running,
		status = coroutine.status, wrap = coroutine.wrap, yield = coroutine.yield,
	},

	bit32 = {
		arshift = bit32.arshift, band = bit32.band, bnot = bit32.bnot, bor = bit32.bor, btest = bit32.btest,
		extract = bit32.extract, lshift = bit32.lshift, replace = bit32.replace, rshift = bit32.rshift, xor = bit32.xor,
	},

	math = {
		abs = math.abs, acos = math.acos, asin = math.asin, atan = math.atan, atan2 = math.atan2, ceil = math.ceil,
		cos = math.cos, cosh = math.cosh, deg = math.deg, exp = math.exp, floor = math.floor, fmod = math.fmod,
		frexp = math.frexp, ldexp = math.ldexp, log = math.log, log10 = math.log10, max = math.max, min = math.min,
		modf = math.modf, pow = math.pow, rad = math.rad, random = math.random, randomseed = math.randomseed,
		sin = math.sin, sinh = math.sinh, sqrt = math.sqrt, tan = math.tan, tanh = math.tanh
	},

	string = {
		byte = string.byte, char = string.char, find = string.find, format = string.format, gmatch = string.gmatch,
		gsub = string.gsub, len = string.len, lower = string.lower, match = string.match, pack = string.pack,
		packsize = string.packsize, rep = string.rep, reverse = string.reverse, sub = string.sub,
		unpack = string.unpack, upper = string.upper,
	},

	table = {
		concat = table.concat, insert = table.insert, pack = table.pack, remove = table.remove, sort = table.sort,
		unpack = table.unpack,
	},

	utf8 = {
		char = utf8.char, charpattern = utf8.charpattern, codepoint = utf8.codepoint, codes = utf8.codes,
		len = utf8.len, nfdnormalize = utf8.nfdnormalize, nfcnormalize = utf8.nfcnormalize,
	},

	os = {
		clock = os.clock, date = os.date, difftime = os.difftime, time = os.time,
	},

	delay = delay, elapsedTime = elapsedTime, spawn = spawn, tick = tick, time = time, typeof = typeof,
	UserSettings = UserSettings, version = version, wait = wait, _VERSION = _VERSION,

	task = {
		defer = task.defer, delay = task.delay, spawn = task.spawn, wait = task.wait,
	},

	debug = {
		traceback = debug.traceback, profilebegin = debug.profilebegin, profileend = debug.profileend,
	},

	game = _game, workspace = _workspace, Game = _game, Workspace = _workspace,

	getmetatable = getmetatable, setmetatable = setmetatable
}
table.freeze(renv)

local runtimeRenv = nil
function Xeno.getrenv()
	if runtimeRenv ~= nil then
		return runtimeRenv
	end
	local ok, result = pcall(miscRequest, "getrenv", "")
	if ok and result == "1" then
		local environment = Xeno.__misc_bridge.renv_ref
		if type(environment) == "table" and environment ~= Xeno.renv_ref then
			runtimeRenv = environment
			if not Xeno.__renvCountLogged then
				Xeno.__renvCountLogged = true
				local mainCount, mainGlobalCount = 0, 0
				for _ in pairs(environment) do mainCount += 1 end
				if type(environment._G) == "table" then for _ in pairs(environment._G) do mainGlobalCount += 1 end end
				local fenv0 = rawGetfenv(0)
				local execCount, execGlobalCount = 0, 0
				for _ in pairs(fenv0) do execCount += 1 end
				if type(fenv0._G) == "table" then for _ in pairs(fenv0._G) do execGlobalCount += 1 end end
				print("[RENVDBG] mainEnv=" .. mainCount .. " main_G=" .. mainGlobalCount ..
					" mainSameG=" .. tostring(environment._G == environment) ..
					" execEnv=" .. execCount .. " exec_G=" .. execGlobalCount ..
					" execSameG=" .. tostring(fenv0._G == fenv0))
			end
			return environment
		end
	end
	return rawGetfenv(0)
end

function Xeno.isexecutorclosure(func)
	assert(type(func) == "function", "invalid argument #1 to 'isexecutorclosure' (function expected, got " .. type(func) .. ") ", 2)
	for _, genv in Xeno.getgenv() do
		if genv == func then
			return true
		end
	end
	local function check(t)
		local isglobal = false
		for i, v in t do
			if type(v) == "table" then
				check(v)
			end
			if v == func then
				isglobal = true
			end
		end
		return isglobal
	end
	if check(Xeno.getgenv().getrenv()) then
		return false
	end
	return true
end
Xeno.checkclosure = Xeno.isexecutorclosure
Xeno.isourclosure = Xeno.isexecutorclosure

local windowActive = true
UserInputService.WindowFocused:Connect(function()
	windowActive = true
end)
UserInputService.WindowFocusReleased:Connect(function()
	windowActive = false
end)

function Xeno.isrbxactive()
	return windowActive
end
Xeno.isgameactive = Xeno.isrbxactive
Xeno.iswindowactive = Xeno.isrbxactive




local function cacheValues(instance)
	assert(typeof(instance) == "Instance", "cache: expected Instance")

	local id = nextBridgeId()
	local request = { instance = instance, key = {} }
	Xeno.cache_pending[id] = request
	local ok, result = pcall(miscRequest, "cache_prepare", id)
	Xeno.cache_pending[id] = nil
	if not ok then
		error(result, 3)
	end

	return Xeno.__misc_bridge.cache_ref, request.key
end



function Xeno.getinstances()
	local table_ref = select(1, cacheValues(game))
	local result = {}
	local seen = {}

	for _, instance in next, table_ref do
		if typeof(instance) == "Instance" and not seen[instance] then
			seen[instance] = true
			result[#result + 1] = instance
		end
	end

	if not seen[game] then
		result[#result + 1] = game
	end

	return result
end

local function is_core_script(instance)
	local ancestor = instance
	while ancestor ~= nil do
		local class_name = ancestor.ClassName
		if class_name == "CoreScript" or class_name == "CoreGui" or class_name == "CorePackages" then
			return true
		end
		ancestor = ancestor.Parent
	end
	return false
end

function Xeno.getscripts(include_core)
	assert(include_core == nil or type(include_core) == "boolean", "getscripts: boolean expected")
	local result = {}
	for _, instance in Xeno.getinstances() do
		local class_name = instance.ClassName
		local is_script = class_name == "LocalScript" or class_name == "ModuleScript" or class_name == "Script" or class_name == "CoreScript"
		if is_script and (include_core or not is_core_script(instance)) then
			result[#result + 1] = instance
		end
	end
	return result
end

function Xeno.getnilinstances()
	local buffer = Xeno.nilinstances_buffer
	local capacity = 32768
	local ok, body = pcall(Bridge.InternalRequest, Bridge, Xeno.nilinstances_request)
	if not ok then
		pcall(miscRequest, "gc_resume", NILINSTANCE_LEASE)
		error(body, 2)
	end
	local okClear, result = pcall(function()
		local count = tonumber(body)
		if not count or count < 0 or count > capacity or count % 1 ~= 0 then
			error("getnilinstances: invalid bridge response", 2)
		end
		local output = {}
		for index = 1, count do
			local instance = buffer[index]
			buffer[index] = false
			if instance.Parent == nil then
				output[#output + 1] = instance
			end
		end
		return output
	end)
	pcall(miscRequest, "gc_resume", NILINSTANCE_LEASE)
	if not okClear then
		error(result, 2)
	end
	return result
end

function Xeno.getrunningscripts()
	local capacity = 4096
	local buffer = table.create(capacity, false)
	local id = nextBridgeId()
	Xeno.runningscripts_pending[id] = { result = buffer }
	local ok, body = pcall(miscRequest, "getrunningscripts", id)
	Xeno.runningscripts_pending[id] = nil
	local scripts = {}
	local seen = {}
	local function add(instance)
		if instance and not seen[instance] then
			seen[instance] = true
			scripts[#scripts + 1] = instance
		end
	end
	if ok then
		local count = tonumber(body)
		if count and count >= 0 and count <= capacity and count % 1 == 0 then
			for index = 1, count do
				add(buffer[index])
				buffer[index] = false
			end
		end
	end
	for _, v in pairs(Xeno.getinstances()) do
		if (v:IsA("LocalScript") and v.Enabled) or
			(v:IsA("Script") and v.Enabled and v.RunContext == Enum.RunContext.Client) then
			add(v)
		end
	end
	return scripts
end

function Xeno.getloadedmodules()
	local modules = {}
	for _, v in pairs(Xeno.getinstances()) do
		if v:IsA("ModuleScript") then 
			table.insert(modules, v)
		end
	end
	return modules
end

function Xeno.checkcaller()
	local running = coroutine.running()
	if running ~= nil and executorThreads[running] then
		return true
	end
	local environment = getfenv(0)
	if environment == __xrenv or environment == sharedGlobals then
		return true
	end
	
	
	local origin
	for level = 2, 256 do
		local fn = debug.info(level, "f")
		if type(fn) ~= "function" then
			break
		end
		if debug.info(fn, "s") ~= "[C]" and not ncMeta[fn] then
			local ok, frameEnvironment = pcall(getfenv, fn)
			if ok then
				origin = frameEnvironment
			end
		end
	end
	return origin == __xrenv or origin == sharedGlobals
end

local senv_cache = setmetatable({}, { __mode = "k" })

function Xeno.getsenv(script_instance)
	assert(typeof(script_instance) == "Instance",
		"invalid argument #1 to 'getsenv' (Instance expected, got " .. typeof(script_instance) .. ")")
	local class_name = script_instance.ClassName
	assert(class_name == "LocalScript" or class_name == "Script" or class_name == "ModuleScript",
		"invalid argument #1 to 'getsenv' (LocalScript, Script, or ModuleScript expected, got " .. class_name .. ")")

	local cached = senv_cache[script_instance]
	if cached and not (script_instance:IsA("BaseScript") and script_instance.Enabled == false) then
		return cached
	end
	senv_cache[script_instance] = nil

	local id = nextBridgeId()
	local request = {
		script = script_instance,
		environment = {},
	}
	local lease_id = nextBridgeId()
	local pause_ok, pause_result = pcall(enqueueMiscRequest, "gc_pause", lease_id)
	if not pause_ok or pause_result ~= "1" then
		error(pause_ok and "getsenv: could not pause garbage collection" or pause_result, 2)
	end
	Xeno.senv_pending[id] = request
	local ok, result = pcall(enqueueMiscRequest, "getsenv", id)
	local environment = request.environment
	if ok and result == "1" and type(environment) == "table" then
		senv_cache[script_instance] = environment
	end
	Xeno.senv_pending[id] = nil
	local thaw_ok, thaw_result = pcall(enqueueMiscRequest, "gc_resume", lease_id)
	if not thaw_ok or thaw_result ~= "1" then
		error(thaw_ok and "getsenv: could not resume garbage collection" or thaw_result, 2)
	end

	if not ok then
		error(result, 2)
	end
	if result ~= "1" then
		error("getsenv: the script is not currently running", 2)
	end
	if type(environment) ~= "table" then
		error("getsenv: the script environment could not be delivered", 2)
	end
	return environment
end

local sha384_k_hi = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
    0xca273ece, 0xd186b8c7, 0xeada7dd6, 0xf57d4f7f, 0x06f067aa, 0x0a637dc5, 0x113f9804, 0x1b710b35,
    0x28db77f5, 0x32caab7b, 0x3c9ebe0a, 0x431d67c4, 0x4cc5d4be, 0x597f299c, 0x5fcb6fab, 0x6c44198c,
}
local sha384_k_lo = {
    0xd728ae22, 0x23ef65cd, 0xec4d3b2f, 0x8189dbbc, 0xf348b538, 0xb605d019, 0xaf194f9b, 0xda6d8118,
    0xa3030242, 0x45706fbe, 0x4ee4b28c, 0xd5ffb4e2, 0xf27b896f, 0x3b1696b1, 0x25c71235, 0xcf692694,
    0x9ef14ad2, 0x384f25e3, 0x8b8cd5b5, 0x77ac9c65, 0x592b0275, 0x6ea6e483, 0xbd41fbd4, 0x831153b5,
    0xee66dfab, 0x2db43210, 0x98fb213f, 0xbeef0ee4, 0x3da88fc2, 0x930aa725, 0xe003826f, 0x0a0e6e70,
    0x46d22ffc, 0x5c26c926, 0x5ac42aed, 0x9d95b3df, 0x8baf63de, 0x3c77b2a8, 0x47edaee6, 0x1482353b,
    0x4cf10364, 0xbc423001, 0xd0f89791, 0x0654be30, 0xd6ef5218, 0x5565a910, 0x5771202a, 0x32bbd1b8,
    0xb8d2d0c8, 0x5141ab53, 0xdf8eeb99, 0xe19b48a8, 0xc5c95a63, 0xe3418acb, 0x7763e373, 0xd6b2b8a3,
    0x5defb2fc, 0x43172f60, 0xa1f0ab72, 0x1a6439ec, 0x23631e28, 0xde82bde9, 0xb2c67915, 0xe372532b,
    0xea26619c, 0x21c0c207, 0xcde0eb1e, 0xee6ed178, 0x72176fba, 0xa2c898a6, 0xbef90dae, 0x131c471b,
    0x23047d84, 0x40c72493, 0x15c9bebc, 0x9c100d4c, 0xcb3e42b6, 0xfc657e2a, 0x3ad6faec, 0x4a475817,
}
local sha384_iv = {
    0xcbbb9d5d, 0xc1059ed8, 0x629a292a, 0x367cd507, 0x9159015a, 0x3070dd17, 0x152fecd8, 0xf70e5939,
    0x67332667, 0xffc00b31, 0x8eb44a87, 0x68581511, 0xdb0c2e0d, 0x64f98fa7, 0x47b5481d, 0xbefa4fa4,
}

local function sha384_add(high, low, other_high, other_low)
    local sum_low = low + other_low
    local sum_high = high + other_high
    if sum_low >= 4294967296 then
        sum_low -= 4294967296
        sum_high += 1
    end
    if sum_high >= 4294967296 then
        sum_high -= 4294967296
    end
    return sum_high, sum_low
end

local function sha384_rotate(high, low, amount)
    if amount == 32 then
        return low, high
    end
    if amount > 32 then
        amount = 64 - amount
        return bit32.bor(bit32.lshift(high, amount), bit32.rshift(low, 32 - amount)),
            bit32.bor(bit32.lshift(low, amount), bit32.rshift(high, 32 - amount))
    end
    return bit32.bor(bit32.rshift(high, amount), bit32.lshift(low, 32 - amount)),
        bit32.bor(bit32.rshift(low, amount), bit32.lshift(high, 32 - amount))
end

local function sha384_shift(high, low, amount)
    if amount == 0 then
        return high, low
    end
    if amount < 32 then
        return bit32.rshift(high, amount), bit32.bor(bit32.rshift(low, amount), bit32.lshift(high, 32 - amount))
    end
    if amount == 32 then
        return 0, high
    end
    return 0, bit32.rshift(high, amount - 32)
end

local function sha384_be32(value)
    return string.char(math.floor(value / 16777216) % 256, math.floor(value / 65536) % 256,
        math.floor(value / 256) % 256, value % 256)
end



local function sha512_core(data, iv, words)
    local length = #data
    local padding = (112 - (length + 1) % 128) % 128
    local bits = length * 8
    local message = data .. "\128" .. string.rep("\0", padding) .. "\0\0\0\0\0\0\0\0"
        .. sha384_be32(math.floor(bits / 4294967296)) .. sha384_be32(bits % 4294967296)

    local h1h, h1l = iv[1], iv[2]
    local h2h, h2l = iv[3], iv[4]
    local h3h, h3l = iv[5], iv[6]
    local h4h, h4l = iv[7], iv[8]
    local h5h, h5l = iv[9], iv[10]
    local h6h, h6l = iv[11], iv[12]
    local h7h, h7l = iv[13], iv[14]
    local h8h, h8l = iv[15], iv[16]

    local w_hi, w_lo = {}, {}

    for offset = 0, #message - 1, 128 do
        for index = 0, 15 do
            local base = offset + index * 8 + 1
            local b1, b2, b3, b4, b5, b6, b7, b8 = message:byte(base, base + 7)
            w_hi[index + 1] = b1 * 16777216 + b2 * 65536 + b3 * 256 + b4
            w_lo[index + 1] = b5 * 16777216 + b6 * 65536 + b7 * 256 + b8
        end
        for index = 17, 80 do
            local xh, xl = w_hi[index - 15], w_lo[index - 15]
            local a1h, a1l = sha384_rotate(xh, xl, 1)
            local a2h, a2l = sha384_rotate(xh, xl, 8)
            local a3h, a3l = sha384_shift(xh, xl, 7)
            local small0h, small0l = bit32.bxor(a1h, bit32.bxor(a2h, a3h)), bit32.bxor(a1l, bit32.bxor(a2l, a3l))

            xh, xl = w_hi[index - 2], w_lo[index - 2]
            a1h, a1l = sha384_rotate(xh, xl, 19)
            a2h, a2l = sha384_rotate(xh, xl, 61)
            a3h, a3l = sha384_shift(xh, xl, 6)
            local small1h, small1l = bit32.bxor(a1h, bit32.bxor(a2h, a3h)), bit32.bxor(a1l, bit32.bxor(a2l, a3l))

            local nh, nl = sha384_add(w_hi[index - 16], w_lo[index - 16], small0h, small0l)
            nh, nl = sha384_add(nh, nl, w_hi[index - 7], w_lo[index - 7])
            w_hi[index], w_lo[index] = sha384_add(nh, nl, small1h, small1l)
        end

        local ah, al = h1h, h1l
        local bh, bl = h2h, h2l
        local ch, cl = h3h, h3l
        local dh, dl = h4h, h4l
        local eh, el = h5h, h5l
        local fh, fl = h6h, h6l
        local gh, gl = h7h, h7l
        local hh, hl = h8h, h8l

        for index = 1, 80 do
            local a1h, a1l = sha384_rotate(eh, el, 14)
            local a2h, a2l = sha384_rotate(eh, el, 18)
            local a3h, a3l = sha384_rotate(eh, el, 41)
            local big1h, big1l = bit32.bxor(a1h, bit32.bxor(a2h, a3h)), bit32.bxor(a1l, bit32.bxor(a2l, a3l))
            local chh = bit32.bxor(bit32.band(eh, fh), bit32.band(bit32.bnot(eh), gh))
            local chl = bit32.bxor(bit32.band(el, fl), bit32.band(bit32.bnot(el), gl))

            local t1h, t1l = sha384_add(hh, hl, big1h, big1l)
            t1h, t1l = sha384_add(t1h, t1l, chh, chl)
            t1h, t1l = sha384_add(t1h, t1l, sha384_k_hi[index], sha384_k_lo[index])
            t1h, t1l = sha384_add(t1h, t1l, w_hi[index], w_lo[index])

            a1h, a1l = sha384_rotate(ah, al, 28)
            a2h, a2l = sha384_rotate(ah, al, 34)
            a3h, a3l = sha384_rotate(ah, al, 39)
            local big0h, big0l = bit32.bxor(a1h, bit32.bxor(a2h, a3h)), bit32.bxor(a1l, bit32.bxor(a2l, a3l))
            local majh = bit32.bxor(bit32.bxor(bit32.band(ah, bh), bit32.band(ah, ch)), bit32.band(bh, ch))
            local majl = bit32.bxor(bit32.bxor(bit32.band(al, bl), bit32.band(al, cl)), bit32.band(bl, cl))
            local t2h, t2l = sha384_add(big0h, big0l, majh, majl)

            hh, hl = gh, gl
            gh, gl = fh, fl
            fh, fl = eh, el
            eh, el = sha384_add(dh, dl, t1h, t1l)
            dh, dl = ch, cl
            ch, cl = bh, bl
            bh, bl = ah, al
            ah, al = sha384_add(t1h, t1l, t2h, t2l)
        end

        h1h, h1l = sha384_add(h1h, h1l, ah, al)
        h2h, h2l = sha384_add(h2h, h2l, bh, bl)
        h3h, h3l = sha384_add(h3h, h3l, ch, cl)
        h4h, h4l = sha384_add(h4h, h4l, dh, dl)
        h5h, h5l = sha384_add(h5h, h5l, eh, el)
        h6h, h6l = sha384_add(h6h, h6l, fh, fl)
        h7h, h7l = sha384_add(h7h, h7l, gh, gl)
        h8h, h8l = sha384_add(h8h, h8l, hh, hl)
    end

    local halves = { h1h, h1l, h2h, h2l, h3h, h3l, h4h, h4l, h5h, h5l, h6h, h6l, h7h, h7l, h8h, h8l }
    local output = table.create(words)
    for index = 1, words do
        output[index] = string.format("%08x", halves[index])
    end
    return table.concat(output)
end

local sha512_iv = {
    0x6a09e667, 0xf3bcc908, 0xbb67ae85, 0x84caa73b, 0x3c6ef372, 0xfe94f82b, 0xa54ff53a, 0x5f1d36f1,
    0x510e527f, 0xade682d1, 0x9b05688c, 0x2b3e6c1f, 0x1f83d9ab, 0xfb41bd6b, 0x5be0cd19, 0x137e2179,
}

local function sha384(data)
    return sha512_core(data, sha384_iv, 12)
end

local function sha512(data)
    return sha512_core(data, sha512_iv, 16)
end

function Xeno.getscripthash(instance)
	assert(typeof(instance) == "Instance", "invalid argument #1 to 'getscripthash' (Instance expected, got " .. typeof(instance) .. ") ", 2)
	assert(instance:IsA("LuaSourceContainer"), "invalid argument #1 to 'getscripthash' (LuaSourceContainer expected, got " .. instance.ClassName .. ") ", 2)
	local bytecode = Xeno.getscriptbytecode(instance)
	if bytecode == nil then
		return nil
	end
	return sha384(bytecode)
end



local hidden_gui
function Xeno.gethui()
	if hidden_gui and hidden_gui.Parent then
		return hidden_gui
	end
	hidden_gui = Instance.new("Folder")
	hidden_gui.Name = "Tea"
	hidden_gui.Parent = _game:GetService("CoreGui")
	return hidden_gui
end
Xeno.get_hidden_gui = Xeno.gethui

function Xeno.isnetworkowner(part)
	assert(typeof(part) == "Instance", "invalid argument #1 to 'isnetworkowner' (Instance expected, got " .. type(part) .. ") ")
	if part.Anchored then
		return false
	end
	return part.ReceiveAge == 0
end

function Xeno.deepclone(object) 
	local lookup = {}
	local function copy(obj)
		if type(obj) ~= 'table' then return obj end
		if lookup[obj] then return lookup[obj] end

		local new = {}
		lookup[obj] = new
		for k, v in pairs(obj) do new[copy(k)] = copy(v) end
		return setmetatable(new, getmetatable(obj))
	end
	return copy(object)
end





local debugLib = debug
local debugInfo = debug.info
local queuedMiscRequest = enqueueMiscRequest

local function gc_freeze()
	assert(coroutine.isyieldable(), "this operation requires a yieldable coroutine")
	local id = nextBridgeId()
	local body = queuedMiscRequest("gc_pause", id)
	assert(body == "1", "could not pause garbage collection")
	return id
end

local function gc_thaw(id)
	local body = queuedMiscRequest("gc_resume", id)
	assert(body == "1", "could not resume garbage collection")
end

local function debugNups(fn)
	local count = 0
	local id = nextBridgeId()
	local lease = gc_freeze()
	Xeno.debug_pending[id] = fn
	local ok, result = pcall(queuedMiscRequest, "debug_nups", id)
	Xeno.debug_pending[id] = nil
	gc_thaw(lease)
	if ok then
		count = tonumber(result) or 0
	end
	return count
end

local function upvalue_target(fn, context)
	if type(fn) == "function" then
		return fn
	end
	if type(fn) == "number" then
		local level = math.floor(fn)
		if level >= 1 and level == fn and level <= 20000 then
			local target = debugInfo(level + 2, "f")
			if type(target) == "function" then
				return target
			end
		end
		error("debug." .. context .. ": bad argument #1 (invalid stack level)", 3)
	end
	error("debug." .. context .. ": bad argument #1 (function or level expected, got " .. type(fn) .. ")", 3)
end

local function upvalue_count(fn, context)
	local count = debugNups(fn)
	if count < 0 then
		error("debug." .. context .. ": C closures are not supported", 3)
	end
	return count
end

local function debug_info_options(target, options, ...)
	if type(target) == "thread" then
		local level = options
		if target == coroutine.running() then
			level += 1
		end
		return debugInfo(target, level, ...)
	end
	if type(target) == "number" then
		return debugInfo(target + 1, options, ...)
	end
	if not ncMeta[target] then
		local hooked_name = type(target) == "function" and hook_names[target] or nil
		if hooked_name ~= nil and options == "n" then
			return hooked_name
		end
		return debugInfo(target, options, ...)
	end

	options = options or "sln"
	local meta = ncMeta[target]
	local output = {}
	local count = 0
	for index = 1, #options do
		local option = string.sub(options, index, index)
		if option == "s" then
			count += 1
			output[count] = "[C]"
		elseif option == "l" then
			count += 1
			output[count] = -1
		elseif option == "n" then
			count += 1
			output[count] = type(meta) == "table" and meta.name or ""
		elseif option == "f" then
			count += 1
			output[count] = target
		elseif option == "a" then
			count += 1
			output[count] = 0
			count += 1
			output[count] = false
		else
			return debugInfo(target, options, ...)
		end
	end
	return table.unpack(output, 1, count)
end

local function debug_getinfo(target)
	assert(type(target) == "function" or (type(target) == "number" and target % 1 == 0 and target >= 1 and target <= 20000),
		"debug.getinfo: function or valid stack level expected")
	local isFunction = type(target) == "function"
	local level = isFunction and target or (target + 1)
	local inspected = isFunction and target or debugInfo(level, "f")
	assert(type(inspected) == "function", "debug.getinfo: invalid stack level")

	local line, source, name, nparams, isvararg
	if isFunction and ncMeta[target] then
		local meta = ncMeta[target]
		line, source, name = -1, "[C]", (type(meta) == "table" and meta.name or "")
		nparams, isvararg = 0, false
	else
		line = debugInfo(level, "l")
		source = debugInfo(level, "s")
		name = debugInfo(level, "n")
		nparams, isvararg = debugInfo(level, "a")
	end

	local nups = 0
	local native = (isFunction and ncMeta[target]) and true or source == "[C]"
	local ok, count = pcall(debugNups, inspected)
	if ok then
		native = native or count < 0
		nups = math.max(count, 0)
	end

	return {
		source = source or "?",
		short_src = source or "?",
		func = inspected,
		what = native and "C" or "Lua",
		currentline = line or -1,
		name = name or "",
		nups = nups,
		numparams = nparams or 0,
		is_vararg = isvararg and 1 or 0,
	}
end

local function debug_getupvalues(fn)
	fn = upvalue_target(fn, "getupvalues")
	if ncMeta[fn] then
		return {}
	end

	local count = upvalue_count(fn, "getupvalues")
	if count == 0 then
		return {}
	end

	for _ = 1, 3 do
		local result = table.create(count)
		for index = 1, count do
			result[index] = false
		end

		local id = nextBridgeId()
		local lease = gc_freeze()
		Xeno.upvalue_pending[id] = { fn = fn, result = result }
		local ok, body = pcall(queuedMiscRequest, "debug_upvalues", id)
		local values
		if ok and body == "1" then
			values = table.create(count)
			for index = 1, count do
				values[index] = result[index]
			end
		end
		Xeno.upvalue_pending[id] = nil
		gc_thaw(lease)

		if not ok then
			error(body, 2)
		end
		if body == "1" then
			return values
		end

		local wanted = tonumber(body)
		if not wanted or wanted <= 0 or wanted == count then
			break
		end
		count = wanted
	end

	error("debug.getupvalues: the upvalues could not be read", 2)
end

local function debug_getconstants(fn)
	fn = upvalue_target(fn, "getconstants")
	if ncMeta[fn] or nativeLikeClosures[fn] or Xeno.iscclosure(fn) then
		error("debug.getconstants: C closures are not supported", 2)
	end

	local capacity = 4096
	local buffer = table.create(capacity, false)
	local id = nextBridgeId()

	local lease = gc_freeze()
	Xeno.constants_pending[id] = { fn = fn, result = buffer }
	local ok, body = pcall(queuedMiscRequest, "debug_constants", id)
	local result
	if ok then
		local count = tonumber(body)
		if not count or count < 0 or count % 1 ~= 0 or count > capacity then
			ok, body = false, "debug.getconstants: invalid bridge response (" .. string.sub(tostring(body), 1, 48) .. ")"
		else
			result = table.create(count)
			for index = 1, count do
				result[index] = buffer[index]
			end
		end
	end
	Xeno.constants_pending[id] = nil
	gc_thaw(lease)
	if not ok then
		error(body, 2)
	end

	return result
end

local function debug_slot(mode, fn, thread, index, value, occurrence)
	local id = nextBridgeId()
	local result = table.create(mode == "stack_all" and 256 or 1, false)
	local named = table.create(256, false)
	local holder = table.create(1, false)
	holder[1] = value

	Xeno.slot_pending[id] = {
		fn = fn,
		thread = thread,
		index = index,
		occurrence = occurrence or 1,
		result = result,
		named = named,
		value = holder,
	}
	local lease = gc_freeze()
	local ok, body = pcall(queuedMiscRequest, "debug_slot", id .. "\n" .. mode)
	local delivered = result[1]
	local stack
	if ok and mode == "stack_all" then
		local count = tonumber(body)
		if not count or count < 0 or count > 256 then
			ok, body = false, "debug.getstack: invalid bridge response"
		else
			stack = table.create(count)
			for position = 1, count do
				stack[position] = result[position]
			end
		end
	end
	Xeno.slot_pending[id] = nil
	gc_thaw(lease)
	if not ok then
		error(body, 2)
	end
	if mode == "stack_all" then
		return stack
	end

	local count_text, name_length = string.match(tostring(body), "^(%d+)\n?(%d*)$")
	local wanted = tonumber(name_length) or 0
	local characters = table.create(wanted)
	for position = 1, wanted do
		characters[position] = named[position]
	end
	return delivered, (#characters > 0 and string.char(table.unpack(characters)) or ""), tonumber(count_text)
end

local function slot_index(value, context)
	assert(type(value) == "number" and value % 1 == 0 and value >= 1 and value <= 2147483647,
		"invalid argument #2 to '" .. context .. "' (valid index expected)")
	return value
end

local proto_keep = setmetatable({}, { __mode = "k" })

local function make_clone_shell(...)
    local u1, u2, u3, u4, u5, u6, u7, u8, u9, u10,
        u11, u12, u13, u14, u15, u16, u17, u18, u19, u20,
        u21, u22, u23, u24, u25, u26, u27, u28, u29, u30,
        u31, u32, u33, u34, u35, u36, u37, u38, u39, u40,
        u41, u42, u43, u44, u45, u46, u47, u48, u49, u50,
        u51, u52, u53, u54, u55, u56, u57, u58, u59, u60,
        u61, u62, u63, u64, u65, u66, u67, u68, u69, u70,
        u71, u72, u73, u74, u75, u76, u77, u78, u79, u80,
        u81, u82, u83, u84, u85, u86, u87, u88, u89, u90,
        u91, u92, u93, u94, u95, u96, u97, u98, u99, u100,
        u101, u102, u103, u104, u105, u106, u107, u108, u109, u110,
        u111, u112, u113, u114, u115, u116, u117, u118, u119, u120,
        u121, u122, u123, u124, u125, u126, u127, u128, u129, u130,
        u131, u132, u133, u134, u135, u136, u137, u138, u139, u140,
        u141, u142, u143, u144, u145, u146, u147, u148, u149, u150,
        u151, u152, u153, u154, u155, u156, u157, u158, u159, u160,
        u161, u162, u163, u164, u165, u166, u167, u168, u169, u170,
        u171, u172, u173, u174, u175, u176, u177, u178, u179, u180,
        u181, u182, u183, u184, u185, u186, u187, u188, u189, u190,
        u191, u192, u193, u194, u195, u196, u197, u198, u199, u200 = ...
    return function()
        return u1, u2, u3, u4, u5, u6, u7, u8, u9, u10,
        u11, u12, u13, u14, u15, u16, u17, u18, u19, u20,
        u21, u22, u23, u24, u25, u26, u27, u28, u29, u30,
        u31, u32, u33, u34, u35, u36, u37, u38, u39, u40,
        u41, u42, u43, u44, u45, u46, u47, u48, u49, u50,
        u51, u52, u53, u54, u55, u56, u57, u58, u59, u60,
        u61, u62, u63, u64, u65, u66, u67, u68, u69, u70,
        u71, u72, u73, u74, u75, u76, u77, u78, u79, u80,
        u81, u82, u83, u84, u85, u86, u87, u88, u89, u90,
        u91, u92, u93, u94, u95, u96, u97, u98, u99, u100,
        u101, u102, u103, u104, u105, u106, u107, u108, u109, u110,
        u111, u112, u113, u114, u115, u116, u117, u118, u119, u120,
        u121, u122, u123, u124, u125, u126, u127, u128, u129, u130,
        u131, u132, u133, u134, u135, u136, u137, u138, u139, u140,
        u141, u142, u143, u144, u145, u146, u147, u148, u149, u150,
        u151, u152, u153, u154, u155, u156, u157, u158, u159, u160,
        u161, u162, u163, u164, u165, u166, u167, u168, u169, u170,
        u171, u172, u173, u174, u175, u176, u177, u178, u179, u180,
        u181, u182, u183, u184, u185, u186, u187, u188, u189, u190,
        u191, u192, u193, u194, u195, u196, u197, u198, u199, u200
    end
end

local function proto_count(fn, context)
	local id = nextBridgeId()
	local lease = gc_freeze()
	Xeno.proto_pending[id] = { fn = fn }
	local ok, body = pcall(queuedMiscRequest, "debug_proto", id .. "\nproto_count")
	Xeno.proto_pending[id] = nil
	gc_thaw(lease)
	if not ok then
		error(body, 2)
	end

	local count = tonumber(body)
	assert(count and count >= 0, "debug." .. context .. ": invalid bridge response (" .. string.sub(tostring(body), 1, 48) .. ")")
	return count
end

local function debug_getprotos(fn)
	fn = upvalue_target(fn, "getprotos")
	if ncMeta[fn] then
		error("debug.getprotos: C closures are not supported", 2)
	end

	local count = proto_count(fn, "getprotos")
	if count == 0 then
		return {}
	end

	local shells = table.create(count)
	for index = 1, count do
		shells[index] = make_clone_shell()
		proto_keep[shells[index]] = fn
	end

	local id = nextBridgeId()
	local lease = gc_freeze()
	Xeno.proto_pending[id] = { fn = fn, shells = shells }
	local ok, body = pcall(queuedMiscRequest, "debug_proto", id .. "\nproto_fill")
	Xeno.proto_pending[id] = nil
	gc_thaw(lease)
	if not ok then
		error(body, 2)
	end

	for index = 1, count do
		executorClosures[shells[index]] = true
	end

	return shells
end

local function debug_getproto(fn, index, activated)
	fn = upvalue_target(fn, "getproto")
	index = slot_index(index, "getproto")

	if ncMeta[fn] then
		error("debug.getproto: C closures are not supported", 2)
	end

	if activated then
		local capacity = 4096
		local buffer = table.create(capacity, false)
		local id = nextBridgeId()
		local lease = gc_freeze()
		Xeno.proto_pending[id] = { fn = fn, index = index, result = buffer }
		local ok, body = pcall(queuedMiscRequest, "debug_proto", id .. "\nproto_active")
		Xeno.proto_pending[id] = nil
		gc_thaw(lease)
		if not ok then
			error(body, 2)
		end

		local count = tonumber(body)
		assert(count and count >= 0 and count <= capacity, "debug.getproto: invalid bridge response")

		local result = table.create(count)
		for position = 1, count do
			result[position] = buffer[position]
		end
		return result
	end

	local count = proto_count(fn, "getproto")
	assert(index <= count, "debug.getproto: no prototype at index " .. tostring(index))

	local shell = make_clone_shell()
	proto_keep[shell] = fn

	local id = nextBridgeId()
	local lease = gc_freeze()
	Xeno.proto_pending[id] = { fn = fn, index = index, shell = shell }
	local ok, body = pcall(queuedMiscRequest, "debug_proto", id .. "\nproto_one")
	Xeno.proto_pending[id] = nil
	gc_thaw(lease)
	if not ok then
		error(body, 2)
	end

	executorClosures[shell] = true
	return shell
end

local hook_keep = setmetatable({}, { __mode = "k" })
local hook_history = setmetatable({}, { __mode = "k" })
local closure_nups = setmetatable({}, { __mode = "k" })

local function hook_once(target, hook)
	local id = nextBridgeId()
	local lease
	if coroutine.isyieldable() then
		lease = gc_freeze()
	end
	local shell = make_clone_shell()
	local request = {
		target = target,
		hook = hook,
		shell = shell,
		target_nups = closure_nups[target] or -1,
		hook_nups = closure_nups[hook] or -1,
		status = 0,
		nups1 = 0,
		nups2 = 0,
	}
	Xeno.hook_pending[id] = request
	requestMiscAsync("hookfunction", id, request)
	local finished = awaitMiscRequest(request, 30)
	Xeno.hook_pending[id] = nil
	if lease then
		gc_thaw(lease)
	end
	if not finished or request.status ~= 1 then
		return nil, request.message
	end
	closure_nups[target] = request.nups1
	closure_nups[shell] = request.nups2
	return shell
end

function Xeno.hookfunction(target, hook)
	assert(type(target) == "function", "invalid argument #1 to 'hookfunction' (function expected, got " .. type(target) .. ") ", 2)
	assert(type(hook) == "function", "invalid argument #2 to 'hookfunction' (function expected, got " .. type(hook) .. ") ", 2)
	if target == hook then
		return target
	end
	if hook_names[target] == nil then
		local okName, originalName = pcall(debugInfo, target, "n")
		hook_names[target] = okName and type(originalName) == "string" and originalName or ""
	end
	if hook_original_env[target] == nil then
		local okEnv, originalEnv = pcall(rawGetfenv, target)
		if okEnv and type(originalEnv) == "table" then
			hook_original_env[target] = originalEnv
		end
	end
	local original = hook_history[target]
	if original ~= nil then
		local shell, message = hook_once(target, hook)
		if shell == nil then
			shell, message = hook_once(target, Xeno.newcclosure(hook))
		end
		assert(shell, message or "hookfunction: failed")
		hook_keep[target] = { hook, original }
		return original
	end
	local shell, message = hook_once(target, hook)
	if shell == nil then
		shell, message = hook_once(target, Xeno.newcclosure(hook))
	end
	assert(shell, message or "hookfunction: failed")
	hook_history[target] = shell
	hook_keep[target] = { hook, shell }
	return shell
end
Xeno.replaceclosure = Xeno.hookfunction

function Xeno.restorefunction(target)
	assert(type(target) == "function", "invalid argument #1 to 'restorefunction' (function expected, got " .. type(target) .. ") ", 2)
	local original = hook_history[target]
	if original == nil then
		return false
	end
	local id = nextBridgeId()
	local lease
	if coroutine.isyieldable() then
		lease = gc_freeze()
	end
	local request = {
		target = target,
		source = original,
		target_nups = closure_nups[target] or -1,
		source_nups = closure_nups[original] or -1,
		status = 0,
		nups1 = 0,
	}
	Xeno.restore_pending[id] = request
	requestMiscAsync("restorefunction", id, request)
	local finished = awaitMiscRequest(request, 30)
	Xeno.restore_pending[id] = nil
	if lease then
		gc_thaw(lease)
	end
	if not finished or request.status ~= 1 then
		return false
	end
	closure_nups[target] = request.nups1
	hook_history[target] = nil
	hook_keep[target] = { original }
	hook_names[target] = nil
	hook_original_env[target] = nil
	return true
end

local function debug_getupvalue(fn, index)
	fn = upvalue_target(fn, "getupvalue")
	index = slot_index(index, "getupvalue")

	local count = ncMeta[fn] and 0 or upvalue_count(fn, "getupvalue")
	if index > count then
		error("debug.getupvalue: invalid upvalue index " .. tostring(index), 2)
	end

	local value, name = debug_slot("upvalue_get", fn, nil, index)
	return value, name
end

local function debug_setupvalue(fn, index, value)
	fn = upvalue_target(fn, "setupvalue")
	index = slot_index(index, "setupvalue")

	local count = ncMeta[fn] and 0 or upvalue_count(fn, "setupvalue")
	if index > count then
		return
	end

	debug_slot("upvalue_set", fn, nil, index, value)
end

local function debug_getconstant(fn, index)
	fn = upvalue_target(fn, "getconstant")
	index = slot_index(index, "getconstant")
	local value, _, count = debug_slot("constant_get", fn, nil, index)
	if count and count < index then
		return nil
	end
	return value
end

local function debug_setconstant(fn, index, value)
	fn = upvalue_target(fn, "setconstant")
	index = slot_index(index, "setconstant")
	debug_slot("constant_set", fn, nil, index, value)
	return true
end

local function stack_target(first, second, third, context)
	local current = coroutine.running()
	local thread, level, index = current, first, second
	if type(first) == "thread" then
		thread, level, index = first, second, third
	end
	assert(type(level) == "number" and level % 1 == 0 and level >= 1 and level <= 256,
		"debug." .. context .. ": invalid stack level")
	if index ~= nil then
		index = slot_index(index, context)
	end
	local target = thread == current and debugInfo(level + 2, "f") or debugInfo(thread, level, "f")
	assert(type(target) == "function", "debug." .. context .. ": invalid stack level")
	local occurrence = 1
	for depth = 1, level - 1 do
		local frame = thread == current and debugInfo(depth + 2, "f") or debugInfo(thread, depth, "f")
		if frame == target then
			occurrence += 1
		end
	end
	return thread, target, index, occurrence
end

local function debug_getstack(first, second, third)
	local thread, fn, index, occurrence = stack_target(first, second, third, "getstack")
	if index == nil then
		return debug_slot("stack_all", fn, thread, 0, nil, occurrence)
	end
	local value = debug_slot("stack_get", fn, thread, index, nil, occurrence)
	return value
end

local function debug_setstack(first, second, third, fourth)
	local thread, fn, index, occurrence = stack_target(first, second, type(first) == "thread" and third or nil, "setstack")
	assert(index ~= nil, "debug.setstack: stack index expected")
	local value = third
	if type(first) == "thread" then
		value = fourth
	end
	debug_slot("stack_set", fn, thread, index, value, occurrence)
end

local debug_proxy = setmetatable({
	info = debug_info_options,
	getinfo = debug_getinfo,
	getupvalues = debug_getupvalues,
	getconstants = debug_getconstants,
	getproto = debug_getproto,
	getprotos = debug_getprotos,
	getupvalue = debug_getupvalue,
	setupvalue = debug_setupvalue,
	getconstant = debug_getconstant,
	setconstant = debug_setconstant,
	getstack = debug_getstack,
	setstack = debug_setstack,
	getmetatable = function(object)
		return Xeno.getrawmetatable(object)
	end,
	setmetatable = setmetatable,
}, { __index = debugLib })
Xeno.debug = debug_proxy


function Xeno.getrawmetatable(...)
	if select("#", ...) == 0 then
		error("missing argument #1 to 'getrawmetatable'", 2)
	end

	local value = ...
	if value == nil then
		return nil
	end

	local value_type = type(value)
	if value_type ~= "table" and value_type ~= "userdata" and value_type ~= "string" then
		return getmetatable(value)
	end

	local id = nextBridgeId()
	Xeno.rawmt_pending[id] = value

	local ok, result = pcall(miscRequest, "getrawmetatable", id)

	local mt = Xeno.rawmt_pending[id]
	Xeno.rawmt_pending[id] = nil

	if not ok then
		error(result, 2)
	end
	assert(result == "1", "invalid bridge response")
	return mt
end




function Xeno.setrawmetatable(object, metatable)
	assert(type(metatable) == "table", "setrawmetatable: table expected for metatable")
	if type(object) == "table" then
		local current = Xeno.getrawmetatable(object)
		local had_protection = false
		local protection = nil
		local current_frozen = false
		if type(current) == "table" then
			protection = rawget(current, "__metatable")
			had_protection = protection ~= nil
			if had_protection then
				current_frozen = Xeno.isreadonly(current)
				if current_frozen then
					Xeno.setreadonly(current, false)
				end
				rawset(current, "__metatable", nil)
			end
		end
		local target_frozen = Xeno.isreadonly(object)
		if target_frozen then
			Xeno.setreadonly(object, false)
		end
		local ok, err = pcall(setmetatable, object, metatable)
		if target_frozen then
			Xeno.setreadonly(object, true)
		end
		if had_protection then
			rawset(current, "__metatable", protection)
			if current_frozen then
				Xeno.setreadonly(current, true)
			end
		end
		if not ok then
			error(err, 2)
		end
		return object
	end
	local id = nextBridgeId()
	Xeno.rawmt_set_pending[id] = { target = object, metatable = metatable }
	local ok, result = pcall(miscRequest, "setrawmetatable", id)
	Xeno.rawmt_set_pending[id] = nil
	if not ok then
		error(result, 2)
	end
	assert(result == "1", "invalid bridge response")
	return object
end

function Xeno.compareinstances(left, right)
	assert(typeof(left) == "Instance", "compareinstances: expected first Instance")
	assert(typeof(right) == "Instance", "compareinstances: expected second Instance")

	if rawequal(left, right) then
		return true
	end

	local _, left_key = cacheValues(left)
	local _, right_key = cacheValues(right)

	return left_key == right_key
end

function Xeno.cloneref(instance)
	assert(typeof(instance) == "Instance", "expected Instance")

	local table_ref, key = cacheValues(instance)
	local previous = rawget(table_ref, key)
	local holder = Instance.new("ObjectValue")
	local ok, clone = pcall(function()
		holder.Value = instance
		rawset(table_ref, key, nil)

		return holder.Value
	end)

	rawset(table_ref, key, previous)
	holder:Destroy()

	if not ok then
		error(clone, 2)
	end

	assert(typeof(clone) == "Instance" and not rawequal(instance, clone), "could not create independent reference")

	return clone
end

local cacheLib = {}
function cacheLib.invalidate(instance)
	local table_ref, key = cacheValues(instance)
	rawset(table_ref, key, nil)
end

function cacheLib.iscached(instance)
	local table_ref, key = cacheValues(instance)
	return rawequal(rawget(table_ref, key), instance)
end

function cacheLib.replace(target, replacement)
	assert(typeof(replacement) == "Instance", "expected replacement Instance")
	local table_ref, key = cacheValues(target)
	rawset(table_ref, key, replacement)
end

Xeno.cache = cacheLib


local function connectionAction(address, action)
	return miscRequest("connection_action", address .. "\n" .. action)
end

function Xeno.getconnections(signal)
	assert(typeof(signal) == "RBXScriptSignal", "getconnections: RBXScriptSignal expected")

	local capacity = 256
	local entries = table.create(capacity)
	for index = 1, capacity do
		entries[index] = {
			fn = function() end,
			thread = coroutine.create(function() end),
		}
	end

	local sentinel = signal:Connect(function() end)
	
	
	
	
	local probe
	local probeEvent
	pcall(function()
		probeEvent = Instance.new("BindableEvent")
		local dummy = function() end
		probe = {
			n1 = probeEvent.Event:Connect(dummy),
			n2 = probeEvent.Event:Connect(dummy),
			o1 = probeEvent.Event:Once(dummy),
			o2 = probeEvent.Event:Once(dummy),
		}
	end)
	local id = nextBridgeId()
	Xeno.connections_pending[id] = { sentinel = sentinel, entries = entries, once_probe = probe }
	local ok, body = pcall(miscRequest, "getconnections", id)
	Xeno.connections_pending[id] = nil
	pcall(function() sentinel:Disconnect() end)
	if probe then
		pcall(function() probe.n1:Disconnect() end)
		pcall(function() probe.n2:Disconnect() end)
		pcall(function() probe.o1:Disconnect() end)
		pcall(function() probe.o2:Disconnect() end)
	end
	if probeEvent then
		pcall(function() probeEvent:Destroy() end)
	end
	if not ok then
		error(body, 2)
	end

	local result = {}
	local index = 0
	for line in (body or ""):gmatch("([^\n]+)") do
		local address, enabled_text, function_text, thread_text, foreign_text, once_text =
			line:match("^([^,]+),([01]),([01]),([01]),([01]),([01])$")
		if address then
			index += 1
			local source = entries[index]
			local isOnce = once_text == "1"
			local connection = {
				Enabled = enabled_text == "1",
				ForeignState = foreign_text == "1",
				LuaConnection = function_text == "1" or thread_text == "1",
				Function = function_text == "1" and source.fn or nil,
				Thread = thread_text == "1" and source.thread or nil,
			}
			local valid = true

			function connection:Disable()
				if not valid then return end
				connectionAction(address, "disable")
				self.Enabled = false
			end

			function connection:Enable()
				if not valid then return end
				connectionAction(address, "enable")
				self.Enabled = true
			end

			function connection:Disconnect()
				if not valid then return end
				connectionAction(address, "disconnect")
				self.Enabled = false
				valid = false
			end

			function connection:Fire(...)
				if valid and self.Function then
					local result = task.spawn(self.Function, ...)
					if isOnce then
						pcall(connectionAction, address, "once_fired")
						self.Enabled = false
						valid = false
					end
					return result
				end
			end

			function connection:Defer(...)
				if valid and self.Function then
					return task.defer(self.Function, ...)
				end
			end

			result[#result + 1] = connection
		end
	end
	return result
end

Xeno.getsignals = Xeno.getconnections
Xeno.get_connections = Xeno.getconnections
Xeno.getallconnections = Xeno.getconnections
Xeno.getconns = Xeno.getconnections
Xeno.get_signal_cons = Xeno.getconnections

function Xeno.fireclickdetector(detector, distance, event_name)
	assert(typeof(detector) == "Instance" and detector:IsA("ClickDetector"), "fireclickdetector: ClickDetector expected")
	if type(distance) == "string" and event_name == nil then
		event_name, distance = distance, 0
	end
	distance = distance == nil and 0 or distance
	event_name = event_name or "MouseClick"
	assert(type(distance) == "number" and distance == distance and math.abs(distance) < math.huge, "fireclickdetector: finite distance expected")
	assert(type(event_name) == "string", "fireclickdetector: event name expected")

	local names = {
		mouseclick = "MouseClick",
		rightmouseclick = "RightMouseClick",
		mousehoverenter = "MouseHoverEnter",
		mousehoverleave = "MouseHoverLeave",
	}
	event_name = names[event_name:lower()]
	assert(event_name, "fireclickdetector: invalid event name")

	local player = game:GetService("Players").LocalPlayer
	assert(player, "fireclickdetector: LocalPlayer unavailable")
	local id = nextBridgeId()
	Xeno.click_pending[id] = { detector = detector, player = player }
	local ok, body = pcall(miscRequest, "fireclickdetector", id .. "\n" .. string.format("%.9g", distance) .. "\n" .. event_name)
	Xeno.click_pending[id] = nil
	if not ok then error(body, 2) end
	if body ~= "1" then error("fireclickdetector: native call failed", 2) end
end

Xeno.fire_click_detector = Xeno.fireclickdetector

function Xeno.replicatesignal(signal, ...)
	assert(typeof(signal) == "RBXScriptSignal", "replicatesignal: RBXScriptSignal expected")
	local id = nextBridgeId()
	local count = select("#", ...)
	Xeno.replicate_pending[id] = {
		signal = signal,
		args = table.pack(...),
		loader = coroutine.create(function() end),
	}
	local ok, body = pcall(miscRequest, "replicatesignal", id .. "\n" .. tostring(count))
	Xeno.replicate_pending[id] = nil
	if not ok then error(body, 2) end
	if body ~= "1" then error("replicatesignal: native call failed", 2) end
end

Xeno.replicate_signal = Xeno.replicatesignal

Xeno.fireproximityprompt = function(p)
	assert(typeof(p) == "Instance" and p:IsA("ProximityPrompt"),
		"invalid argument #1 to 'fireproximityprompt' (ProximityPrompt expected)")

	local Hold, Distance, Enabled, Thing =
		p.HoldDuration, p.MaxActivationDistance, p.Enabled, p.RequiresLineOfSight

	p.MaxActivationDistance = math.huge
	p.HoldDuration           = 0
	p.Enabled                = true
	p.RequiresLineOfSight    = false

	local function getParent()
		for _, cls in ipairs({ "BasePart", "Part", "MeshPart" }) do
			local parent = p:FindFirstAncestorOfClass(cls)
			if parent then return parent end
		end
	end

	local parentPart = getParent()
	local tempPart   = nil

	if not parentPart then
		tempPart = Instance.new("Part", workspace)
		tempPart.Transparency = 1
		tempPart.CanCollide   = false
		tempPart.Anchored     = true
		p.Parent      = tempPart
		parentPart    = tempPart
	end

	local originalCFrame = parentPart.CFrame
	local player = game:GetService("Players").LocalPlayer
	local hrp    = player and player.Character
	               and player.Character:FindFirstChild("HumanoidRootPart")

	local function getTargetCFrame()
		local h = player.Character and player.Character:FindFirstChild("Head")
		if h then
			return h.CFrame * CFrame.new(0, 0, -2)
		elseif hrp then
			return hrp.CFrame * CFrame.new(0, 1.5, -2)
		end
		return originalCFrame
	end

	local locked   = true
	local lockConn = game:GetService("RunService").Heartbeat:Connect(function()
		if locked then parentPart.CFrame = getTargetCFrame() end
	end)

	parentPart.CFrame = getTargetCFrame()
	task.wait(0.05)
	p:InputHoldBegin()
	task.wait(0.05)
	p:InputHoldEnd()

	locked = false
	lockConn:Disconnect()

	p.HoldDuration          = Hold
	p.MaxActivationDistance = Distance
	p.Enabled               = Enabled
	p.RequiresLineOfSight   = Thing

	parentPart.CFrame = originalCFrame

	if tempPart then
		task.delay(1, function()
			if tempPart and tempPart.Parent then tempPart:Destroy() end
		end)
	end
end

function Xeno.firetouchinterest(part1, part2, toggle)
	assert(typeof(part1) == "Instance" and part1:IsA("BasePart"), "invalid argument #1 to 'firetouchinterest' (BasePart expected, got " .. typeof(part1) .. ")", 2)
	assert(typeof(part2) == "Instance" and part2:IsA("BasePart"), "invalid argument #2 to 'firetouchinterest' (BasePart expected, got " .. typeof(part2) .. ")", 2)
	assert(toggle ~= nil, "missing argument #3 to 'firetouchinterest'", 2)

	local isTouching
	if type(toggle) == "boolean" then
		isTouching = toggle
	elseif type(toggle) == "number" then
		isTouching = (toggle == 0)
	else
		error("invalid argument #3 to 'firetouchinterest' (boolean or number expected, got " .. type(toggle) .. ")", 2)
	end

	local realPart1 = part1
	local realPart2 = part2

	local fired = false
	local conn

	local savedCFrame     = realPart2.CFrame
	local savedAnchored   = realPart2.Anchored
	local savedCanCollide = realPart2.CanCollide
	local savedSize       = realPart2.Size

	local event = isTouching and "Touched" or "TouchEnded"

	conn = realPart2[event]:Connect(function(hit)
		if hit == realPart1 then
			fired = true
			conn:Disconnect()
		end
	end)

	realPart2.Anchored   = false
	realPart2.CanCollide = true
	realPart2.Size       = Vector3.new(4, 4, 4)
	realPart2.CFrame     = realPart1.CFrame

	local deadline = tick() + 1
	repeat task.wait() until fired or tick() > deadline

	realPart2.CFrame     = savedCFrame
	realPart2.Anchored   = savedAnchored
	realPart2.CanCollide = savedCanCollide
	realPart2.Size       = savedSize

	if not fired then
		pcall(function() conn:Disconnect() end)
	end
end

function Xeno.firesignal(signal, ...)
	assert(signal ~= nil, "firesignal: RBXScriptSignal expected")

	local connections = Xeno.getconnections(signal)
	for _, connection in ipairs(connections) do
		if connection.Enabled and connection.Function then
			task.spawn(connection.Function, ...)
		end
	end
end

local function freezeMetatableNoYield(t)
	local id = nextBridgeId()
	local request = { target = t, status = 0 }
	Xeno.readonly_freeze_pending[id] = request
	local fired = requestMiscAsync("setreadonly_freeze_async", id, request)
	local deadline = os.clock() + 0.5
	while fired and (request.status == 0 or request.status == 3) and os.clock() < deadline do end
	Xeno.readonly_freeze_pending[id] = nil
	return fired and request.status == 1
end

function Xeno.hookmetamethod(object, method, hook)
	assert(type(method) == "string", "hookmetamethod: string expected for method")
	assert(type(hook) == "function", "hookmetamethod: function expected for hook")

	local mt = Xeno.getrawmetatable(object)
	assert(type(mt) == "table", "hookmetamethod: object does not have a metatable")

	local original = rawget(mt, method)
	assert(original ~= nil, "hookmetamethod: metatable has no " .. method)

	local was_frozen = Xeno.isreadonly(mt)
	Xeno.setreadonly(mt, false)
	rawset(mt, method, hook)
	if was_frozen then
		freezeMetatableNoYield(mt)
	end

	return original
end

local fpscap = math.huge
function Xeno.setfpscap(cap)
	cap = tonumber(cap)
	assert(type(cap) == "number", "invalid argument #1 to 'setfpscap' (number expected, got " .. type(cap) .. ")", 2)
	if cap < 1 then cap = math.huge end
	fpscap = cap
end
local clock = tick()
RunService.RenderStepped:Connect(function()
	while clock + 1 / fpscap > tick() do end
	clock = tick()

	task.wait()
end)
function Xeno.getfpscap()
	return fpscap
end

function Xeno.mouse1click(x, y)
	x = x or 0
	y = y or 0

	VirtualInputManager:SendMouseButtonEvent(x, y, 0, true, _game, false)
	task.wait()
	VirtualInputManager:SendMouseButtonEvent(x, y, 0, false, _game, false)
end

function Xeno.mouse1press(x, y)
	x = x or 0
	y = y or 0

	VirtualInputManager:SendMouseButtonEvent(x, y, 0, true, _game, false)
end

function Xeno.mouse1release(x, y)
	x = x or 0
	y = y or 0

	VirtualInputManager:SendMouseButtonEvent(x, y, 0, false, _game, false)
end

function Xeno.mouse2click(x, y)
	x = x or 0
	y = y or 0

	VirtualInputManager:SendMouseButtonEvent(x, y, 1, true, _game, false)
	task.wait()
	VirtualInputManager:SendMouseButtonEvent(x, y, 1, false, _game, false)
end

function Xeno.mouse2press(x, y)
	x = x or 0
	y = y or 0

	VirtualInputManager:SendMouseButtonEvent(x, y, 1, true, _game, false)
end

function Xeno.mouse2release(x, y)
	x = x or 0
	y = y or 0

	VirtualInputManager:SendMouseButtonEvent(x, y, 1, false, _game, false)
end

function Xeno.mousescroll(x, y, z)
	VirtualInputManager:SendMouseWheelEvent(x or 0, y or 0, z or false, _game)
end

function Xeno.mousemoverel(x, y)
	x = x or 0
	y = y or 0

	local vpSize = _workspace.CurrentCamera.ViewportSize
	local x = vpSize.X * x
	local y = vpSize.Y * y

	VirtualInputManager:SendMouseMoveEvent(x, y, _game)
end

function Xeno.mousemoveabs(x, y)
	x = x or 0
	y = y or 0

	VirtualInputManager:SendMouseMoveEvent(x, y, _game)
end

function Xeno.getscriptclosure(script_instance)
	assert(typeof(script_instance) == "Instance",
		"invalid argument #1 to 'getscriptclosure' (Instance expected, got " .. typeof(script_instance) .. ") ")
	local class_name = script_instance.ClassName
	assert(class_name == "LocalScript" or class_name == "ModuleScript" or class_name == "Script" or class_name == "CoreScript",
		"invalid argument #1 to 'getscriptclosure' (script expected, got " .. class_name .. ") ")
	local environment = setmetatable({ script = script_instance }, { __index = getfenv(2) })
	local id = nextBridgeId()
	local request = {
		thread = coroutine.create(function() end),
		fn = function() end,
	}
	local lease = gc_freeze()
	Xeno.bytecode_pending[id] = script_instance
	Xeno.script_closure_pending[id] = request
	local ok, result = pcall(miscRequest, "getscriptclosure", id .. "\n" .. class_name)
	local fn = request.fn
	if ok and result == "2" then
		local cloned, value = pcall(Xeno.clonefunction, fn)
		if cloned then
			fn, result = value, "1"
		else
			ok, result = false, value
		end
	end
	Xeno.bytecode_pending[id] = nil
	Xeno.script_closure_pending[id] = nil
	gc_thaw(lease)
	if not ok then
		error(result, 2)
	end
	if result == "0" then
		return nil
	end
	assert(result == "1", "invalid bridge response")
	setfenv(fn, environment)
	return fn
end
Xeno.getscriptfunction = Xeno.getscriptclosure

function Xeno.getfunctionhash(func)
	assert(type(func) == "function", "invalid argument #1 to 'getfunctionhash' (function expected, got " .. type(func) .. ") ", 2)
	local id = nextBridgeId()
	Xeno.hash_pending[id] = { fn = func }
	local ok, result = pcall(queuedMiscRequest, "functionhash", id)
	Xeno.hash_pending[id] = nil
	if not ok then
		error(result, 2)
	end
	return result
end
Xeno.get_function_hash = Xeno.getfunctionhash

function Xeno.getcallbackvalue(instance, property)
	assert(typeof(instance) == "Instance", "invalid argument #1 to 'getcallbackvalue' (Instance expected, got " .. typeof(instance) .. ") ", 2)
	assert(type(property) == "string", "invalid argument #2 to 'getcallbackvalue' (string expected, got " .. type(property) .. ") ", 2)
	local id = nextBridgeId()
	local request = { instance = instance, callback = false }
	Xeno.callback_pending[id] = request
	local ok, result = pcall(queuedMiscRequest, "getcallbackvalue", id .. "\n" .. property)
	local callback = request.callback
	Xeno.callback_pending[id] = nil
	if not ok then
		error(result, 2)
	end
	return result == "1" and callback or nil
end
Xeno.get_callback_value = Xeno.getcallbackvalue
Xeno.getcallbackmember = Xeno.getcallbackvalue
Xeno.get_callback_member = Xeno.getcallbackvalue

function Xeno.getgc(include_tables)
	local capacity = 65536
	local buffer = table.create(capacity, false)
	local id = nextBridgeId()
	Xeno.gc_pending[id] = { result = buffer }
	local ok, body = pcall(miscRequest, "getgc", id .. "\n" .. (include_tables and "1" or "0"))
	Xeno.gc_pending[id] = nil
	if not ok then
		error(body, 2)
	end
	local count = tonumber(body)
	if not count or count < 0 or count > capacity or count % 1 ~= 0 then
		error("getgc: invalid bridge response", 2)
	end
	local result = table.create(count)
	for index = 1, count do
		result[index] = buffer[index]
	end
	return result
end

function Xeno.isscriptable(object, property)
	assert(typeof(object) == "Instance", "invalid argument #1 to 'isscriptable' (Instance expected, got " .. typeof(object) .. ") ", 2)
	assert(type(property) == "string", "invalid argument #2 to 'isscriptable' (string expected, got " .. type(property) .. ") ", 2)
	return scriptableRead(object, property)
end

function Xeno.setscriptable(object, property, state)
	assert(typeof(object) == "Instance", "invalid argument #1 to 'setscriptable' (Instance expected, got " .. typeof(object) .. ") ", 2)
	assert(type(property) == "string", "invalid argument #2 to 'setscriptable' (string expected, got " .. type(property) .. ") ", 2)
	assert(type(state) == "boolean", "invalid argument #3 to 'setscriptable' (boolean expected, got " .. type(state) .. ") ", 2)
	return scriptableWrite(object, property, state)
end

originalFunctions = table.clone(Xeno)




local function merge(t1, t2)
	for k, v in pairs(t2) do 
		t1[k] = v
	end
	return t1
end

task.spawn(function() 
	local source = Bridge:queue_on_teleport("g")
	if type(source) == "string" and source ~= "" then
		local rawLoadstringFunc = Bridge:loadstring(source, "queue_on_teleport")
		setfenv(rawLoadstringFunc, merge(getfenv(rawLoadstringFunc), Xeno))
		task.spawn(rawLoadstringFunc)
	end
end)

task.spawn(function() 
	local result = sendRequest({
		Url = Bridge.serverUrl .. "/send",
		Body = rawHttpJSONEncode(HttpService, {
			['c'] = "ax"
		}),
		Method = "POST"
	})
	if result and result.Success and result.Body ~= "" then
		local rawLoadstringFunc = Bridge:loadstring(result.Body, "autoexec")
		setfenv(rawLoadstringFunc, merge(getfenv(rawLoadstringFunc), Xeno))
		task.spawn(rawLoadstringFunc)
	end
end)

local function listen(coreModule)
	
	
	
	
	
	
	local retryWait = 0.1
	while task.wait(retryWait) do
		if string.sub(coreModule.Name, 1, 8) ~= "XENOEXEC" then
			continue
		end
		local execution_table
		local requireOk = pcall(function()
			execution_table = _require(coreModule)
		end)
		if not requireOk then
			retryWait = math.min(retryWait * 2, 2)
		end
		if type(execution_table) == "table" and execution_table["x e n o"] and (not execution_table.__executed) and coreModule.Parent == scriptsContainer then
			local execLoad = execution_table["x e n o"]
			setfenv(execLoad, merge(getfenv(execLoad), Xeno))
			task.spawn(execLoad)

			execution_table.__executed = true
			coreModule.Parent = nil
		end
	end
end

task.spawn(function()
    while task.wait(.06) do
        if #coreModules == 0 then
            collectCoreModules()
            if #coreModules == 0 then continue end
        end
        local coreModule = _game.Clone(coreModules[math.random(1, #coreModules)])
        coreModule:ClearAllChildren()

        coreModule.Name = nextBridgeId()
        coreModule.Parent = scriptsContainer

        local thread = task.spawn(listen, coreModule)
        delay(2.5, function()
            coreModule:Destroy()
            task.cancel(thread)
        end)
    end
end)

print("worked")




__xrenv = setmetatable({}, { __index = getfenv(0) })
for k, v in pairs(Xeno) do
	rawset(__xrenv, k, v)
	rawset(sharedGlobals, k, v)
end
Xeno.__xrenv = __xrenv
pcall(rawset, getfenv(0), "__xrenv", __xrenv)
pcall(rawset, __xrenv, "__xeno_misc", miscBridgeRoot)
setfenv(Xeno.getgenv, __xrenv)



do
	local old_meta = getmetatable(__xrenv)
	local old_index = (type(old_meta) == "table" and old_meta.__index) or gameEnv

	local new_meta = {
		__index = function(self, key)
			local value = rawget(sharedGlobals, key)
			if value ~= nil then
				return value
			end
			if type(old_index) == "table" then
				return old_index[key]
			end
			if type(old_index) == "function" then
				return old_index(self, key)
			end
			return gameEnv[key]
		end,
	}

	if type(old_meta) == "table" then
		for key, value in old_meta do
			if key ~= "__index" and key ~= "__newindex" then
				new_meta[key] = value
			end
		end
	end

	setmetatable(__xrenv, new_meta)
end
rawset(__xrenv, "_G", sharedGlobals)
rawset(sharedGlobals, "_G", sharedGlobals)

do
	local shared_meta = getmetatable(sharedGlobals)
	local new_meta = {
		__index = function(_, key)
			return gameEnv[key]
		end,
	}
	if type(shared_meta) == "table" then
		for key, value in shared_meta do
			if key ~= "__index" then
				new_meta[key] = value
			end
		end
	end
	setmetatable(sharedGlobals, new_meta)
end






return setmetatable({
	GetIsModal = function()
		return false
	end,
	HideTemp = function()
	end,
}, {
	__index = function()
		return function()
			return false
		end
	end,
})
