#include "MasterPuzzlePool.h"

namespace
{
#include "MasterPuzzlePoolData.inl"

	constexpr uint32 MasterPoolPrefix = (1u << 28) | (1u << 27);
	constexpr int32 MasterPoolLessonCount = UE_ARRAY_COUNT(MasterPoolSeeds[0]);
	constexpr int32 MasterPoolStageCount = UE_ARRAY_COUNT(MasterPoolSeeds) / FMasterPuzzlePool::PuzzlesPerStage;
}

bool FMasterPuzzlePool::Find(int32 Seed, int32 Size, int32 Difficulty, ECampaignLesson Lesson, int32& SourceSeed)
{
	const uint32 Encoded = uint32(Seed);
	if (Size != 8 || (Encoded & MasterPoolPrefix) != MasterPoolPrefix)
		return false;
	const uint32 Group = (Encoded & ~MasterPoolPrefix) >> 6;
	const int32 LessonIndex = int32(Lesson) - 1;
	if (Group >= UE_ARRAY_COUNT(MasterPoolSeeds) || LessonIndex < 0 || LessonIndex >= MasterPoolLessonCount
		|| (Encoded & 63u) != uint32(Lesson) || Difficulty != 1 + int32(Group % MasterPoolStageCount))
		return false;

	SourceSeed = MasterPoolSeeds[Group][LessonIndex];
	return true;
}

#if WITH_EDITOR
#include "CampaignProgress.h"
#include "CampaignTree.h"
#include "Puzzle.h"
#include "UObject/StrongObjectPtr.h"

bool FMasterPuzzlePool::Test(FString& Report)
{
	int32 Failures = 0, Seeds = 0;
	const int32 First = UCampaignSubsystem::GetNumStagesFor(ECampaignMode::Campaign);
	for (int32 Column = 0; Column < UCampaignTree::GetNumColumns(); Column++)
	{
		for (ECampaignLesson Lesson : UCampaignTree::GetColumnLessons(Column))
		{
			for (int32 Stage = First; Stage < First + MasterPoolStageCount; Stage++)
			{
				TSet<int32> StageSeeds;
				const int32 Difficulty = UCampaignSubsystem::GetStageDifficultyFor(ECampaignMode::Campaign, Stage);
				for (int32 Counter = 0; Counter < PuzzlesPerStage; Counter++)
				{
					const int32 Seed = UCampaignSubsystem::GetGenerationSeed(ECampaignMode::Campaign, Lesson, Stage, Counter);
					int32 Source = 0;
					const bool bFound = Find(Seed, 8, Difficulty, Lesson, Source);
					const uint32 SourceGroup = (uint32(Source) & ~MasterPoolPrefix) >> 6;
					const bool bValid = bFound && !StageSeeds.Contains(Source)
						&& (uint32(Source) & MasterPoolPrefix) == MasterPoolPrefix && (Source & 63) == int32(Lesson)
						&& SourceGroup / MasterPoolStageCount < SamplesPerStage
						&& int32(SourceGroup % MasterPoolStageCount) == Stage - First;
					StageSeeds.Add(Source);
					if (!bValid)
					{
						Report += FString::Printf(TEXT("FAIL lesson=%d stage=%d counter=%d\n"), int32(Lesson), Stage, Counter);
						Failures++;
					}
					else
						Seeds++;
				}
				int32 Beyond = 0;
				if (Find(UCampaignSubsystem::GetGenerationSeed(ECampaignMode::Campaign, Lesson, Stage, PuzzlesPerStage), 8, Difficulty, Lesson, Beyond))
				{
					Report += TEXT("FAIL pool extends beyond 20\n");
					Failures++;
				}
			}
		}
	}
	const ECampaignLesson Lesson = ECampaignLesson::NextToEitherOr;
	const int32 Outside = UCampaignSubsystem::GetGenerationSeed(ECampaignMode::Campaign, Lesson, First + 1, PuzzlesPerStage);
	if (Outside != UCampaignSubsystem::GetGenerationSeed(ECampaignMode::Campaign, Lesson, First + 1, SamplesPerStage, false)
		|| UCampaignSubsystem::GetGenerationCandidates(ECampaignMode::Campaign, First + 1) != 1)
	{
		Report += TEXT("FAIL live fallback must skip all 100 samples and generate one candidate\n");
		Failures++;
	}
	// One selected seed and the first seed after exhaustion exercise both runtime paths. --verify checks all 760.
	for (const int32 Counter : { 0, PuzzlesPerStage })
	{
		const int32 Seed = UCampaignSubsystem::GetGenerationSeed(ECampaignMode::Campaign, Lesson, First + 1, Counter);
		int32 Source = Seed;
		Find(Seed, 8, 2, Lesson, Source);
		TStrongObjectPtr<UPuzzle> Puzzle(NewObject<UPuzzle>(GetTransientPackage()));
		if (!Puzzle->InitCampaign(Seed, 8, 2, Lesson, true, Candidates)
			|| Puzzle->bUsedMasterSeedPool != (Counter < PuzzlesPerStage) || Puzzle->m_iSeed != Seed
			|| Puzzle->m_Rand.GetInitialSeed() != Source || !Puzzle->RequiresLesson(Lesson))
		{
			Report += TEXT("FAIL selected-seed generation or live fallback\n");
			Failures++;
		}
	}
	Report += FString::Printf(TEXT("MASTERPOOL seeds=%d bytes=%d failures=%d; puzzle 21 uses live generation\n"),
		Seeds, int32(sizeof(MasterPoolSeeds)), Failures);
	return Failures == 0 && Seeds > 0;
}
#endif
