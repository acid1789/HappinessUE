#pragma once

#include "CoreMinimal.h"
#include "CampaignLesson.h"

/** The top 20 of 100 individual Master candidates per stage; only their generation seeds are shipped. */
class FMasterPuzzlePool
{
public:
	static constexpr int32 PuzzlesPerStage = 20;
	static constexpr int32 SamplesPerStage = 100;
	static constexpr int32 Candidates = 1;
	static bool Find(int32 Seed, int32 Size, int32 Difficulty, ECampaignLesson Lesson, int32& SourceSeed);

#if WITH_EDITOR
	static bool Test(FString& Report);
#endif
};
