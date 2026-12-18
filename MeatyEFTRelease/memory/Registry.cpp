#include "pch.h"
#include "Registry.h"
#include "Memory.h"

std::string c_registry::QueryValue(const char* path, e_registry_type type)
{
	if (!mem.vHandle)
		return "";

	BYTE buffer[0x128];
	DWORD _type = static_cast<DWORD>(type);
	DWORD size = sizeof(buffer);

	if (!VMMDLL_WinReg_QueryValueExU(mem.vHandle, const_cast<LPSTR>(path), &_type, buffer, &size))
	{
		LOG("[!] failed QueryValueExU call\n");
		return "";
	}
	//TODO: implement something nicer & better than this.
	if (type == e_registry_type::dword)
	{
		DWORD dwordValue = *reinterpret_cast<DWORD*>(buffer);
		return std::to_string(dwordValue);
	}
	const std::wstring wstr(reinterpret_cast<wchar_t*>(buffer));
	if (wstr.empty())
		return "";

	const int utf8Size = WideCharToMultiByte(
		CP_UTF8,
		0,
		wstr.data(),
		static_cast<int>(wstr.size()),
		nullptr,
		0,
		nullptr,
		nullptr);
	if (utf8Size <= 0)
		return "";

	std::string utf8(static_cast<size_t>(utf8Size), '\0');
	if (WideCharToMultiByte(
		CP_UTF8,
		0,
		wstr.data(),
		static_cast<int>(wstr.size()),
		utf8.data(),
		utf8Size,
		nullptr,
		nullptr) != utf8Size)
	{
		return "";
	}

	return utf8;
}
