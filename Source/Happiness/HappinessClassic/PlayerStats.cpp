#include "PlayerStats.h"
#include "CampaignProgress.h"
#include "FreePlaySettings.h"
#include "HappinessSaveGame.h"
#include "IconSets.h"
#include "Puzzle.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"

TWeakObjectPtr<UPlayerStatsSubsystem> UPlayerStatsSubsystem::Instance;

void FPlayerStatsData::Upgrade(const FFreePlaySaveData& FreePlay, const FIconSetSaveData& IconSets)
{
	if (Version >= 1) return;
	PuzzlesCompleted = FMath::Max<int64>(PuzzlesCompleted, FreePlay.SolvedPuzzles);
	TokensCollected = FMath::Max<int64>(TokensCollected, int64(IconSets.Tokens) + IconSets.RedeemedSets.Num());
	Version = 1;
}

void UPlayerStatsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Instance = this;
	if (const UHappinessSaveGame* Save = UHappinessSaveGame::LoadFromSlot()) Restore(*Save);
	else Data.Version = 1;
}

void UPlayerStatsSubsystem::Deinitialize()
{
	Flush();
	if (Instance == this) Instance = nullptr;
	Super::Deinitialize();
}

UPlayerStatsSubsystem* UPlayerStatsSubsystem::Get(const UObject* Context)
{
	UGameInstance* Game = UGameplayStatics::GetGameInstance(Context);
	return Game ? Game->GetSubsystem<UPlayerStatsSubsystem>() : nullptr;
}

FPlayerCompletion UPlayerStatsSubsystem::GetCompletion(const UObject* Context)
{
	FPlayerCompletion Result;
	if (const UCampaignSubsystem* Campaign = UCampaignSubsystem::Get(Context))
	{
		Result.Lessons = Campaign->GetCompletionFraction(ECampaignMode::Lessons);
		Result.Campaign = Campaign->GetCompletionFraction(ECampaignMode::Campaign);
		Result.Mastery = Campaign->GetCompletionFraction(ECampaignMode::Campaign, true);
	}
	if (const UIconSetSubsystem* Icons = UIconSetSubsystem::Get(Context)) Result.IconSets = Icons->GetCompletionFraction();
	return Result;
}

void UPlayerStatsSubsystem::Restore(const UHappinessSaveGame& Save)
{
	Data = Save.Statistics;
	Data.Upgrade(Save.FreePlay, Save.IconSetChoices);
	bDirty = false;
}

bool UPlayerStatsSubsystem::RecordPuzzle(UPuzzle* Puzzle)
{
	if (!Puzzle || Puzzle->bStatsSolveRecorded || !Puzzle->IsSolved()) return false;
	Puzzle->bStatsSolveRecorded = true;
	++Data.PuzzlesCompleted;
	bDirty = true;
	Flush();
	return true;
}

void UPlayerStatsSubsystem::RecordToken()
{
	++Data.TokensCollected;
	bDirty = true;
	Flush();
}

void UPlayerStatsSubsystem::RecordInterstitial()
{
	++Data.InterstitialsViewed;
	bDirty = true;
	Flush();
}

void UPlayerStatsSubsystem::AddBannerSeconds(float Seconds)
{
	if (FMath::IsFinite(Seconds) && Seconds > 0.f)
	{
		Data.BannerSeconds += FMath::Min(Seconds, .25f);
		bDirty = true;
	}
}

void UPlayerStatsSubsystem::Flush()
{
	if (!bDirty || Instance.Get() != this) return;
	UHappinessSaveGame::SaveCurrentSettings();
	bDirty = false;
}
