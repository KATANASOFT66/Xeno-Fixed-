#include <regex>
#include <filesystem>
#include <fstream>
#include <cctype>
#include <optional>



#include "server/httplib.h"
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
using namespace httplib;

#include "server/nlohmann/json.hpp"
using json = nlohmann::json;

#include "server/server.h"
#include "utils/base64.hpp"
#include "worker.hpp"

std::vector<std::shared_ptr<RBXClient>> Clients;
std::unordered_map<std::string, json> Globals;

static bool withinDirectory(const std::filesystem::path& base, const std::filesystem::path& path) {
	std::filesystem::path baseAbs = std::filesystem::absolute(base).lexically_normal();
	std::filesystem::path resolvedPath = baseAbs;

	for (const std::filesystem::path& part : path) {
		if (part == "..") {
			if (resolvedPath.has_parent_path()) {
				resolvedPath = resolvedPath.parent_path();
			}
		} else if (part != ".") {
			resolvedPath /= part;
		}
	}

	resolvedPath = resolvedPath.lexically_normal();

	return std::mismatch(baseAbs.begin(), baseAbs.end(), resolvedPath.begin()).first == baseAbs.end();
}




static constexpr size_t MAX_FILE_SIZE = 10 * 1024 * 1024;
static constexpr size_t MAX_PATH_SIZE = 4096;

static bool isBlockedWriteExtension(const std::filesystem::path& path) {
	static constexpr const char* blocked[] = {
		".exe", ".dll", ".bat", ".cmd", ".vbs", ".ps1", ".msi", ".scr", ".com", ".pif",
		".sh", ".cpl", ".msc", ".js", ".jse", ".wsf", ".wsh", ".hta", ".scf", ".lnk",
		".zip", ".rar", ".7z", ".cab", ".iso", ".img", ".xml", ".msp", ".reg", ".py",
		".pyc", ".pyw", ".rb", ".pl", ".php", ".jar", ".sys", ".drv", ".ocx", ".psd1",
		".vbe", ".inf", ".url", ".ts", ".tar", ".gz", ".xz", ".bz2", ".tgz", ".wim",
		".docm", ".pptm"
	};
	std::string extension = path.extension().string();
	for (char& ch : extension) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	for (const char* ext : blocked)
		if (extension == ext) return true;
	return false;
}


static std::string safeWritePathError(const std::string& rawPath) {
	if (rawPath.empty() || rawPath.size() > MAX_PATH_SIZE)
		return "Invalid path";
	for (unsigned char ch : rawPath) {
		if (ch < 32 || ch == ':' || ch == '<' || ch == '>' || ch == '"' || ch == '|' || ch == '?' || ch == '*')
			return "Invalid path";
	}
	
	if (rawPath.front() == '/' || rawPath.front() == '\\')
		return "Path outside workspace";
	if (rawPath.size() >= 2 && std::isalpha(static_cast<unsigned char>(rawPath[0])) && rawPath[1] == ':')
		return "Path outside workspace";

	
	
	std::string part;
	size_t start = 0;
	while (start <= rawPath.size()) {
		const size_t finish = rawPath.find_first_of("/\\", start);
		part = rawPath.substr(start, (finish == std::string::npos ? rawPath.size() : finish) - start);
		if (part.empty())
			return "Invalid path";
		if (part == "..")
			return "Path outside workspace";
		if (part != "." && (part.back() == '.' || part.back() == ' '))
			return "Invalid path";
		if (part != "." && part != "..") {
			std::string stem = part.substr(0, part.find('.'));
			for (char& ch : stem) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
			if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" ||
				(stem.size() == 4 && (stem.substr(0, 3) == "COM" || stem.substr(0, 3) == "LPT") && stem[3] >= '1' && stem[3] <= '9'))
				return "Invalid path";
		}
		if (finish == std::string::npos)
			break;
		start = finish + 1;
	}

	if (isBlockedWriteExtension(std::filesystem::path(rawPath)))
		return "Unsafe function";
	if (!withinDirectory(std::filesystem::current_path(), rawPath))
		return "Path outside workspace";

	
	std::filesystem::path cursor = std::filesystem::current_path();
	for (const auto& component : std::filesystem::path(rawPath)) {
		if (component == ".")
			continue;
		cursor /= component;
		const DWORD attrs = GetFileAttributesW(cursor.wstring().c_str());
		if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT))
			return "Path outside workspace";
	}
	return "";
}

static bool ensureSafeParentDirectory(const std::string& rawPath) {
	const std::filesystem::path target = std::filesystem::current_path() / rawPath;
	if (!target.has_parent_path())
		return true;
	std::error_code ec;
	std::filesystem::create_directories(target.parent_path(), ec);
	if (ec)
		return false;
	const size_t slash = rawPath.find_last_of("/\\");
	if (slash == std::string::npos)
		return true;
	return safeWritePathError(rawPath.substr(0, slash)) != "Path outside workspace";
}

bool console_active = false;
std::mutex rconsoleMtx;
static void activate_console() {
	
	std::lock_guard<std::mutex> lock(rconsoleMtx);
	if (console_active)
		return;

	console_active = true;

	AllocConsole();
	SetConsoleTitleA("Xeno");
	FILE* pCout;
	freopen_s(&pCout, "CONOUT$", "w", stdout);
	freopen_s(&pCout, "CONIN$", "r", stdin);
}



struct WinHttpResult {
	int status = 0;
	std::string reason;
	std::string version;
	std::string body;
	std::vector<std::pair<std::string, std::string>> headers;

	std::string headerValue(const std::string& name) const {
		for (const auto& header : headers) {
			if (header.first.size() == name.size() &&
				_strnicmp(header.first.c_str(), name.c_str(), name.size()) == 0)
				return header.second;
		}
		return "";
	}
};

static std::wstring widenText(const std::string& text) {
	if (text.empty()) return {};
	const int len = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
	std::wstring wide(static_cast<size_t>(len), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), len);
	return wide;
}

static std::string narrowText(const std::wstring& text) {
	if (text.empty()) return {};
	const int len = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
	std::string narrow(static_cast<size_t>(len), '\0');
	WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), narrow.data(), len, nullptr, nullptr);
	return narrow;
}

static std::optional<WinHttpResult> winHttpRequestOnce(DWORD accessType, bool secure, const std::string& hostPort, const std::string& path,
	const std::string& method, const std::vector<std::pair<std::string, std::string>>& headers, const std::string& body) {
	
	std::string host = hostPort;
	INTERNET_PORT port = secure ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT;
	if (!host.empty() && host.front() == '[') {
		const size_t close = host.find(']');
		if (close != std::string::npos) {
			if (close + 1 < host.size() && host[close + 1] == ':' && close + 2 < host.size())
				port = static_cast<INTERNET_PORT>(std::stoi(host.substr(close + 2)));
			host = host.substr(1, close - 1);
		}
	} else {
		const size_t colon = host.rfind(':');
		if (colon != std::string::npos && colon + 1 < host.size() &&
			host.find_first_not_of("0123456789", colon + 1) == std::string::npos &&
			host.find(':') == colon) {
			port = static_cast<INTERNET_PORT>(std::stoi(host.substr(colon + 1)));
			host = host.substr(0, colon);
		}
	}
	if (host.empty())
		return std::nullopt;

	HINTERNET session = WinHttpOpen(L"Xeno/1.0", accessType, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!session) {
		std::cerr << "[winhttp] access=" << accessType << " step=WinHttpOpen gle=" << GetLastError() << "\n";
		return std::nullopt;
	}
	WinHttpSetTimeouts(session, 5000, 5000, 5000, 15000);

	HINTERNET connect = WinHttpConnect(session, widenText(host).c_str(), port, 0);
	if (!connect) {
		std::cerr << "[winhttp] access=" << accessType << " step=WinHttpConnect host=" << host << " gle=" << GetLastError() << "\n";
		WinHttpCloseHandle(session);
		return std::nullopt;
	}

	HINTERNET request = WinHttpOpenRequest(connect, widenText(method).c_str(),
		widenText(path.empty() ? "/" : path).c_str(), nullptr, WINHTTP_NO_REFERER,
		WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
	if (!request) {
		std::cerr << "[winhttp] access=" << accessType << " step=WinHttpOpenRequest gle=" << GetLastError() << "\n";
		WinHttpCloseHandle(connect);
		WinHttpCloseHandle(session);
		return std::nullopt;
	}

	const DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
	WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, const_cast<DWORD*>(&redirectPolicy), sizeof(redirectPolicy));
	const DWORD decompression = WINHTTP_DECOMPRESSION_FLAG_GZIP | WINHTTP_DECOMPRESSION_FLAG_DEFLATE;
	WinHttpSetOption(request, WINHTTP_OPTION_DECOMPRESSION, const_cast<DWORD*>(&decompression), sizeof(decompression));

	std::wstring headerBlock;
	bool hasContentType = false;
	for (const auto& header : headers) {
		if (_strnicmp(header.first.c_str(), "Content-Type", 12) == 0)
			hasContentType = true;
		headerBlock += widenText(header.first) + L": " + widenText(header.second) + L"\r\n";
	}
	if (method != "GET" && method != "DELETE" && !hasContentType)
		headerBlock += L"Content-Type: application/json\r\n";
	if (!headerBlock.empty())
		WinHttpAddRequestHeaders(request, headerBlock.c_str(), -1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);

	const bool hasBody = method == "POST" || method == "PUT" || method == "PATCH" || method == "OPTIONS" || method == "DELETE";
	BOOL sent = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
		hasBody && !body.empty() ? const_cast<char*>(body.data()) : WINHTTP_NO_REQUEST_DATA,
		hasBody ? static_cast<DWORD>(body.size()) : 0,
		hasBody ? static_cast<DWORD>(body.size()) : 0, 0);
	if (!sent || !WinHttpReceiveResponse(request, nullptr)) {
		std::cerr << "[winhttp] access=" << accessType << " method=" << method << " host=" << host
		          << " send=" << (sent ? 1 : 0) << " gle=" << GetLastError() << "\n";
		WinHttpCloseHandle(request);
		WinHttpCloseHandle(connect);
		WinHttpCloseHandle(session);
		return std::nullopt;
	}

	WinHttpResult result;
	DWORD statusCode = 0;
	DWORD statusLen = sizeof(statusCode);
	if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &statusCode, &statusLen, nullptr))
		result.status = static_cast<int>(statusCode);

	auto queryWide = [&](DWORD info) {
		DWORD len = 0;
		WinHttpQueryHeaders(request, info, nullptr, nullptr, &len, nullptr);
		if (len == 0)
			return std::wstring{};
		std::wstring buffer(len / sizeof(wchar_t), L'\0');
		if (!WinHttpQueryHeaders(request, info, nullptr, buffer.data(), &len, nullptr))
			return std::wstring{};
		buffer.resize(len / sizeof(wchar_t));
		if (!buffer.empty() && buffer.back() == L'\0')
			buffer.pop_back();
		return buffer;
	};
	result.reason = narrowText(queryWide(WINHTTP_QUERY_STATUS_TEXT));
	result.version = narrowText(queryWide(WINHTTP_QUERY_VERSION));

	const std::string rawHeaders = narrowText(queryWide(WINHTTP_QUERY_RAW_HEADERS_CRLF));
	size_t pos = 0;
	bool firstLine = true;
	while (pos < rawHeaders.size()) {
		const size_t eol = rawHeaders.find("\r\n", pos);
		const std::string line = rawHeaders.substr(pos, (eol == std::string::npos ? rawHeaders.size() : eol) - pos);
		pos = (eol == std::string::npos) ? rawHeaders.size() : eol + 2;
		if (firstLine) { 
			firstLine = false;
			continue;
		}
		const size_t colon = line.find(':');
		if (colon == std::string::npos)
			continue;
		std::string name = line.substr(0, colon);
		std::string value = line.substr(colon + 1);
		if (!value.empty() && value.front() == ' ') value.erase(value.begin());
		result.headers.emplace_back(name, value);
	}

	DWORD available = 0;
	while (WinHttpQueryDataAvailable(request, &available) && available > 0) {
		std::string chunk(available, '\0');
		DWORD read = 0;
		if (!WinHttpReadData(request, chunk.data(), available, &read) || read == 0)
			break;
		chunk.resize(read);
		result.body += chunk;
	}

	WinHttpCloseHandle(request);
	WinHttpCloseHandle(connect);
	WinHttpCloseHandle(session);
	return result;
}

static std::optional<WinHttpResult> winHttpRequest(bool secure, const std::string& hostPort, const std::string& path,
	const std::string& method, const std::vector<std::pair<std::string, std::string>>& headers, const std::string& body) {
	
	
	for (DWORD accessType : { WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY }) {
		if (auto result = winHttpRequestOnce(accessType, secure, hostPort, path, method, headers, body))
			return result;
	}
	return std::nullopt;
}

static void serve(Response& res, const json& body) {
	const std::string_view cType = body["c"];

	if (cType == "rf") { 
		if (!body.contains("p") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string path = body["p"];
		if (!withinDirectory(std::filesystem::current_path(), path)) {
			res.status = 400;
			res.set_content(R"({"error":"Attempt to escape directory"})", "application/json");
			return;
		}

		if (!std::filesystem::is_regular_file(path)) {
			res.status = 400;
			res.set_content(R"({"error":"Given path is not a normal file"})", "application/json");
			return;
		}

		std::error_code sizeEc;
		const auto fileSize = std::filesystem::file_size(path, sizeEc);
		if (sizeEc || fileSize > MAX_FILE_SIZE) {
			res.status = 400;
			res.set_content(R"({"error":"File exceeds 10 Mb"})", "application/json");
			return;
		}

		std::ifstream file(path, std::ios::binary);
		if (!file) {
			res.status = 500;
			res.set_content(R"({"error":"Could not open the given file"})", "application/json");
			return;
		}

		std::stringstream buffer;
		buffer << file.rdbuf();

		res.status = 200;
		res.set_content(buffer.str(), "text/plain");
		return;
	}

	if (cType == "lf") { 
		if (!body.contains("p") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}
		
		const std::string path = body["p"];
		if (!withinDirectory(std::filesystem::current_path(), path)) {
			res.status = 400;
			res.set_content(R"({"error":"Attempt to escape directory"})", "application/json");
			return;
		}
		if (!std::filesystem::is_directory(path)) {
			res.status = 400;
			res.set_content(R"({"error":"Given path is not a directory"})", "application/json");
			return;
		}

		json responseJ;
		for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(path)) {
			responseJ.push_back(entry.path().string());
		}

		res.status = 200;
		res.set_content(responseJ.dump(), "application/json");
		return;
	}

	if (cType == "if") { 
		if (!body.contains("p") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string path = body["p"];
		if (!withinDirectory(std::filesystem::current_path(), path)) {
			res.status = 400;
			res.set_content(R"({"error":"Attempt to escape directory"})", "application/json");
			return;
		}

		res.status = 200;
		if (std::filesystem::is_directory(path)) {
			res.set_content("dir", "text/plain");
			return;
		}
		if (std::filesystem::is_regular_file(path)) {
			res.set_content("file", "text/plain");
			return;
		}
		return;
	}

	if (cType == "mf") { 
		if (!body.contains("p") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string path = body["p"];
		if (!withinDirectory(std::filesystem::current_path(), path)) {
			res.status = 400;
			res.set_content(R"({"error":"Attempt to escape directory"})", "application/json");
			return;
		}

		if (std::filesystem::is_directory(path)) {
			res.status = 400;
			res.set_content(R"({"error":"Provided directory already exists"})", "application/json");
			return;
		}

		if (std::filesystem::is_regular_file(path)) {
			res.status = 400;
			res.set_content(R"({"error":"A file with the provided directory name already exists"})", "application/json");
			return;
		}

		try {
			if (std::filesystem::create_directory(path)) {
				res.status = 201;
			} else {
				res.status = 500;
				res.set_content(R"({"error":"Could not create a new directory"})", "application/json");
			}
		}
		catch (const std::filesystem::filesystem_error& e) {
			res.status = 500;
			res.set_content("{\"error\":\"Could not create a new directory: " + std::string(e.what()) + "\"})", "application/json");
		}
		return;
	}

	if (cType == "dfl") { 
		if (!body.contains("p") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string path = body["p"];
		if (!withinDirectory(std::filesystem::current_path(), path)) {
			res.status = 400;
			res.set_content(R"({"error":"Attempt to escape directory"})", "application/json");
			return;
		}

		if (!std::filesystem::is_directory(path)) {
			res.status = 400;
			res.set_content(R"({"error":"Given path is not a directory"})", "application/json");
			return;
		}

		try {
			if (std::filesystem::remove_all(path)) {
				res.status = 200;
			} else {
				res.status = 500;
				res.set_content(R"({"error":"Could not delete directory"})", "application/json");
			}
		} catch (const std::filesystem::filesystem_error& e) {
			res.status = 500;
			res.set_content("{\"error\":\"Could not delete directory: " + std::string(e.what()) + "\"})", "application/json");
		}

		return;
	}

	if (cType == "df") { 
		if (!body.contains("p") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}
		
		const std::string path = body["p"];
		if (!withinDirectory(std::filesystem::current_path(), path)) {
			res.status = 400;
			res.set_content(R"({"error":"Attempt to escape directory"})", "application/json");
			return;
		}

		if (!std::filesystem::is_regular_file(path)) {
			res.status = 400;
			res.set_content(R"({"error":"Given path is not a normal file"})", "application/json");
			return;
		}

		try {
			if (std::filesystem::remove(path)) {
				res.status = 200;
			} else {
				res.status = 500;
				res.set_content(R"({"error":"Could not delete file"})", "application/json");
			}
		}
		catch (const std::filesystem::filesystem_error& e) {
			res.status = 500;
			res.set_content("{\"error\":\"Could not delete file: " + std::string(e.what()) + "\"})", "application/json");
		}
		return;
	}

	if (cType == "cas") { 
		if (!body.contains("p")  || !body.contains("pid") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string path = body["p"];
		if (!withinDirectory(std::filesystem::current_path(), path)) {
			res.status = 400;
			res.set_content(R"({"error":"Attempt to escape directory"})", "application/json");
			return;
		}

		const std::filesystem::path sourcePath = std::filesystem::current_path() / path;

		
		
		if (isBlockedWriteExtension(sourcePath)) {
			res.status = 400;
			res.set_content(R"({"error":"Unsafe function"})", "application/json");
			return;
		}

		if (!std::filesystem::is_regular_file(sourcePath)) {
			res.status = 400;
			res.set_content(R"({"error":"Given path is not a normal file"})", "application/json");
			return;
		}

		const std::string pid = body["pid"];
		std::lock_guard<std::mutex> lock(clientsMtx);
		for (const auto& client : Clients) {
			if (std::to_string(client->PID) == pid) {
				std::filesystem::path contentDir = client->ClientDir / "content";

				if (!std::filesystem::is_directory(contentDir)) {
					res.status = 400;
					res.set_content(R"({"error":"directory 'content' does not exist or is not a directory"})", "application/json");
					return;
				}

				std::filesystem::path destinationPath = contentDir / sourcePath.filename();
				std::filesystem::copy_file(sourcePath, destinationPath, std::filesystem::copy_options::overwrite_existing);

				res.status = 200;
				res.set_content("rbxasset://" + destinationPath.filename().string(), "text/plain");
				return;
			}
		}

		res.status = 400;
		res.set_content(R"({"error":"Client with the given PID was not found"})", "application/json");
		return;
	}

	if (cType == "rq") { 
		if (!body.contains("l")  || !body.contains("m")  || !body.contains("b")  || !body.contains("h") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string url = body["l"];
		const std::string method = body["m"];
		const std::string rBody = base64::from_base64(body["b"]);
		const json headersJ = body["h"];

		const std::regex urlR(R"(^(?:(https?):\/\/)?([^\/]+)(\/.*)?$)");
		std::smatch urlM;
		std::string host;
		std::string path;
		bool secure = false;
		if (std::regex_match(url, urlM, urlR)) {
			secure = urlM[1].str() == "https";
			host = urlM[2];
			path = urlM[3].str();
		} else {
			res.status = 400;
			res.set_content(R"({"error":"Invalid URL"})", "application/json");
			return;
		}

		std::vector<std::pair<std::string, std::string>> headers;
		for (auto it = headersJ.begin(); it != headersJ.end(); ++it) {
			const std::string value = it.value().is_string() ? it.value().get<std::string>() : it.value().dump();
			headers.emplace_back(it.key(), value);
		}

		if (method != "GET" && method != "HEAD" && method != "POST" && method != "PUT" && method != "DELETE" && method != "OPTIONS" && method != "PATCH") {
			res.status = 400;
			res.set_content(R"({"error":"Unsupported HTTP method"})", "application/json");
			return;
		}

		auto proxiedRes = winHttpRequest(secure, host, path, method, headers, rBody);
		if (proxiedRes) {
			json responseJ;
			responseJ["c"] = proxiedRes->status;
			responseJ["r"] = proxiedRes->reason;
			responseJ["v"] = proxiedRes->version;

			json rHeadersJ;
			for (const auto& header : proxiedRes->headers) {
				rHeadersJ[header.first] = header.second;
			}
			responseJ["h"] = rHeadersJ;

			const auto contentType = proxiedRes->headerValue("Content-Type");
			if (contentType.find("application/json") == std::string::npos &&
				contentType.find("text/") == std::string::npos) { 
				responseJ["b"] = base64::to_base64(proxiedRes->body);
				responseJ["b64"] = true;
			} else {
				responseJ["b"] = proxiedRes->body;
			}

			res.status = 200;
			res.set_content(responseJ.dump(), "application/json");
		} else {
			res.status = 200;
			res.set_content("x", "text/plain");
		}
		return;
	}

	if (cType == "qtp") { 
		if (!body.contains("pid")  || !body.contains("t") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}
		const std::string pid = body["pid"];
		const std::string type = body["t"];

		std::lock_guard<std::mutex> lock(clientsMtx);
		for (const auto& client : Clients) {
			if (std::to_string(client->PID) == pid) {
				if (type == "g") { 
					res.status = 200;
					res.set_content(client->TeleportQueue, "text/plain");
					return;
				} else if (type == "s") { 

					if (!body.contains("ct")) {
						res.status = 400;
						res.set_content(R"({"error":"Missing required fields"})", "application/json");
						return;
					}
					const std::string source = body["ct"];

					res.status = 200;
					client->TeleportQueue = source;
					return;
				}
				res.status = 400;
				res.set_content(R"({"error":"Invalid queue on teleport request"})", "application/json");
			}
		}

		res.status = 400;
		res.set_content(R"({"error":"Client with the given PID was not found"})", "application/json");
		return;
	}

	if (cType == "btc") { 
		if (!body.contains("pid")  || !body.contains("cn") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}
		const std::string pid = body["pid"];
		const std::string containerName = body["cn"];

		std::lock_guard<std::mutex> lock(clientsMtx);
		for (const auto& client : Clients) {
			if (std::to_string(client->PID) == pid) {
				const std::string bytecode = client->GetBytecode(containerName);

				res.status = 200;
				res.set_content(bytecode, "text/plain");
				return;
			}
		}

		res.status = 400;
		res.set_content(R"({"error":"Client with the given PID was not found"})", "application/json");
		return;
	}

	if (cType == "rc") { 
		if (!body.contains("t") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}
		const std::string type = body["t"];

		if (type == "cls") { 
			if (console_active) {
				system("cls");
			}
			return;
		}

		if (type == "crt") { 
			activate_console();
			return;
		}

		if (type == "dst") { 
			if (console_active) {
				console_active = false;
				FreeConsole();
			}
			return;
		}

		if (!body.contains("ct") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		if (type == "prt") { 
			activate_console();
			std::string text = body["ct"];
			text = base64::from_base64(text); 
			std::cout << text << std::endl;
		}

		if (type == "ttl") { 
			const std::string title = body["ct"];
			SetConsoleTitleA(title.c_str());
		}

		res.status = 200;
		return;
	}

	if (cType == "ax") { 
		std::string content;
		std::filesystem::path xenoDir = std::filesystem::current_path().parent_path();
		std::filesystem::path autoexecDir = xenoDir / "autoexec";
		if (!std::filesystem::exists(autoexecDir)) {
			std::filesystem::create_directory(autoexecDir);
		}
		if (!std::filesystem::is_directory(autoexecDir)) {
			std::filesystem::remove(autoexecDir);
			std::filesystem::create_directory(autoexecDir);
		}

		for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(autoexecDir)) {
			if (!entry.is_regular_file())
				continue;

			std::ifstream file(entry.path());
			if (file.is_open()) {
				std::string file_contents((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
				if (compilable(file_contents) == "success") {
					content += "task.spawn(function(...)" + file_contents + "\nend)\n";
				}
				file.close();
			}
		}

		res.status = 200;
		res.set_content(content, "text/plain");
		return;
	}

	if (cType == "hw") { 
		std::string hwid;
		HW_PROFILE_INFO hwProfileInfo;

		if (GetCurrentHwProfile(&hwProfileInfo)) {
			std::wstring wHWID = hwProfileInfo.szHwProfileGuid;
			hwid = std::string(wHWID.begin(), wHWID.end());
		}

		res.status = 200;
		res.set_content(hwid, "text/plain");
		return;
	}

	if (cType == "adr") { 
		if (!body.contains("cn")  || !body.contains("pid") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string containerName = body["cn"];
		const std::string pid = body["pid"];

		std::lock_guard<std::mutex> lock(clientsMtx);
		for (const auto& client : Clients) {
			if (std::to_string(client->PID) == pid) {
				const std::uintptr_t address = client->GetObjectValuePtr(containerName);

				res.status = 200;
				res.set_content(std::to_string(address), "text/plain");
				return;
			}
		}

		res.status = 400;
		res.set_content(R"({"error":"Client with the given PID was not found"})", "application/json");
		return;
	}

	if (cType == "spf") { 
		if (!body.contains("cn")  || !body.contains("pid")  || !body.contains("adr") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string containerName = body["cn"];
		const std::string pid = body["pid"];
		const std::string newAddressStr = body["adr"];
		const std::uintptr_t newAddress = static_cast<std::uintptr_t>(std::stoull(newAddressStr));

		std::lock_guard<std::mutex> lock(clientsMtx);
		for (const auto& client : Clients) {
			if (std::to_string(client->PID) == pid) {
				client->SpoofInstance(containerName, newAddress);

				res.status = 200;
				return;
			}
		}

		res.status = 400;
		res.set_content(R"({"error":"Client with the given PID was not found"})", "application/json");
		return;
	}

	if (cType == "clt") { 
		if (!body.contains("gd") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string guid = body["gd"];
		const std::string username = body["n"];

		std::lock_guard<std::mutex> lock(clientsMtx);
		for (const auto& client : Clients) {
			if (client->GUID == guid || client->Username == username) {
				res.status = 200;
				res.set_content(std::to_string(client->PID), "text/plain");
				return;
			}
		}

		res.status = 400;
		return;
	}

	if (cType == "gb") { 
		if (!body.contains("t")  || !body.contains("n") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string type = body["t"];
		const std::string gName = body["n"];
		if (type == "s") { 
			if (!body.contains("v")  || !body.contains("vt") ) {
				res.status = 400;
				res.set_content(R"({"error":"Missing required fields"})", "application/json");
				return;
			}

			const std::string val = body["v"];
			const std::string valType = body["vt"];

			Globals[gName] = { {"d", val}, {"t", valType} };

			res.status = 200;
			return;
		} else if (type == "g") { 
			res.status = 200;
			if (Globals.find(gName) != Globals.end()) {
				res.set_content(Globals[gName].dump(), "application/json");
				return;
			} else {
				res.set_content(R"({"d":null,"t":null})", "application/json");
				return;
			}
		}

		res.status = 400;
		res.set_content(R"({"error":"Invalid globals request"})", "application/json");
		return;
	}

	if (cType == "um") { 
		if (!body.contains("cn")  || !body.contains("pid") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string containerName = body["cn"];
		const std::string pid = body["pid"];

		std::lock_guard<std::mutex> lock(clientsMtx);
		for (const auto& client : Clients) {
			if (std::to_string(client->PID) == pid) {
				client->UnlockModule(containerName);

				res.status = 200;
				return;
			}
		}

		res.status = 400;
		res.set_content(R"({"error":"Client with the given PID was not found"})", "application/json");
		return;
	}

	if (cType == "prp") { 
		if (!body.contains("cn")  || !body.contains("pid") ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}

		const std::string containerName = body["cn"];
		const std::string pid = body["pid"];

		std::lock_guard<std::mutex> lock(clientsMtx);
		for (const auto& client : Clients) {
			if (std::to_string(client->PID) == pid) {
				json Properties = client->GetProperties(containerName);

				res.status = 200;
				res.set_content(Properties.dump(), "application/json");
				return;
			}
		}

		res.status = 400;
		res.set_content(R"({"error":"Client with the given PID was not found"})", "application/json");
		return;
	}

	if (cType == "misc") { 
		if (!body.contains("op") || !body.contains("p") || !body.contains("pid")) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}
		const std::string operation = body["op"];
		std::string payload = body["p"];
		const std::string pid = body["pid"];
		if (operation == "lz4compress" || operation == "lz4decompress")
			payload = base64::from_base64(payload);

		std::lock_guard<std::mutex> lock(clientsMtx);
		for (const auto& client : Clients) {
			if (std::to_string(client->PID) == pid) {
				try {
					res.status = 200;
					res.set_content(client->HandleMiscRequest(operation, payload), "text/plain");
				} catch (const std::exception& e) {
					res.status = 400;
					res.set_content("{\"error\":\"" + std::string(e.what()) + "\"}", "application/json");
				}
				return;
			}
		}

		res.status = 400;
		res.set_content(R"({"error":"Client with the given PID was not found"})", "application/json");
		return;
	}

	res.status = 400;
	res.set_content(R"({"error":"Invalid value for the field 'c'"})", "application/json");
};

void setup_connection()
{
	Server svr;
	if (!svr.is_valid()) {
		std::cerr << "Server could not be started\n";
		return;
	}

	std::filesystem::path mainDir;
	std::filesystem::path workspaceDir;

	char mainPath[MAX_PATH];
	GetModuleFileNameA(NULL, mainPath, MAX_PATH);

	mainDir = std::filesystem::path(mainPath).parent_path();
	workspaceDir = mainDir / "workspace";
	if (!std::filesystem::exists(workspaceDir)) {
		std::filesystem::create_directory(workspaceDir);
	}
	if (!std::filesystem::is_directory(workspaceDir)) {
		std::filesystem::remove(workspaceDir);
		std::filesystem::create_directory(workspaceDir);
	}

	std::filesystem::current_path(workspaceDir);

	svr.Post("/send", [](const Request& req, Response& res) {
		json body;
		try {
			body = json::parse(req.body);
		} catch (json::parse_error&) {
			res.status = 400;
			res.set_content(R"({"error":"Invalid JSON"})", "application/json");
			return;
		}

		if (body.empty()) {
			res.status = 400;
			res.set_content(R"({"error":"Empty JSON"})", "application/json");
			return;
		}

		if (!body.contains("c")) {
			res.status = 400;
			res.set_content(R"({"error":"Missing 'c' field"})", "application/json");
		}
		serve(res, body);
	});

	svr.Post("/writefile", [](const Request& req, Response& res) {
		if (!req.has_param("p")  || req.body.empty() ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}
		const std::string path = req.get_param_value("p");
		const std::string_view content = req.body;

		if (content.size() > MAX_FILE_SIZE) {
			res.status = 400;
			res.set_content(R"({"error":"File exceeds 10 Mb"})", "application/json");
			return;
		}

		const std::string pathError = safeWritePathError(path);
		if (!pathError.empty()) {
			res.status = 400;
			res.set_content("{\"error\":\"" + pathError + "\"}", "application/json");
			return;
		}

		if (std::filesystem::is_directory(path)) {
			res.status = 400;
			res.set_content(R"({"error":"Given path is a directory and not a file"})", "application/json");
			return;
		}

		if (!ensureSafeParentDirectory(path)) {
			res.status = 500;
			res.set_content(R"({"error":"Failed to create folder"})", "application/json");
			return;
		}

		std::ofstream file(path, std::ios::trunc | std::ios::binary);
		if (!file) {
			res.status = 500;
			res.set_content(R"({"error":"Could not open the given file"})", "application/json");
			return;
		}

		file.write(content.data(), static_cast<std::streamsize>(content.size()));
		file.close();
		if (!file) {
			res.status = 500;
			res.set_content(R"({"error":"Failed to write file"})", "application/json");
			return;
		}

		res.status = 200;
		return;
	});

	svr.Post("/compilable", [](const Request& req, Response& res) {
		if (req.body.empty() ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}
		const std::string source = req.body;
		bool returnBytecode = false;

		if (req.has_param("btc"))
			returnBytecode = true;

		res.status = 200;
		res.set_content(compilable(source, returnBytecode), "text/plain");
	});

	svr.Post("/loadstring", [](const Request& req, Response& res) {
		if (!req.has_param("n")  || !req.has_param("pid")  || !req.has_param("cn")  || req.body.empty() ) {
			res.status = 400;
			std::cout << req.has_param("n") << std::endl;
			std::cout << req.has_param("pid") << std::endl;
			std::cout << req.has_param("cn") << std::endl;
			std::cout << !req.body.empty() << std::endl;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}
		const std::string source = req.body;
		const std::string scriptName = req.get_param_value("n");
		const std::string pid = req.get_param_value("pid");
		const std::string chunkName = req.get_param_value("cn");

		std::lock_guard<std::mutex> lock(clientsMtx);
		for (const auto& client : Clients) {
			if (std::to_string(client->PID) == pid) {
				bool success = client->loadstring(source, scriptName, chunkName);
				if (!success) {
					res.status = 400;
					res.set_content(R"({"error":"An error occurred with loadstring"})", "application/json");
				}

				res.status = 200;
				return;
			}
		}

		res.status = 400;
		res.set_content(R"({"error":"Client with the given PID was not found"})", "application/json");
		return;
	});

	svr.Post("/setclipboard", [](const Request& req, Response& res) {
		if (req.body.empty() ) {
			res.status = 400;
			res.set_content(R"({"error":"Missing required fields"})", "application/json");
			return;
		}
		const std::string content = req.body;

		if (!OpenClipboard(nullptr)) {
			res.status = 400;
			res.set_content(R"({"error":"Failed to open clipboard"})", "application/json");
			return;
		}

		EmptyClipboard();
		HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, content.size() + 1);

		if (!hMem) {
			res.status = 400;
			res.set_content(R"({"error":"Failed to set clipboard | 1"})", "application/json");
			return;
		}

		char* pMem = static_cast<char*>(GlobalLock(hMem));
		if (!pMem) {
			GlobalFree(hMem);
			CloseClipboard();

			res.status = 400;
			res.set_content(R"({"error":"Failed to set clipboard | 2"})", "application/json");
			return;
		}

		std::copy(content.begin(), content.end(), pMem);
		pMem[content.size()] = '\0';
		GlobalUnlock(hMem);
		SetClipboardData(CF_TEXT, hMem);
		CloseClipboard();

		res.status = 200;
		return;
	});

	svr.set_exception_handler([](const Request& req, Response& res, std::exception_ptr ep) {
		std::string errorMessage;
		try {
			std::rethrow_exception(ep);
		} catch (std::exception& e) {
			errorMessage = e.what();
		} catch (...) {
			errorMessage = "Unknown Exception";
		}
		res.set_content("{\"error\":\"" + errorMessage + "\"}", "application/json");
		res.status = 500;
	});

	svr.listen("localhost", 19283);
}