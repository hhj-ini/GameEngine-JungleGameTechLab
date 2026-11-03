#include "EnginePCH.h"
#include "FbxPath.h"
#include <cwchar>

FString FbxPath::ToString(const fs::path& Path)
{
	const auto Value = Path.generic_u8string();
	return FString(Value.begin(), Value.end());
}

bool FbxPath::GetAssetKey(const FString& Input, FString& Key, FString& Error, bool bMustExist)
{
	std::error_code Ec;
	const fs::path Root = fs::canonical("Assets", Ec);
	if (Ec) { Error = "Assets directory is not available"; return false; }
	const fs::path Path = bMustExist ? fs::canonical(FbxPath::FromString(Input), Ec) : fs::weakly_canonical(FbxPath::FromString(Input), Ec);
	if (Ec || Path.empty() || (bMustExist && !fs::is_regular_file(Path, Ec)))
	{ Error = "Asset file does not exist: " + Input; return false; }
	auto R = Root.begin(); auto P = Path.begin();
	for (; R != Root.end(); ++R, ++P)
	{
		if (P == Path.end() || _wcsicmp(R->c_str(), P->c_str()) != 0)
		{ Error = "Asset must be inside Assets: " + Input; return false; }
	}
	if (P == Path.end()) { Error = "Expected a file inside Assets"; return false; }
	fs::path Relative;
	for (; P != Path.end(); ++P) Relative /= *P;
	Key = ToString(Relative);
	return true;
}

bool FbxPath::ResolveKey(const FString& Key, FString& Path, FString& Error)
{
	const fs::path Relative = FbxPath::FromString(Key);
	if (Relative.is_absolute() || Relative.has_root_name() || Key.empty())
	{ Error = "Invalid FBX asset key: " + Key; return false; }
	for (const auto& Part : Relative) if (Part == "..") { Error = "Invalid FBX asset key: " + Key; return false; }
	Path = ToString(fs::path("Assets") / Relative);
	FString Verified;
	return GetAssetKey(Path, Verified, Error, false);
}

uint64 FbxPath::StableHash(const FString& Value)
{
	uint64 Hash = 14695981039346656037ull;
	for (unsigned char Ch : Value) { Hash ^= Ch; Hash *= 1099511628211ull; }
	return Hash;
}

bool FbxPath::ResolveKey(const FString& Key, fs::path& Path, FString& Error)
{
	FString Value;
	if (!ResolveKey(Key, Value, Error)) return false;
	Path = FbxPath::FromString(Value);
	return true;
}

FString FbxPath::FileName(const FString& Input)
{
	FString Name = Input;
	for (char& C : Name)
		if (static_cast<unsigned char>(C) < 32 || FString("<>:\"/\\|?*").find(C) != FString::npos) C = '_';
	while (!Name.empty() && (Name.back() == ' ' || Name.back() == '.')) Name.pop_back();
	if (Name.size() > 100)
	{
		size_t End = 100;
		while (End > 0 && (static_cast<unsigned char>(Name[End]) & 0xc0) == 0x80) --End;
		Name.resize(End);
	}
	return Name.empty() ? FString("Unnamed") : Name;
}
