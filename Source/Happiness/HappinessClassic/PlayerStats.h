#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PlayerStats.generated.h"

class UHappinessSaveGame;
class UPuzzle;
struct FFreePlaySaveData;
struct FIconSetSaveData;

USTRUCT()
struct FPlayerStatsData
{
	GENERATED_BODY()
	UPROPERTY(SaveGame) int32 Version = 0;
	UPROPERTY(SaveGame) int64 PuzzlesCompleted = 0;
	UPROPERTY(SaveGame) int64 TokensCollected = 0;
	UPROPERTY(SaveGame) int64 InterstitialsViewed = 0;
	UPROPERTY(SaveGame) double BannerSeconds = 0.0;

	/** Only recorded history can be recovered; old lesson solve/ad counts were not saved. */
	void Upgrade(const FFreePlaySaveData& FreePlay, const FIconSetSaveData& IconSets);
};

struct FPlayerCompletion
{
	float Lessons = 0.f, Campaign = 0.f, Mastery = 0.f, IconSets = 0.f;
	float Overall() const { return .10f * Lessons + .50f * Campaign + .30f * Mastery + .10f * IconSets; }
};

/** Lifetime counters, kept in the main save and portable backups. */
UCLASS()
class HAPPINESS_API UPlayerStatsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	static UPlayerStatsSubsystem* Get(const UObject* Context);
	static UPlayerStatsSubsystem* GetInstance() { return Instance.Get(); }
	static FPlayerCompletion GetCompletion(const UObject* Context);
	const FPlayerStatsData& GetSaveData() const { return Data; }
	void Restore(const UHappinessSaveGame& Save);
	bool RecordPuzzle(UPuzzle* Puzzle);
	void RecordToken();
	void RecordInterstitial();
	void AddBannerSeconds(float Seconds);
	void Flush();
#if WITH_EDITOR
	static bool TestStats(FString& Report);
#endif
private:
	FPlayerStatsData Data;
	bool bDirty = false;
	static TWeakObjectPtr<UPlayerStatsSubsystem> Instance;
};
