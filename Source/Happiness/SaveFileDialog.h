#pragma once

#include "CoreMinimal.h"

/** Native export share sheets on mobile and file pickers for import (Windows uses file dialogs). Result is JSON on import, empty on export; empty error/result means cancelled. */
namespace HappinessSaveFiles
{
	using FResult = TFunction<void(bool bSuccess, FString Json, FString Error)>;
	void Open(bool bExport, const FString& Json, FResult Result);
}
