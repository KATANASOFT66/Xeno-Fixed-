#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <atomic>
#include <cstdint>
#include <vector>




class RemoteInjector
{
public:
	bool initialize(HANDLE process_handle, uintptr_t module_base);
	bool fire(const std::vector<uint8_t>& code);

	uintptr_t alloc_remote(size_t size, DWORD protect);
	bool write_remote(uintptr_t address, const void* data, size_t size);
	bool read_remote(uintptr_t address, void* out, size_t size);
	void free_remote(uintptr_t address);

	void disable() noexcept { m_disabled.store(true); }
	bool disabled() const noexcept { return m_disabled.load(); }
	bool ready() const noexcept { return m_process != nullptr && m_completion_handle != nullptr && !m_disabled.load(); }

private:
	HANDLE find_io_completion_handle(HANDLE process_handle);

	HANDLE m_process = nullptr;
	uintptr_t m_base = 0;
	HANDLE m_completion_handle = nullptr;
	std::atomic_bool m_disabled{ false };
};
