#pragma once
#include "Core/EngineString.h"
#include "Core/Types.h"
#include <filesystem>

namespace FbxPath
{
	FString ToString(const std::filesystem::path& Path);
	inline std::filesystem::path FromString(const FString& Value)
	{
		return std::filesystem::path(std::u8string(Value.begin(), Value.end()));
	}
	bool GetAssetKey(const FString& Path, FString& Key, FString& Error, bool bMustExist = true);
	bool ResolveKey(const FString& Key, FString& Path, FString& Error);
	bool ResolveKey(const FString& Key, std::filesystem::path& Path, FString& Error);
	uint64 StableHash(const FString& Value);
	FString FileName(const FString& Value);
}
