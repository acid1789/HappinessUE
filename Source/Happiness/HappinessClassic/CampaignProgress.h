#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "CampaignLesson.h"
#include "CampaignProgress.generated.h"

class UPuzzle;

/** Which track the lesson tree is being played in. Each has its own stages and progress. */
UENUM(BlueprintType)
enum class ECampaignMode : uint8
{
	/** Teaches each clue type: small boards, points per puzzle with hint penalties */
	Lessons,
	/** After every lesson is completed: each clue type again on bigger boards, one step per solved puzzle */
	Campaign,
};

/** One lesson's saved progress */
USTRUCT(BlueprintType)
struct FLessonProgress
{
	GENERATED_BODY()

	/** 0 to UCampaignSubsystem::GetMaxPoints(): points in Lessons, solved puzzles in Campaign */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Campaign")
	int32 Points = 0;

	/** Next seed to play for each stage. Every stage starts at seed 0 and advances when a puzzle is completed. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Campaign")
	TArray<int32> NextSeed;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Campaign")
	bool bFinalCompleted = false;

	/** Campaign mode only: Master Mode puzzles solved, 0 to UCampaignSubsystem::GetMasterMaxPoints().
	 *  Master Mode opens when the final is completed and doesn't count toward the campaign. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Campaign")
	int32 MasterPoints = 0;

	/** Master Mode has been shown to the player: the first time they open the clue from the tree after its final.
	 *  Until then nothing mentions it, not the end screen nor the popup that reopens after the puzzle. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Campaign")
	bool bMasterRevealed = false;

	/** Seconds spent on this lesson's puzzles, every stage together: counted while one is on the puzzle screen,
	 *  unsolved and not paused (UCampaignSubsystem::TickPlayTime) */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Campaign")
	float PlaySeconds = 0.f;
};

/** What finishing a lesson puzzle did */
USTRUCT(BlueprintType)
struct FLessonPuzzleResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	ECampaignLesson Lesson = ECampaignLesson::Given;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 Stage = 0;

	/** False if the finished board has mistakes: nothing is scored and the puzzle stays open to try again */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	bool bSolved = false;

	/** False when the puzzle had already been scored (finished again after a restart) */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	bool bFirstFinish = false;

	/** Any hint was used (-1) */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	bool bUsedHints = false;

	/** A hint was used on the lesson's clue (another -1) */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	bool bUsedLessonHint = false;

	/** The puzzle's score. Lessons: 1 to 3 (3 for completing it, -1 for using hints, another -1 for a lesson-clue
	 *  hint). Campaign: 1 for solving it. */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 Score = 0;

	/** A replay: not the stage that was earning points (an earlier stage, or in Master Mode not its current stage).
	 *  Next Puzzle then plays the same stage again (PrepareNextLessonPuzzle). */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	bool bReplay = false;

	/** Points added to the lesson; 0 when replaying an earlier stage or the final */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 PointsEarned = 0;

	/** Lesson points before this puzzle */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 PreviousPoints = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	int32 TotalPoints = 0;

	/** True if this puzzle's points unlocked the next stage (or the final) */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	bool bStageUnlocked = false;

	/** True the first time the final is completed; the next lessons in the tree unlock */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	bool bLessonCompleted = false;

	/** A Master Mode puzzle: PreviousPoints/TotalPoints/PointsEarned count Master Mode puzzles, not the campaign */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	bool bMaster = false;

	/** True the first time every Master Mode puzzle is solved */
	UPROPERTY(BlueprintReadOnly, Category = "Campaign")
	bool bMasterCompleted = false;
};

/** Campaign progress, stored in the normal game save (UHappinessSaveGame::Campaign) */
USTRUCT()
struct FCampaignSaveData
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TMap<ECampaignLesson, FLessonProgress> Lessons;

	/** Campaign mode's progress, kept apart from the lessons' */
	UPROPERTY(SaveGame)
	TMap<ECampaignLesson, FLessonProgress> CampaignLessons;

	/** The track being played; the session below belongs to it */
	UPROPERTY(SaveGame)
	ECampaignMode Mode = ECampaignMode::Lessons;

	// The lesson session and its open puzzle, so a reload resumes it
	UPROPERTY(SaveGame)
	bool bInSession = false;

	UPROPERTY(SaveGame)
	ECampaignLesson SessionLesson = ECampaignLesson::Given;

	UPROPERTY(SaveGame)
	int32 SessionStage = 0;

	/** A session puzzle has been started and not finished */
	UPROPERTY(SaveGame)
	bool bPuzzleOpen = false;

	UPROPERTY(SaveGame)
	int32 OpenSeed = 0;

	/** The tutorial puzzle was played to the end, or the player said No to it on the mode screen (it isn't offered
	 *  again at start) */
	UPROPERTY(SaveGame)
	bool bTutorialCompleted = false;

	/** Lessons whose own tutorial was played to its end, or turned down when the lesson first opened (it isn't offered
	 *  again; its popup's Tutorial button still plays it) */
	UPROPERTY(SaveGame)
	TArray<ECampaignLesson> LessonTutorialsDone;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCampaignProgressChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLessonPuzzleRequested, ECampaignLesson, Lesson, int32, Stage);

/**
 * Campaign progress: points, stages and seeds per lesson. Kept in the normal game save (SG_Happiness, whose
 * parent is UHappinessSaveGame); every SG_Happiness written to disk includes the current progress.
 *
 * Two tracks over the same lesson tree (ECampaignMode), each with its own progress:
 * - Lessons: stages 0-3 (3x3 easy, 3x3 normal, 4x4 easy, 4x4 normal), unlocked at 0/9/18/27 points, and a final
 *   (4x4 hard) at 36. A puzzle scores 3, less 1 for any hint and 1 more for a hint on the lesson's clue.
 * - Campaign, unlocked by completing every lesson: 4 puzzles of 5x5 normal, 1 of 5x5 hard, 4 of 6x6 normal,
 *   1 of 6x6 hard, 4 of 7x7 normal, 1 of 7x7 hard, then the final, 8x8 easy. Each solved puzzle is one step.
 * Only the current stage earns progress; earlier stages and the final can be replayed freely. Completing the
 * final completes that clue. The stage functions below describe the current mode's track.
 *
 * Master Mode (Campaign only) opens for a clue once its final is completed: 4 puzzles of 8x8 normal, then 4 of
 * 8x8 hard (unlocked by the first 4). They come after the final, numbered from GetFirstMasterStage(), and have
 * their own progress (FLessonProgress::MasterPoints) that doesn't count toward the campaign.
 *
 * Game flow: the lesson popup calls RequestLessonPuzzle. The game creates puzzles with InitPuzzleForPlay (classic or
 * lesson, depending on the session) and reports finished ones with HandlePuzzleFinished.
 */
UCLASS()
class HAPPINESS_API UCampaignSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// ---- Mode ----

	/** The track being played (Lessons outside a game) */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	static ECampaignMode GetMode();

	/** Switch track. A session in the other track ends. Broadcasts OnProgressChanged. */
	UFUNCTION(BlueprintCallable, Category = "Campaign")
	void SetMode(ECampaignMode NewMode);

	/** Campaign mode opens once every lesson is completed */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsCampaignModeUnlocked() const;

	/** Every lesson's Campaign mode final is completed, whatever the current mode (Master Mode doesn't count) */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsCampaignCompleted() const;

	// ---- Stage definitions (current mode) ----

	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetNumStages();

	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetFinalStage() { return GetNumStages() - 1; }

	/** Progress that completes the track up to the final */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetMaxPoints();

	/** Best score of one puzzle: 3 in Lessons, 1 in Campaign */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetMaxPuzzleScore();

	// ---- Master Mode (current mode; none in Lessons) ----

	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetNumMasterStages();

	/** Stage number of the first Master Mode stage: right after the final */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetFirstMasterStage() { return GetNumStages(); }

	UFUNCTION(BlueprintPure, Category = "Campaign")
	static bool IsMasterStage(int32 Stage);

	/** Master Mode puzzles that complete it */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetMasterMaxPoints();

	/** Master Mode puzzles solved to unlock a Master Mode stage */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetMasterStagePointsRequired(int32 Stage);

	UFUNCTION(BlueprintPure, Category = "Campaign")
	int32 GetMasterPoints(ECampaignLesson Lesson) const;

	/** Master Mode is open once the clue's final is completed (Campaign mode) */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsMasterUnlocked(ECampaignLesson Lesson) const;

	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsMasterCompleted(ECampaignLesson Lesson) const;

	/** Master Mode is unlocked and the player has been shown it (FLessonProgress::bMasterRevealed) */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsMasterRevealed(ECampaignLesson Lesson) const;

	/** The player opened the clue from the tree: from now on its Master Mode is shown, if unlocked. Saves. */
	UFUNCTION(BlueprintCallable, Category = "Campaign")
	void RevealMaster(ECampaignLesson Lesson);

	/** The Master Mode stage that currently counts */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	int32 GetCurrentMasterStage(ECampaignLesson Lesson) const;

	/** Every clue in the tree column has completed Campaign Master Mode, whatever the current mode. Each column
	 *  unlocks one of the icons around the player's level on the mode screen (UPlayerLevelBadge). */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsMasterColumnCompleted(int32 Column) const;

	/** Every clue has completed Campaign Master Mode (every tree column, IsMasterColumnCompleted) */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsAllMasterCompleted() const;

	/** Stage size, difficulty and the progress needed to unlock it, for a given mode */
	static int32 GetStageSizeFor(ECampaignMode Mode, int32 Stage);
	static int32 GetStageDifficultyFor(ECampaignMode Mode, int32 Stage);
	static int32 GetNumStagesFor(ECampaignMode Mode);

	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetStageSize(int32 Stage);

	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetStageDifficulty(int32 Stage);

	/** Points needed to unlock the stage */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	static int32 GetStagePointsRequired(int32 Stage);

	UFUNCTION(BlueprintPure, Category = "Campaign")
	static FText GetStageDisplayName(int32 Stage);

	/** Generator seed for a stage's puzzle counter. Master counters 20+ skip the 100 offline samples; false samples raw seeds. */
	static int32 GetGenerationSeed(ECampaignMode Mode, ECampaignLesson Lesson, int32 Stage, int32 Seed, bool bPoolSequence = true);

	/** Live generation makes one candidate; Master Mode starts with the offline top-20-of-100 pool. */
	static int32 GetGenerationCandidates(ECampaignMode Mode, int32 Stage);
	static constexpr int32 MasterCandidates = 1;

	// ---- Progress ----

	UFUNCTION(BlueprintPure, Category = "Campaign")
	FLessonProgress GetLessonProgress(ECampaignLesson Lesson) const;

	UFUNCTION(BlueprintPure, Category = "Campaign")
	int32 GetLessonPoints(ECampaignLesson Lesson) const;

	/** Time spent on the lesson's puzzles in the current mode, all stages (FLessonProgress::PlaySeconds) */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	float GetLessonPlaySeconds(ECampaignLesson Lesson) const;

	/** All lesson time in the requested track; Campaign includes Master Mode. */
	double GetTotalPlaySeconds(ECampaignMode Mode) const;

	/** The stage that currently earns points, or the final once all points are earned */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	int32 GetCurrentStage(ECampaignLesson Lesson) const;

	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsStageUnlocked(ECampaignLesson Lesson, int32 Stage) const;

	/** True once the lesson's final has been completed */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsLessonCompleted(ECampaignLesson Lesson) const;

	/** True once every lesson in the earlier tree columns is completed (in the current mode) */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsLessonUnlocked(ECampaignLesson Lesson) const;

	UFUNCTION(BlueprintPure, Category = "Campaign")
	TArray<ECampaignLesson> GetCompletedLessons() const;

	UPROPERTY(BlueprintAssignable, Category = "Campaign")
	FOnCampaignProgressChanged OnProgressChanged;

	// ---- Lesson session ----
	// A lesson session is active while the player is playing a lesson stage: from choosing a stage until they
	// start a classic game. It is saved with the campaign, together with the open puzzle's seed, so reloading the
	// game resumes the same lesson puzzle. Hint penalties belong to one play of a puzzle and aren't saved.

	/** Called by the lesson popup when the player picks a stage: starts a session for it and broadcasts OnLessonPuzzleRequested */
	UFUNCTION(BlueprintCallable, Category = "Campaign")
	void RequestLessonPuzzle(ECampaignLesson Lesson, int32 Stage);

	UPROPERTY(BlueprintAssignable, Category = "Campaign")
	FOnLessonPuzzleRequested OnLessonPuzzleRequested;

	/** Sets Puzzle up as the stage's next (or still open) lesson puzzle */
	UFUNCTION(BlueprintCallable, Category = "Campaign")
	bool StartLessonPuzzle(ECampaignLesson Lesson, int32 Stage, UPuzzle* Puzzle);

	UFUNCTION(BlueprintPure, Category = "Campaign")
	bool IsInLessonSession() const;

	UFUNCTION(BlueprintPure, Category = "Campaign")
	ECampaignLesson GetSessionLesson() const;

	UFUNCTION(BlueprintPure, Category = "Campaign")
	int32 GetSessionStage() const;

	/** Records a finished session puzzle: if solved, advances the stage's seed and adds points. Saves. */
	UFUNCTION(BlueprintCallable, Category = "Campaign")
	FLessonPuzzleResult FinishLessonPuzzle(UPuzzle* Puzzle);

	/** Seed of the stage's open (or next) puzzle in the current mode, for its puzzle slot (UPuzzleSlotSubsystem) */
	int32 GetStageSeed(ECampaignLesson Lesson, int32 Stage) const;

	/** A lesson puzzle saved in its mode's puzzle slot can still be resumed: the stage's open puzzle is still Seed */
	bool CanResumeLessonPuzzle(ECampaignMode Mode, ECampaignLesson Lesson, int32 Stage, int32 Seed) const;

	/**
	 * Back into the session of a lesson puzzle saved in its mode's puzzle slot, switching to Mode, so the next lesson
	 * puzzle set up (InitPuzzleForPlay) is that one again. Saves. False if it can't be resumed.
	 */
	bool ResumeLessonPuzzle(ECampaignMode Mode, ECampaignLesson Lesson, int32 Stage, int32 Seed);

	/** Leave the lesson session (e.g. a classic game is starting) */
	UFUNCTION(BlueprintCallable, Category = "Campaign")
	void EndLessonSession();

	/** Result of the last FinishLessonPuzzle, for end-of-puzzle UI */
	UFUNCTION(BlueprintPure, Category = "Campaign")
	FLessonPuzzleResult GetLastResult() const { return LastResult; }

	/**
	 * The lesson just completed for the first time (its final solved), if the lessons tree hasn't celebrated it yet.
	 * Returns it once.
	 */
	bool ConsumeLessonCompletion(ECampaignLesson& Lesson);

	/** Every lesson has just been completed (Campaign mode and the Garden Visitors unlocked), and the mode screen
	 *  hasn't celebrated it yet (UHappinessModeWidget). Not saved, like the lesson completion above. */
	bool IsLessonsCompletionPending() const { return bLessonsCompletionPending; }

	/** IsLessonsCompletionPending, once */
	bool ConsumeLessonsCompletion();

	/** Every lesson's Campaign final has just been completed (the Mythical Creatures unlocked), and the mode screen
	 *  hasn't celebrated it yet (UHappinessModeWidget). Not saved, like the lessons' completion. */
	bool IsCampaignCompletionPending() const { return bCampaignCompletionPending; }

	/** IsCampaignCompletionPending, once */
	bool ConsumeCampaignCompletion();

	/** The game started with no game save at all (a new player): true once, for the menu to open on Game Basics */
	bool ConsumeNewPlayerStart();

	/**
	 * Before playing the session's next puzzle: the session moves on to the stage that currently earns points (the
	 * final once all points are earned). Returns the size and difficulty of the stage to play.
	 */
	UFUNCTION(BlueprintCallable, Category = "Campaign", meta = (WorldContext = "WorldContextObject"))
	static void PrepareNextLessonPuzzle(const UObject* WorldContextObject, int32& Size, int32& Difficulty);

	/**
	 * Complete every lesson (unlocks Campaign mode). Saves. The Lessons screen's button (UCompleteLessonsPanel);
	 * console: Happiness.CompleteAllLessons
	 */
	void CompleteAllLessons();

	/**
	 * Debug: set a lesson's progress in the current mode (Points clamped to 0..GetMaxPoints()), its Master Mode
	 * progress cleared. A session on the lesson ends. bCelebrate: the lessons tree celebrates it as just completed.
	 * Saves. Console: Happiness.Lessons.* (CampaignDebugCommands.cpp)
	 */
	void DebugSetLesson(ECampaignLesson Lesson, int32 Points, bool bFinalCompleted, bool bCelebrate = false);

	/**
	 * Debug, Campaign mode: complete the lesson's final and set its Master Mode progress (MasterPoints clamped to
	 * 0..GetMasterMaxPoints()), already shown to the player. A session on the lesson ends. Saves. Console: Happiness.Campaign.Master
	 */
	void DebugSetMaster(ECampaignLesson Lesson, int32 MasterPoints);

	/** Debug: drop the celebrations waiting to play (a lesson's, every lesson's, the campaign's), as if already seen */
	void DebugSkipCelebrations();

	/** Debug: clear the current mode's progress, leaving the other mode's alone. Saves. */
	void DebugResetMode();

	/** Debug: wipe all campaign progress */
	UFUNCTION(BlueprintCallable, Category = "Campaign")
	void ResetAllProgress();

	// ---- Hooks for the game flow (static so a Blueprint needs one node) ----

	/** Use in place of UPuzzle::Init: sets up the lesson puzzle during a lesson session, otherwise a classic puzzle */
	UFUNCTION(BlueprintCallable, Category = "Campaign", meta = (WorldContext = "WorldContextObject"))
	static void InitPuzzleForPlay(const UObject* WorldContextObject, UPuzzle* Puzzle, int32 Number, int32 Size, int32 Difficulty);

	/**
	 * Call when a puzzle is finished. During a lesson session returns true (skip classic bookkeeping) and records the
	 * result if the lesson end screen hasn't already (FinishLessonPuzzle).
	 */
	UFUNCTION(BlueprintCallable, Category = "Campaign", meta = (WorldContext = "WorldContextObject"))
	static bool HandlePuzzleFinished(const UObject* WorldContextObject, UPuzzle* Puzzle);

	UFUNCTION(BlueprintPure, Category = "Campaign", meta = (WorldContext = "WorldContextObject"))
	static bool IsPlayingLesson(const UObject* WorldContextObject);

	/** Hints and Fix Puzzle can be used on the puzzle being played: not on Master Mode stages */
	UFUNCTION(BlueprintPure, Category = "Campaign", meta = (WorldContext = "WorldContextObject"))
	static bool AreAssistsAllowed(const UObject* WorldContextObject);

	/**
	 * The Lessons screen's Tutorial button (UTutorialPanel): the next puzzle set up (InitPuzzleForPlay) is the tutorial
	 * puzzle, always the same 3x3 one with only Same Column, Not Same Column and Span clues (besides the starting clues
	 * every puzzle needs), and
	 * always the same icons (TutorialIcons, set as PC_Happiness's puzzle icons, which its SelectRandomIconSets then
	 * uses instead of choosing). Ends any lesson session and the daily puzzle. Not saved: the tutorial puzzle isn't
	 * kept in any puzzle slot.
	 */
	void StartTutorial();

	/** The tutorial was completed, or turned down when the mode screen offered it (saved) */
	bool IsTutorialCompleted() const { return Data.bTutorialCompleted; }
	/** Marks the tutorial completed (or turned down) and saves */
	void SetTutorialCompleted();

	/** Lesson's own tutorial was played to its end, or turned down when the lesson first opened (saved): opening the
	 *  lesson no longer offers it (UCampaignTreeWidget::OfferLessonTutorial) */
	bool IsLessonTutorialDone(ECampaignLesson Lesson) const { return Data.LessonTutorialsDone.Contains(Lesson); }
	/** Marks Lesson's tutorial done and saves */
	void SetLessonTutorialDone(ECampaignLesson Lesson);

	/**
	 * A lesson's own tutorial (the lesson popup's Tutorial button): the next puzzle set up is that lesson's tutorial
	 * puzzle, a fixed one (GetLessonTutorialSeed) made as the lesson's first stage makes its puzzles (InitCampaign, 3x3
	 * Easy: the lesson's clue and the ones learned before it), with the tutorial's icons. Otherwise as StartTutorial.
	 * Only for a lesson that has one (HasLessonTutorial).
	 */
	void StartLessonTutorial(ECampaignLesson Lesson);

	/** The lesson has its own tutorial puzzle (every lesson in the tree) */
	static bool HasLessonTutorial(ECampaignLesson Lesson) { return GetLessonTutorialSeed(Lesson) != INDEX_NONE; }

	/**
	 * A lesson tutorial's InitCampaign seed (given straight to it, not through GetGenerationSeed), or INDEX_NONE if the
	 * lesson has none. Check one with Tools/puzzle.sh -lesson=<Lesson> -size=3 -diff=0 -seed=<seed> -mode=trace.
	 * Game Basics, seed 10: three Same Column clues, one icon given and two "not here"s; every one of its five solve
	 * steps comes from a Same Column clue. The others' are listed in the .cpp.
	 */
	static int32 GetLessonTutorialSeed(ECampaignLesson Lesson);
	/** A lesson tutorial's puzzle size: the lesson's first stage's (3), but 4 for Between, Chain and Either Neighbor (they can't be taught
	 *  in three columns); at most MaxTutorialSize */
	static int32 GetLessonTutorialSize(ECampaignLesson Lesson);
	/** A lesson tutorial's puzzle, once made from its seed: any icons it starts with placed beyond the puzzle's own
	 *  givens (Either Or: the bee in column 3, which its Gap clue would otherwise make the first step) */
	static void ApplyLessonTutorialSetup(UPuzzle& Puzzle, ECampaignLesson Lesson);

	/** The puzzle being played is a tutorial puzzle, the main one (StartTutorial) or a lesson's (StartLessonTutorial);
	 *  any other puzzle set up ends it */
	UFUNCTION(BlueprintPure, Category = "Campaign", meta = (WorldContext = "WorldContextObject"))
	static bool IsPlayingTutorial(const UObject* WorldContextObject);

	/** The puzzle being played is the main tutorial puzzle (StartTutorial), whose steps UGamePanelWidget walks through */
	static bool IsPlayingMainTutorial(const UObject* WorldContextObject);

	/** The lesson whose tutorial is being played (StartLessonTutorial); unset otherwise, the main tutorial included */
	static TOptional<ECampaignLesson> GetPlayingLessonTutorial(const UObject* WorldContextObject);

	/** How many times the tutorial puzzle has been set up this session: a new number is a new start of it */
	static int32 GetTutorialStarts(const UObject* WorldContextObject);

	/** The tutorial puzzle: Init(TutorialSeed, TutorialSize, TutorialDifficulty) with every clue type but Same Column,
	 *  Not Same Column (TwoNot) and Span excluded. Seed 129 has two Same Column clues, one Not Same Column, one Span and
	 *  one icon given, and its last move is an elimination (Tools/puzzle.sh -seed=129 -size=3 -diff=0
	 *  -only=VerticalTwo,Span,TwoNot -mode=trace). The tutorial's steps (UGamePanelWidget) follow its solve. */
	static constexpr int32 TutorialSeed = 129;
	static constexpr int32 TutorialSize = 3;
	/** The tutorial icons there are (TutorialIcons): this many sets of this many icons, for the 4x4 lesson tutorials */
	static constexpr int32 MaxTutorialSize = 4;
	static constexpr int32 TutorialDifficulty = 0;

	/** Ends any lesson session; call when a classic game is started. Also drops the tutorial's icons
	 *  (ForgetTutorialIcons), as the next puzzle isn't the tutorial */
	UFUNCTION(BlueprintCallable, Category = "Campaign", meta = (WorldContext = "WorldContextObject"))
	static void StopPlayingLesson(const UObject* WorldContextObject);

	static UCampaignSubsystem* Get(const UObject* WorldContextObject);

	/** The running game's campaign, for code without a world context (the save game); null outside a game */
	static UCampaignSubsystem* GetInstance() { return Instance.Get(); }

	/** Fraction earned across all lessons in this mode, including its final; independent of the active mode. */
	float GetCompletionFraction(ECampaignMode Mode, bool bMaster = false) const;

	const FCampaignSaveData& GetSaveData() const { return Data; }

private:
	friend class FSaveTransfer;
	struct FStage
	{
		int32 Size;
		int32 Difficulty;
		int32 Required;
	};
	static const TArray<FStage>& GetStages(ECampaignMode Mode);
	static const TArray<FStage>& GetMasterStages(ECampaignMode Mode);
	static const FStage& GetStage(ECampaignMode Mode, int32 Stage);

	/** The current mode's progress */
	const TMap<ECampaignLesson, FLessonProgress>& GetProgressMap() const;
	FLessonProgress& GetMutableProgress(ECampaignLesson Lesson);
	void Save();

	/** Counts active puzzle time in its mode (Lessons, Campaign, Daily or Free Play). */
	bool TickPlayTime(float DeltaTime);
	FTSTicker::FDelegateHandle PlayTimeTicker;

	FCampaignSaveData Data;

	FLessonPuzzleResult LastResult;
	TOptional<ECampaignLesson> UncelebratedLesson;
	bool bLessonsCompletionPending = false;
	bool bCampaignCompletionPending = false;
	bool bNewPlayerStart = false;
	/** StartTutorial was called: the next puzzle set up is the tutorial one */
	bool bTutorialPending = false;
	bool bPlayingTutorial = false;
	int32 TutorialStarts = 0;
	/** The pending or playing tutorial is this lesson's (StartLessonTutorial); unset for the main tutorial */
	TOptional<ECampaignLesson> TutorialLesson;

	/** Puts the tutorial's icons (or, bTutorial false, none) in PC_Happiness's puzzle icons (HappinessIconSets, Size set
	 *  Ids; HappinessIcons, Size icon Ids per set), which PlayHappiness's SelectRandomIconSets uses when set */
	void SetPuzzleIcons(bool bTutorial, int32 Size = TutorialSize) const;

	/** After the tutorial puzzle, before another puzzle is set up: its icons mustn't carry over into that one */
	void ForgetTutorialIcons();
	static TWeakObjectPtr<UCampaignSubsystem> Instance;
};
