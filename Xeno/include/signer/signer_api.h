#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <filesystem>


class bytecode_signer
{
public:
	bool initialize(const std::filesystem::path& tables_dir);

	std::vector<uint8_t> sign_bytecode(const std::string& compiled_bytecode);

	
	std::vector<uint8_t> sign_bytecode_unpadded(const std::string& compiled_bytecode);

	bool verify_signed(const std::vector<uint8_t>& signed_bytecode);

	bool is_ready() const;

	std::string last_error() const;

private:
	void* m_impl = nullptr;
	std::string m_last_error;
	bool m_ready = false;
};

inline bytecode_signer* signer = new bytecode_signer();
