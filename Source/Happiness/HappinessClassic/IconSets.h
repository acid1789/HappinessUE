#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "IconSets.generated.h"

class UTexture2D;

/** When an unlockable icon set becomes available */
UENUM()
enum class EIconSetUnlock : uint8
{
	/** Every lesson is completed (Campaign mode unlocked) */
	LessonsCompleted,
	/** Every lesson's Campaign mode final is completed (Master Mode not needed) */
	CampaignCompleted,
	/** Every lesson's Master Mode stages are completed */
	MasterCompleted,
	/** Not unlockable yet: shown locked ("Coming Soon") until it gets a way to unlock */
	ComingSoon,
	/**
	 * Bought in the store on phones (UIconSetStoreSubsystem), on once bought; on PC unlocked from the start, but off
	 * until the player turns it on
	 */
	Purchase,
};

USTRUCT()
struct FIconSetUnlock
{
	GENERATED_BODY()

	/** A DA_IconSet */
	UPROPERTY(EditAnywhere, Category = "Icon Sets")
	TObjectPtr<UPrimaryDataAsset> IconSet;

	UPROPERTY(EditAnywhere, Category = "Icon Sets")
	EIconSetUnlock Unlock = EIconSetUnlock::LessonsCompleted;

	/** Left out of the icon sets screen until it is unlocked (a surprise); otherwise shown locked, with the reason */
	UPROPERTY(EditAnywhere, Category = "Icon Sets")
	bool bHiddenUntilUnlocked = false;

	/** What the icon sets screen says it takes to unlock; empty for the unlock condition's own text */
	UPROPERTY(EditAnywhere, Category = "Icon Sets")
	FText LockedReason;
};

/**
 * DA_IconSetUnlocks (/Game/Happiness/IconSets): the icon sets the player can unlock beyond the default collection.
 * Always cooked (DefaultGame.ini's Asset Manager rules), and the sets it references with it.
 */
UCLASS()
class HAPPINESS_API UIconSetUnlocks : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Icon Sets")
	TArray<FIconSetUnlock> IconSets;

	/** The names the icon sets screen shows, by set Id (DA_IconSet's Id); a set without one shows its Id, spaced out */
	UPROPERTY(EditAnywhere, Category = "Icon Sets")
	TMap<FName, FText> SetNames;
};

/** The player's icon set choices, in the game save */
USTRUCT()
struct FIconSetSaveData
{
	GENERATED_BODY()

	/** Sets the player turned off (their Ids): new puzzles don't use them */
	UPROPERTY(SaveGame)
	TArray<FName> DisabledSets;

	/** Sets that start off (Purchase sets) the player turned on, or bought */
	UPROPERTY(SaveGame)
	TArray<FName> EnabledSets;

	/** Icon set tokens the player has, not yet redeemed (a rare reward for finishing a puzzle) */
	UPROPERTY(SaveGame)
	int32 Tokens = 0;

	/** Purchase sets unlocked with a token (their Ids): unlocked like bought ones, without the store */
	UPROPERTY(SaveGame)
	TArray<FName> RedeemedSets;
};

/** One set on the icon sets screen */
struct FIconSetEntry
{
	UPrimaryDataAsset* IconSet = nullptr;
	FName Id;
	FText Name;
	bool bUnlocked = false;
	/** Unlocked and not turned off */
	bool bEnabled = false;
	/** Why it is locked (when it is) */
	FText LockedReason;
	/** Locked, and can be bought (a Purchase set on a phone): tapping it opens the store */
	bool bForSale = false;
};

/**
 * The player's own icon set collection: the default collection's sets (PC_Happiness's SoftIconSetCollection), then
 * each unlocked set from DA_IconSetUnlocks. What's unlocked follows from the player's progress; the sets the player
 * turned off are saved (FIconSetSaveData), and new puzzles pick their sets from the rest (IsIconSetEnabled).
 */
UCLASS()
class HAPPINESS_API UIconSetSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** A puzzle has up to 8 rows, one set each: the player can't turn off sets below this */
	static constexpr int32 MinEnabledSets = 8;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UIconSetSubsystem* Get(const UObject* WorldContextObject);
	static UIconSetSubsystem* GetInstance() { return Instance.Get(); }

	/**
	 * A DA_IconSetCollection like DefaultCollection, with the unlocked sets added after its own. It stays up to date:
	 * sets unlocked later are added to it. PC_Happiness uses it in place of the default collection (BeginPlay).
	 * It holds every unlocked set, turned off or not, so a saved puzzle always finds its sets.
	 */
	UFUNCTION(BlueprintCallable, Category = "Icon Sets", meta = (WorldContext = "WorldContextObject", DeterminesOutputType = "DefaultCollection"))
	static UPrimaryDataAsset* GetPlayerCollection(const UObject* WorldContextObject, UPrimaryDataAsset* DefaultCollection);

	/**
	 * Whether a new puzzle may use IconSet (PC_Happiness's SelectRandomIconSets): true unless the player turned it
	 * off. If somehow fewer than MinEnabledSets are left on, every set is.
	 */
	UFUNCTION(BlueprintPure, Category = "Icon Sets", meta = (WorldContext = "WorldContextObject"))
	static bool IsIconSetEnabled(const UObject* WorldContextObject, const UObject* IconSet);

	/** An icon set's (DA_IconSet's) name, as the icon sets screen shows it (the cell dialog's heading) */
	UFUNCTION(BlueprintPure, Category = "Icon Sets", meta = (WorldContext = "WorldContextObject"))
	static FText GetIconSetName(const UObject* WorldContextObject, const UObject* IconSet);

	bool IsUnlocked(const FIconSetUnlock& Unlock) const;

	/** The sets the icon sets screen shows: the default ones, then each unlockable one that is unlocked or not hidden */
	TArray<FIconSetEntry> GetEntries() const;

	/** Unlocked fraction, including hidden rewards and disabled sets; excludes Coming Soon sets. */
	float GetCompletionFraction() const;

	/** How many unlocked sets are on */
	int32 GetNumEnabled() const;

	/** The Ids of the sets bought in the store (the Purchase condition) */
	TArray<FName> GetPurchaseSetIds() const;

	/** Turn an unlocked set on or off (saved). False, and nothing changes, when it would leave too few on. */
	bool SetEnabled(const UObject* IconSet, bool bEnabled);

	/** An icon set's (DA_IconSet's) Id */
	static FName GetSetId(const UObject* IconSet);

	/** An icon set's icon textures */
	static TArray<UTexture2D*> GetIconTextures(const UObject* IconSet);

	const FIconSetSaveData& GetSaveData() const { return Data; }

	/**
	 * Chance of an icon set token for finishing a puzzle, from its size and difficulty (a table: 1 in 960 for 3x3 Easy
	 * up to 1 in 24 for 8x8 Hard), times TokenMasterBonus for a Master Mode stage. Fixed per puzzle, so solve time
	 * doesn't matter. Set for every store set to take roughly 500 hours of play.
	 */
	static constexpr float TokenMasterBonus = 1.4f;
	static float GetTokenChance(int32 Size, int32 Difficulty, bool bMaster = false);

	/** Roll for a token for a solved puzzle of this size and difficulty. True if one was won: it's added and saved. */
	bool RollForToken(int32 Size, int32 Difficulty, bool bMaster = false);

	/** A Purchase set is still locked: something a token could unlock */
	bool HasRedeemableSet() const;

	/** Icon set tokens the player has */
	int32 GetTokens() const { return Data.Tokens; }

	/** Change the token count (saved); for development */
	void SetTokens(int32 Count);

	/** Spend a token on a Purchase set the player doesn't have: it unlocks (and is on), saved. False if it can't. */
	bool RedeemToken(FName SetId);

	/** The next roll wins (development) */
	bool bForceNextToken = false;

	/** Fired when a set is turned on or off */
	FSimpleMulticastDelegate OnEnabledChanged;

	/**
	 * Sets from DA_IconSetUnlocks (by Id) to have in the player's collection even while locked, so a puzzle can show
	 * them (the tutorial's, UCampaignSubsystem::StartTutorial); empty to stop. They don't count as unlocked anywhere
	 * else: the icon sets screen, GetNumEnabled. A borrowed set is in no new random puzzle while that puzzle uses
	 * fixed icons, and the tutorial drops them before any other puzzle starts.
	 */
	void SetBorrowedSets(const TArray<FName>& Ids);

private:
	friend class FSaveTransfer;
	/** Rebuild the player's collection's sets: the default ones, then the unlocked ones */
	UFUNCTION()
	void Refresh();

	UIconSetUnlocks* GetUnlocks() const;
	/** The set (by Id) is on: not turned off, or for sets that start off (Purchase), turned on */
	bool IsSetOn(FName Id) const;
	bool StartsOff(FName Id) const;
	/** A set just bought: on */
	void HandleSetOwned(FName Id);
	TArray<UObject*> GetSets(const UObject* Collection) const;
	FText GetSetName(const UObject* IconSet) const;

	UPROPERTY()
	TObjectPtr<UPrimaryDataAsset> DefaultCollection;

	UPROPERTY()
	TObjectPtr<UPrimaryDataAsset> PlayerCollection;

	UPROPERTY()
	TObjectPtr<UIconSetUnlocks> Unlocks;

	FIconSetSaveData Data;

	/** SetBorrowedSets' Ids, and those of them Refresh added to the player's collection only for that */
	TArray<FName> BorrowedSets;
	TArray<FName> BorrowedOnly;

	static TWeakObjectPtr<UIconSetSubsystem> Instance;
};
