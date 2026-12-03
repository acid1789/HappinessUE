#pragma once

#include "CoreMinimal.h"

/** Portable JSON backups of the player save and all four puzzle slots. */
class HAPPINESS_API FSaveTransfer
{
public:
	static bool ExportJson(FString& Json, FString& Error);
	/** Validates and backs up existing slots before replacing anything. Reload the map after success. */
	static bool ImportJson(const FString& Json, FString& Error);
	/** Parses and validates without changing the running game or disk. */
	static bool ValidateJson(const FString& Json, FString& Error);
	/** Headerless DEFLATE of UTF-8 JSON. Both compressed and expanded sizes are limited to 8 MB. */
	static bool EncodeFile(const FString& Json, TArray<uint8>& Bytes, FString& Error);
	static bool DecodeFile(const TArray<uint8>& Bytes, FString& Json, FString& Error);
#if WITH_EDITOR
	/** In-memory regression tests; never reads or writes the player's save files. */
	static bool TestJson(FString& Report);
#endif
};
