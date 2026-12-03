#pragma once

#include <CoreMinimal.h>
#include <UObject/Object.h>
#include <Containers/Ticker.h>
#include <Sound/SoundBase.h>
#include <Components/SlateWrapperTypes.h>
#include "Clue.h"
#include "PuzzleRow.h"
#include "Hint.h"
#include "Puzzle.generated.h"

class UPanelSlot;
class UPanelWidget;
class UUserWidget;
class UWidget;

/** A clue the player hid (UPuzzle::RecordClueHide), so Undo can bring it back where it was */
USTRUCT()
struct FClueHide
{
	GENERATED_BODY()

	/** The clue's widget (WBP_ClueBase) and the clue panel's list it was in, at Index, in Slot */
	UPROPERTY()
	TObjectPtr<UWidget> Widget;

	UPROPERTY()
	TObjectPtr<UPanelWidget> Panel;

	UPROPERTY()
	TObjectPtr<UPanelSlot> Slot;

	int32 Index = 0;

	/** The undo list's length (WBP_Happiness.ActionList) when it was hidden: it's undone once the list is back to it */
	int32 ActionCount = 0;
};

/** A hidden clue in a save (UPuzzle::GetHiddenClues): its place in the puzzle's horizontal or vertical clues */
USTRUCT()
struct FSavedClueHide
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	bool bVertical = false;

	UPROPERTY(SaveGame)
	int32 ClueIndex = INDEX_NONE;

	/** Its undo step (FClueHide::ActionCount), or -1 if it has none */
	UPROPERTY(SaveGame)
	int32 ActionCount = -1;
};

/** How hard a puzzle is to solve, from UPuzzle::ComputeRating */
USTRUCT(BlueprintType)
struct FPuzzleRating
{
	GENERATED_BODY()

	/** Sum over the solve's steps of each step's clue weight; 0 if it couldn't be solved */
	UPROPERTY(BlueprintReadOnly)
	float Rating = 0.f;

	/** Deductions (single eliminations or placements) needed to solve it */
	UPROPERTY(BlueprintReadOnly)
	int32 Steps = 0;

	/** The hardest clue type the solve needed */
	UPROPERTY(BlueprintReadOnly)
	ECampaignLesson HardestClue = ECampaignLesson::Given;

	UPROPERTY(BlueprintReadOnly)
	bool bSolved = false;
};

UCLASS(BlueprintType)
class HAPPINESS_API UPuzzle : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly)
	int32 m_iSeed;

	UPROPERTY(BlueprintReadOnly)
	int32 m_iSize;

	UPROPERTY(BlueprintReadOnly)
	int32 m_iDifficulty;

	UPROPERTY(BlueprintReadOnly)
	TArray<int> m_Solution;

	UPROPERTY(BlueprintReadOnly)
	TArray<FPuzzleRow> m_Rows;

	UPROPERTY(BlueprintReadOnly)
	TArray<FPuzzleRow> m_MarkerRows;

	UPROPERTY(BlueprintReadOnly)
	TArray<UClue*> m_Clues;

	UPROPERTY(BlueprintReadOnly)
	TArray<UClue*> m_GivenClues;

	UPROPERTY(BlueprintReadOnly)
	TArray<UClue*> m_HorizontalClues;

	UPROPERTY(BlueprintReadOnly)
	TArray<UClue*> m_VeritcalClues;

	UPROPERTY(BlueprintReadWrite)
	bool AutoSetIcons = true;

	// Player moves (PlayerSetFinalIcon, PlayerEliminateIcon): seconds between showing a change and showing the
	// changes it causes (the last icon left in a cell or a row being set, a set icon leaving the rest of its row, ...).
	// 0: all at once.
	UPROPERTY(BlueprintReadWrite)
	float CollateralDelay = 0.25f;

	// Played for each step of a player move's changes, as for the player's own moves: SetSound when the step sets an
	// icon, else EliminateSound
	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<USoundBase> CollateralSetSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/General/Audio/Cues/MenuAccept.MenuAccept")));

	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<USoundBase> CollateralEliminateSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/General/Audio/Cues/MenuCancel.MenuCancel")));

	// Fix Puzzle (FixPuzzleWithUndo): seconds between the moves it undoes, so each shows on the board. Also the wait
	// before the first and after the last. 0: all at once.
	UPROPERTY(EditAnywhere)
	float FixStepDelay = 0.5f;

	// Played for each move Fix Puzzle undoes: the Undo button's sound (WBP_ButtonPanel)
	UPROPERTY(EditAnywhere)
	TSoftObjectPtr<USoundBase> FixUndoSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/General/Audio/Cues/MenuCancel.MenuCancel")));

	// Set by InitCampaign: clue generation is limited to lessons up to m_CampaignLesson
	UPROPERTY(BlueprintReadOnly)
	bool m_bCampaign = false;

	UPROPERTY(BlueprintReadOnly)
	ECampaignLesson m_CampaignLesson = ECampaignLesson::Given;

	// Set by InitCampaign for Campaign mode: every clue type may appear, not just lessons up to m_CampaignLesson
	bool m_bCampaignAllClues = false;

	// Chance that a generated clue insists on m_CampaignLesson's type (the rest may be any allowed type).
	// Set by InitCampaign: LessonClueBias in Lessons, CampaignClueBias in Campaign mode.
	float m_LessonClueBias = 0.5f;
	static constexpr float LessonClueBias = 0.5f;
	// Higher in Campaign mode, where every clue type is allowed: about 3 in 4 of the final clues are the featured
	// type (half was about 56%), for 6-9% more clues per puzzle
	static constexpr float CampaignClueBias = 0.75f;

	// Testing: when >= 0, InitCampaign uses this bias instead (the Puzzle commandlet's -lessonbias=)
	float m_LessonClueBiasOverride = -1.f;

	// Free play: clue types (bit 1 << ECampaignLesson) that Init won't generate. Set before Init; Given (givens and
	// NotHeres) can't be excluded, so every puzzle can still be solved. Ignored by InitCampaign.
	UPROPERTY(BlueprintReadWrite)
	int32 m_ExcludedClues = 0;

	// Cached ComputeRating result for GetRating; negative until computed
	float m_Rating = -1.f;

	// Set while trying out hypothetical boards (UHint::GetExplanation): contradictions are expected there, so they
	// aren't logged as errors and don't call DebugError (which resets the board)
	bool m_bHypothetical = false;

	bool IsClueExcluded(ECampaignLesson Lesson) const
	{
		return Lesson != ECampaignLesson::Given && (m_ExcludedClues & (1 << int32(Lesson))) != 0;
	}

	// Hints handed out by GenerateHint since Init/InitCampaign or the last Reset, and how many of those came from the
	// campaign lesson's clue type
	UPROPERTY(BlueprintReadOnly)
	int32 m_HintsUsed = 0;

	/** Runtime guard: multiple end-screen score requests count one solve. */
	bool bStatsSolveRecorded = false;

	UPROPERTY(BlueprintReadOnly)
	int32 m_LessonHintsUsed = 0;

	// Testing: the Puzzle commandlet's -nodirtyclues compares generation with the original full-scan solver.
	bool bUseClueDirtyTracking = true;
	// The commandlet bypasses the compiled pool when building or comparing its entries.
	bool bUseMasterPuzzlePool = true;
	bool bUsedMasterSeedPool = false;

	FRandomStream m_Rand;

public:
	UPuzzle() {}

	UFUNCTION(BlueprintCallable)
	void Init(int Seed, int Size, int Difficulty);

	// Campaign puzzle: only clue types from Lesson and earlier lessons, and it can't be solved without Lesson's clues.
	// Difficulty sets the givens and extra clues as usual. Returns false if no such puzzle was found (e.g. Between on 3x3).
	// Candidates > 1: makes that many such puzzles from the seed and keeps the one whose solve
	// takes the most deductions (ComputeRating's Steps); the same seed always gives the same puzzle.
	UFUNCTION(BlueprintCallable)
	bool InitCampaign(int Seed, int Size, int Difficulty, ECampaignLesson Lesson, bool bAllClueTypes = false, int Candidates = 1);

	// One more given: the solution's icon in this cell, placed now and on every reset (a lesson tutorial's set-up)
	void AddGiven(int Row, int Col);

	// False for lessons that can't be played at this size (Given is never playable)
	UFUNCTION(BlueprintCallable, BlueprintPure)
	static bool IsLessonAvailable(ECampaignLesson Lesson, int Size);

	// Difficulty rating: solves the puzzle one deduction at a time, each time using the easiest clue that can make
	// progress, and adds up those clues' weights (GetClueRatingWeight). Harder clue types, more deductions and fewer
	// givens all raise it. The board, hint counts and clue use counts are left as they were.
	UFUNCTION(BlueprintCallable)
	FPuzzleRating ComputeRating();

	// ComputeRating's Rating, computed the first time it's asked for (free play computes it when the puzzle starts)
	UFUNCTION(BlueprintCallable)
	float GetRating();

	// Rating weight of one deduction made with a clue of this type. Changing the weights changes every rating:
	// bump UFreePlaySubsystem::RatingVersion so players' learned pace starts over.
	UFUNCTION(BlueprintPure)
	static float GetClueRatingWeight(ECampaignLesson Clue);

	// Campaign score for this puzzle: 3 for completing it, -1 if any hint was used, another -1 if any was on the lesson clue (1 to 3)
	UFUNCTION(BlueprintCallable, BlueprintPure)
	int32 GetCampaignScore() const;

	// True if the puzzle can't be solved once every clue of Lesson is removed. Clues with a "not" component
	// are reduced to their positive part instead, so the "not" itself must be needed.
	UFUNCTION(BlueprintCallable)
	bool RequiresLesson(ECampaignLesson Lesson);

	UFUNCTION(BlueprintCallable, BlueprintPure)
	int GetNumGivenClues();

	// Range of Given clues a puzzle gets: easy exactly size-2, normal 1 to size-3 (at least 1), hard 0
	UFUNCTION(BlueprintCallable, BlueprintPure)
	static void GetGivenRangeForDifficulty(int Size, int Difficulty, int& Min, int& Max);

	static void RandomDistribution(FRandomStream& Rand, TArray<int>& Rands);

	// A new start: the board as dealt and no hints used (Restart from an end screen)
	UFUNCTION(BlueprintCallable)
	void Reset();

	// The board as dealt, keeping the hints used: the player's reset (pause menu, completed with mistakes)
	UFUNCTION(BlueprintCallable)
	void ResetBoard();

	UFUNCTION(BlueprintCallable)
	void ResetRow(int Row);

	UFUNCTION(BlueprintCallable, BlueprintPure)
	bool IsSolved();

	UFUNCTION(BlueprintCallable, BlueprintPure)
	bool IsCompleted();

	UFUNCTION(BlueprintCallable, BlueprintPure)
	bool IsCorrect(int Row, int Col);

	UFUNCTION(BlueprintCallable, BlueprintPure)
	int SolutionIcon(int Row, int Col);

	UFUNCTION(BlueprintCallable)
	void SetFinalIcon(int Row, int Col, int Icon);

	UFUNCTION(BlueprintCallable)
	void SetFinalIconWithClue(UClue* clue, int Row, int Col, int Icon);

	UFUNCTION(BlueprintCallable)
	void EliminateIcon(int Row, int Col, int Icon);

	UFUNCTION(BlueprintCallable)
	void EliminateIconWithClue(UClue* clue, int Row, int Col, int Icon);

	// The player's moves. The board changes at once, like SetFinalIcon and EliminateIcon, but GetShownRows shows the
	// changes in steps, CollateralDelay apart: first the move, then what it caused, then what that caused, ... After
	// each step, View's RefreshPuzzle (a function without parameters: WBP_Happiness's) is called to show it.
	UFUNCTION(BlueprintCallable)
	void PlayerSetFinalIcon(int Row, int Col, int Icon, UObject* View);

	UFUNCTION(BlueprintCallable)
	void PlayerEliminateIcon(int Row, int Col, int Icon, UObject* View);

	// The board as the player should see it: m_Rows, or while a player move's changes are still being shown, the
	// board up to the current step. Anything else changing the board (an undo, a fix, a hint) ends the steps.
	UFUNCTION(BlueprintCallable, BlueprintPure)
	TArray<FPuzzleRow> GetShownRows();

	// IsCompleted, once every step of the last player move is shown. Never while Fix Puzzle plays out (IsFixing): it
	// starts on a full board with mistakes, which WBP_Happiness's RefreshPuzzle (called right after it starts) would
	// otherwise answer with the Some Icons Are Wrong banner, unhiding every clue.
	UFUNCTION(BlueprintCallable, BlueprintPure)
	bool IsCompletedShown();

	// The best hint from all the clues, hidden or not; on a tie, one of the clues on screen (VisibleClues) wins.
	// Counts as a hint used.
	UFUNCTION(BlueprintCallable)
	UHint* GenerateHint(const TArray<UClue*>& VisibleClues);

	// The clue GenerateHint would pick, without handing out a hint. Lets the UI unhide it first.
	UFUNCTION(BlueprintCallable)
	UClue* GetHintClue(const TArray<UClue*>& VisibleClues);

	const TArray<UClue*>& HorizontalClues() const { return m_HorizontalClues; }
	const TArray<UClue*>& VerticalClues() const { return m_VeritcalClues; }

	UFUNCTION(BlueprintCallable, BlueprintPure)
	FPuzzleCell GetCell(int Row, int Col) { return m_Rows[Row].m_Cells[Col]; }

	UFUNCTION(BlueprintCallable, BlueprintPure)
	FString FormatTimeString(float Seconds) const;

	// Sets the board straight against the solution: wrong icons come off their cells, and wrongly ruled out icons come
	// back (also the board FindErrorHint reasons from)
	UFUNCTION(BlueprintCallable)
	void FixPuzzle();

	// True if the board has a mistake: an icon placed where it doesn't go, or ruled out of the cell it goes in
	UFUNCTION(BlueprintPure)
	bool IsBroken();

	// True if the board can't be solved from here, whatever the solution: an open cell with no icon left, or an icon
	// with no cell left in its row (or placed twice). A player move that gets here stops where it is (none of the
	// knock-on changes after it are made, and nothing is cleared) and the screen offers Fix and Restart.
	UFUNCTION(BlueprintPure)
	bool IsImpossible() const;

	// Shows the puzzle screen's (View, WBP_Happiness) "Impossible Puzzle State" banner: after such a move, and on a
	// puzzle resumed impossible (UHappinessSaveGame::RestoreUndo)
	static void ShowImpossible(UObject* View);

	// Fix Puzzle (WBP_Happiness.ConfirmConfirm): undoes the player's moves, newest first, while the board is broken,
	// each after bringing back the clues hidden after it (UndoClueHide, as Undo does); clues hidden before the first
	// move it keeps stay hidden.
	// The moves are Owner's undo list (WBP_Happiness's ActionList: each the row's copy from before the move), which
	// loses the undone moves. The list is saved with the puzzle, so it only runs out first on a save without one (older
	// saves, or one UHappinessSaveGame::RestoreUndo didn't match); then FixPuzzle sets the rest straight.
	// It plays out on the board: confirmed over the pause menu, the puzzle resumes (Owner's UnPause), then the moves
	// are undone FixStepDelay apart, Owner's RefreshPuzzle showing each, and the screen takes no input meanwhile.
	// Then a report opens in the middle of the screen (UFixReportWidget): where the player went wrong (the last move
	// undone, FindFixMistake) and how many moves were undone, until its OK.
	UFUNCTION(BlueprintCallable)
	void FixPuzzleWithUndo(UObject* Owner);

	// Fix Puzzle is still playing out (FixPuzzleWithUndo)
	UFUNCTION(BlueprintPure)
	bool IsFixing() const { return m_FixTicker.IsValid(); }

	// Hiding a clue goes in the undo order: WBP_Happiness.HideSelectedClue records the clue's widget before it is
	// removed, with the undo list's length (ActionList, the board moves); WBP_Happiness.Undo first asks
	// UndoClueHide, which puts the last hidden clue back where it was if it was hidden after the last board move.
	UFUNCTION(BlueprintCallable)
	void RecordClueHide(UWidget* ClueWidget, int32 ActionCount);

	// True if a hidden clue was brought back (then the board move before it stays). Hides recorded after a longer
	// undo list (since reset) are dropped, and so are clues already back on show (Unhide Clues, a hint).
	UFUNCTION(BlueprintCallable)
	bool UndoClueHide(int32 ActionCount);

	// Saving the hidden clues (UHappinessSaveGame): the clues missing from the clue panels' lists (WBP_Happiness's
	// HorizontalCluePanel and VerticalCluePanel, their ScrollList), in the order they were hidden, with their undo steps
	void GetHiddenClues(const UPanelWidget* HorizontalList, const UPanelWidget* VerticalList, TArray<FSavedClueHide>& Out) const;

	// Back from a save, on freshly built clue lists: those clues come off again, in the same order, and their undo
	// steps are recorded again
	void RestoreHiddenClues(UPanelWidget* HorizontalList, UPanelWidget* VerticalList, const TArray<FSavedClueHide>& Hidden);

	// The placed icon of the cell at Row, Col is being cleared (WBP_Happiness's RestoreIocn and BreakFinalIcon, which
	// rebuild that cell's own candidates): it becomes possible again in every other open cell of the row. Placed
	// cells are left alone.
	UFUNCTION(BlueprintCallable)
	void ClearPlacement(int Row, int Col);

	// Icon is placed in another cell of the row (WBP_CellDialog's Reset leaves those out, as clearing a cell does)
	UFUNCTION(BlueprintPure)
	bool IsPlacedElsewhere(int Row, int Col, int Icon) const;

private:
	UHint* FindBestHint(const TArray<UClue*>& VisibleClues, UClue*& OutClue);
	// With mistakes on the board (an icon placed where it doesn't go, or ruled out where it does), the hint points at
	// one: the clue that shows it's wrong and why (UHint::bError). Null when the board has none.
	UHint* FindErrorHint(const TArray<UClue*>& VisibleClues, UClue*& OutClue);



	// Build a fresh solution and clue set from m_Rand (shared by Init and InitCampaign)
	void Generate();

	void GenerateSolution();
	void GenerateClues();

	bool ValidateClue(UClue& C);
	bool IsDuplicateClue(UClue& C);

	void AnalyzeAllClues();

	void OptimizeClues();

	// Only active inside IsSolvableWith: per-row/icon revisions, followed by a whole-row revision.
	uint32* m_SolverRevisions = nullptr;
	void MarkSolverChange(int Row, int Icon)
	{
		if (m_SolverRevisions)
		{
			++m_SolverRevisions[Row * (m_iSize + 1) + Icon];
			++m_SolverRevisions[Row * (m_iSize + 1) + m_iSize];
		}
	}

	// Sort clues easiest campaign lesson first
	static void SortCluesByLesson(TArray<UClue*>& Clues);

	// Reset the board and solve using only SortedClues, trying easier clues first each pass
	bool IsSolvableWith(const TArray<UClue*>& SortedClues);
	void BuildClueLists();
	void ScrambleClues();

	void ApplyAllGiven();

	void ReEnforceFinalIcons();

	void DumpPuzzle();
	void DumpSolution();
	void DumpClues();

	void DebugError();

	void SetMarker();
	void RestoreMarker();

	virtual void BeginDestroy() override;

	// One change of a player move, and how many causes away from the move it is (0: the move itself)
	struct FCollateralChange
	{
		bool bSet;	// set Icon as the final icon; else eliminate it
		int Row;
		int Col;
		int Icon;
		int Step;
	};

	// While a player move is applied: its changes are recorded, Step being the current depth
	bool m_bRecordingCollateral = false;
	// The player move being applied made the board impossible (IsImpossible): its knock-on changes stop there
	bool m_bImpossibleMove = false;
	bool IsImpossibleRow(int Row) const;
	int m_CollateralStep = 0;
	TArray<FCollateralChange> m_CollateralChanges;
	// The board before and after the move, the step shown, and when the next is
	TArray<FPuzzleRow> m_CollateralBefore;
	TArray<FPuzzleRow> m_CollateralAfter;
	int m_ShownStep = 0;
	int m_LastStep = 0;
	double m_NextStepTime = 0.0;
	FTSTicker::FDelegateHandle m_CollateralTicker;
	TWeakObjectPtr<UObject> m_CollateralView;

	// Fix Puzzle playing out (FixPuzzleWithUndo): the puzzle screen and its visibility before it was made to take no
	// input, whether the board had mistakes, the moves undone so far and when the next is, and the last move undone
	// (its row, and the row as the move left it)
	FTSTicker::FDelegateHandle m_FixTicker;
	TWeakObjectPtr<UUserWidget> m_FixView;
	ESlateVisibility m_FixViewVisibility = ESlateVisibility::SelfHitTestInvisible;
	bool m_bFixWasBroken = false;
	int m_FixUndone = 0;
	double m_NextFixTime = 0.0;
	int m_FixLastRow = INDEX_NONE;
	FPuzzleRow m_FixLastAfter;
	// Undoes the last move of Owner's undo list (and the clues hidden after it) if the board is broken
	bool UndoForFix(UObject* Owner);
	bool TickFix(float DeltaTime);
	void FinishFix();
	// Once the undos have left the board right: the player's first mistake (the last move undone) as an error hint,
	// explained with the clue that shows it wrong (UHint::ErrorReason). Null if the undo list ran out first.
	UHint* FindFixMistake();

	// The clues the player hid, the last one last (RecordClueHide)
	UPROPERTY(Transient)
	TArray<FClueHide> m_ClueHides;

	// A player ruling out a cell's placed icon: the placement is cleared first (ClearPlacement, and the cell's
	// candidates every icon not placed elsewhere in the row, as BreakFinalIcon), so the icon can then be ruled out
	// like any other
	void UnplaceIcon(int Row, int Col);

	void RecordPlayerMove(UObject* View, TFunctionRef<void()> Move);
	// Still showing steps of the last move: there are steps left and nothing else has changed the board since
	bool IsShowingCollateral() const;
	void StopCollateral();
	bool TickCollateral(float DeltaTime);
	void RefreshCollateralView();
	void PlayCollateralSound(int Step);
};