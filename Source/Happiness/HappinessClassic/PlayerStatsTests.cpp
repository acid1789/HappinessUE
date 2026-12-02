#include "PlayerStats.h"

#if WITH_EDITOR
#include "FreePlaySettings.h"
#include "HappinessSaveGame.h"
#include "IconSets.h"
#include "Puzzle.h"
#include "Engine/GameInstance.h"
#include "UObject/StrongObjectPtr.h"

bool UPlayerStatsSubsystem::TestStats(FString& Report)
{
	int32 Failures = 0;
	auto Check = [&](bool Passed, const TCHAR* Name)
	{
		Report += FString::Printf(TEXT("%s: %s\n"), Passed ? TEXT("PASS") : TEXT("FAIL"), Name);
		if (!Passed) ++Failures;
	};
	FFreePlaySaveData Free;
	Free.SolvedPuzzles = 27;
	FIconSetSaveData Icons;
	Icons.Tokens = 2; Icons.RedeemedSets = {TEXT("Birds"), TEXT("SeaLife")};
	FPlayerStatsData Legacy;
	Legacy.Upgrade(Free, Icons);
	Check(Legacy.PuzzlesCompleted == 27 && Legacy.TokensCollected == 4, TEXT("recover recorded solves and held/spent token history"));
	Free.SolvedPuzzles = 100;
	Legacy.Upgrade(Free, Icons);
	Check(Legacy.PuzzlesCompleted == 27, TEXT("legacy migration runs only once"));
	FPlayerCompletion Completion;
	Completion.Lessons = Completion.Campaign = Completion.Mastery = Completion.IconSets = 1.f;
	Check(FMath::IsNearlyEqual(Completion.Overall(), 1.f), TEXT("all completion categories total 100 percent"));
	Completion = {}; Completion.Campaign = 1.f;
	Check(FMath::IsNearlyEqual(Completion.Overall(), .5f), TEXT("Campaign contributes 50 percent"));
	Completion = {}; Completion.Mastery = 1.f;
	Check(FMath::IsNearlyEqual(Completion.Overall(), .3f), TEXT("Mastery contributes 30 percent"));

	// An uninitialized isolated subsystem never flushes to the player's saves.
	TStrongObjectPtr<UGameInstance> Game(NewObject<UGameInstance>());
	TStrongObjectPtr<UPlayerStatsSubsystem> Stats(NewObject<UPlayerStatsSubsystem>(Game.Get()));
	TStrongObjectPtr<UPuzzle> Puzzle(NewObject<UPuzzle>());
	Puzzle->m_iSize = 3;
	Puzzle->m_Rows.Init(FPuzzleRow(3), 3);
	for (int32 Row = 0; Row < 3; ++Row)
		for (int32 Column = 0; Column < 3; ++Column) Puzzle->m_Solution.Add((Row + Column) % 3);
	auto Fill = [&]()
	{
		for (int32 Row = 0; Row < 3; ++Row)
			for (int32 Column = 0; Column < 3; ++Column)
			{
				FPuzzleCell& Cell = Puzzle->m_Rows[Row].m_Cells[Column];
				Cell.m_iFinalIcon = (Row + Column) % 3;
				Cell.m_bValues.Init(false, 3); Cell.m_bValues[Cell.m_iFinalIcon] = true;
			}
	};
	Check(!Stats->RecordPuzzle(Puzzle.Get()), TEXT("unfinished board does not count"));
	Fill();
	Check(Stats->RecordPuzzle(Puzzle.Get()) && Stats->Data.PuzzlesCompleted == 1, TEXT("solved board increments lifetime count"));
	Check(!Stats->RecordPuzzle(Puzzle.Get()) && Stats->Data.PuzzlesCompleted == 1, TEXT("repeated end-screen requests do not double count"));
	Puzzle->ResetBoard(); Fill();
	Check(!Stats->RecordPuzzle(Puzzle.Get()), TEXT("internal board resets preserve the counted guard"));
	Puzzle->Reset(); Fill();
	Check(Stats->RecordPuzzle(Puzzle.Get()) && Stats->Data.PuzzlesCompleted == 2, TEXT("a restarted and solved play counts again"));
	Stats->RecordToken(); Stats->RecordToken();
	Check(Stats->Data.TokensCollected == 2, TEXT("lifetime tokens count rewards independently of inventory"));
	Stats->RecordInterstitial();
	Check(Stats->Data.InterstitialsViewed == 1, TEXT("confirmed interstitial event increments count"));
	Stats->AddBannerSeconds(.1f); Stats->AddBannerSeconds(.2f); Stats->AddBannerSeconds(-10.f); Stats->AddBannerSeconds(10.f);
	Check(FMath::IsNearlyEqual(Stats->Data.BannerSeconds, .55, .000001), TEXT("banner time excludes negative time and caps background hitches"));
	TStrongObjectPtr<UHappinessSaveGame> Imported(NewObject<UHappinessSaveGame>());
	Imported->Statistics = Stats->Data;
	Imported->Statistics.Version = 1;
	Stats->RecordToken();
	Stats->Restore(*Imported);
	Check(Stats->Data.TokensCollected == 2 && Stats->Data.PuzzlesCompleted == 2, TEXT("import replaces live statistics rather than retaining the old counters"));
	Report += FString::Printf(TEXT("Player stats regression: %d failures\n"), Failures);
	return Failures == 0;
}
#endif
