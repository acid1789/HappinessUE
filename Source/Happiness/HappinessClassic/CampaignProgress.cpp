#include "CampaignProgress.h"
#include "MasterPuzzlePool.h"
#include "CampaignTree.h"
#include "Puzzle.h"
#include "HappinessSaveGame.h"
#include "FreePlaySettings.h"
#include "DailyPuzzle.h"
#include "PuzzleSlots.h"
#include "IconSets.h"
#include "PlayerStats.h"

#include "Blueprint/UserWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

#define LOCTEXT_NAMESPACE "CampaignProgress"

#if !UE_BUILD_SHIPPING
// Testing: mark every lesson complete (all points, final done), which unlocks Campaign mode.
// Type "Happiness.CompleteAllLessons" in the PIE console (~).
static FAutoConsoleCommandWithWorld GCompleteAllLessonsCommand(
	TEXT("Happiness.CompleteAllLessons"),
	TEXT("Marks every lesson complete, unlocking Campaign mode"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (UCampaignSubsystem* Campaign = UCampaignSubsystem::Get(World))
		{
			Campaign->CompleteAllLessons();
		}
	}));
#endif

TWeakObjectPtr<UCampaignSubsystem> UCampaignSubsystem::Instance;

void UCampaignSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);


	Instance = this;

	// Checked before anything saves: nothing has been written yet for a new player. The old game's save makes a new
	// player too: it is replaced, keeping just the level.
	UHappinessSaveGame::ResetOldSave();
	bNewPlayerStart = !UGameplayStatics::DoesSaveGameExist(UHappinessSaveGame::SaveSlotName, UHappinessSaveGame::SaveUserIndex) ||
		UHappinessSaveGame::WasOldSaveReset();

	if (const UHappinessSaveGame* SaveGame = UHappinessSaveGame::LoadFromSlot())
	{
		Data = SaveGame->Campaign;
	}

	// Progress used to be saved in its own slot; that slot is no longer used
	UGameplayStatics::DeleteGameInSlot(TEXT("Campaign"), UHappinessSaveGame::SaveUserIndex);

	PlayTimeTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UCampaignSubsystem::TickPlayTime));
}

void UCampaignSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(PlayTimeTicker);
	UHappinessSaveGame::ForgetOldSaveCheck();
	if (Instance == this)
	{
		Instance = nullptr;
	}
	Super::Deinitialize();
}

const TArray<UCampaignSubsystem::FStage>& UCampaignSubsystem::GetStages(ECampaignMode Mode)
{
	// Size, difficulty (0 easy, 1 normal, 2 hard), progress needed to unlock. The last stage is the final.
	static const TArray<FStage> LessonStages =
	{
		{ 3, 0, 0 },
		{ 3, 1, 9 },
		{ 4, 0, 18 },
		{ 4, 1, 27 },
		{ 4, 2, 36 },	// Final
	};
	// One step per solved puzzle: 4 normal then 1 hard on each of 5x5, 6x6 and 7x7, then the final
	static const TArray<FStage> CampaignStages =
	{
		{ 5, 1, 0 },
		{ 5, 2, 4 },
		{ 6, 1, 5 },
		{ 6, 2, 9 },
		{ 7, 1, 10 },
		{ 7, 2, 14 },
		{ 8, 0, 15 },	// Final
	};
	return Mode == ECampaignMode::Campaign ? CampaignStages : LessonStages;
}

const TArray<UCampaignSubsystem::FStage>& UCampaignSubsystem::GetMasterStages(ECampaignMode Mode)
{
	// After the final, outside the campaign's progression: Required counts Master Mode puzzles solved
	static const TArray<FStage> None;
	static const TArray<FStage> CampaignMaster =
	{
		{ 8, 1, 0 },
		{ 8, 2, 4 },
	};
	return Mode == ECampaignMode::Campaign ? CampaignMaster : None;
}

const UCampaignSubsystem::FStage& UCampaignSubsystem::GetStage(ECampaignMode Mode, int32 Stage)
{
	const TArray<FStage>& Stages = GetStages(Mode);
	const TArray<FStage>& Master = GetMasterStages(Mode);
	if (Stage >= Stages.Num() && Master.Num() > 0)
	{
		return Master[FMath::Clamp(Stage - Stages.Num(), 0, Master.Num() - 1)];
	}
	return Stages[FMath::Clamp(Stage, 0, Stages.Num() - 1)];
}

int32 UCampaignSubsystem::GetNumMasterStages()
{
	return GetMasterStages(GetMode()).Num();
}

bool UCampaignSubsystem::IsMasterStage(int32 Stage)
{
	return Stage >= GetFirstMasterStage() && Stage < GetFirstMasterStage() + GetNumMasterStages();
}

int32 UCampaignSubsystem::GetMasterMaxPoints()
{
	// 4 puzzles at each Master Mode stage
	return GetNumMasterStages() > 0 ? GetMasterStages(GetMode()).Last().Required + 4 : 0;
}

int32 UCampaignSubsystem::GetMasterStagePointsRequired(int32 Stage)
{
	return IsMasterStage(Stage) ? GetStage(GetMode(), Stage).Required : 0;
}

int32 UCampaignSubsystem::GetMasterPoints(ECampaignLesson Lesson) const
{
	return GetLessonProgress(Lesson).MasterPoints;
}

bool UCampaignSubsystem::IsMasterUnlocked(ECampaignLesson Lesson) const
{
	return GetNumMasterStages() > 0 && IsLessonCompleted(Lesson);
}

bool UCampaignSubsystem::IsMasterCompleted(ECampaignLesson Lesson) const
{
	return IsMasterUnlocked(Lesson) && GetMasterPoints(Lesson) >= GetMasterMaxPoints();
}

bool UCampaignSubsystem::IsMasterRevealed(ECampaignLesson Lesson) const
{
	return IsMasterUnlocked(Lesson) && GetLessonProgress(Lesson).bMasterRevealed;
}

void UCampaignSubsystem::RevealMaster(ECampaignLesson Lesson)
{
	if (IsMasterUnlocked(Lesson) && !GetLessonProgress(Lesson).bMasterRevealed)
	{
		GetMutableProgress(Lesson).bMasterRevealed = true;
		Save();
	}
}

int32 UCampaignSubsystem::GetCurrentMasterStage(ECampaignLesson Lesson) const
{
	// The last Master Mode stage whose requirement is met
	const int32 Points = GetMasterPoints(Lesson);
	int32 Stage = GetFirstMasterStage();
	while (Stage + 1 < GetFirstMasterStage() + GetNumMasterStages() && Points >= GetMasterStagePointsRequired(Stage + 1))
	{
		Stage++;
	}
	return Stage;
}

bool UCampaignSubsystem::IsMasterColumnCompleted(int32 Column) const
{
	// Campaign progress whatever the current mode; 4 puzzles at each Master Mode stage, as in GetMasterMaxPoints
	const TArray<ECampaignLesson> Lessons = UCampaignTree::GetColumnLessons(Column);
	const TArray<FStage>& Master = GetMasterStages(ECampaignMode::Campaign);
	if (Lessons.IsEmpty() || Master.IsEmpty())
	{
		return false;
	}
	const int32 MasterMax = Master.Last().Required + 4;
	for (ECampaignLesson Lesson : Lessons)
	{
		const FLessonProgress* Progress = Data.CampaignLessons.Find(Lesson);
		if (!Progress || !Progress->bFinalCompleted || Progress->MasterPoints < MasterMax)
		{
			return false;
		}
	}
	return true;
}

bool UCampaignSubsystem::IsAllMasterCompleted() const
{
	for (int32 Column = 0; Column < UCampaignTree::GetNumColumns(); Column++)
	{
		if (!IsMasterColumnCompleted(Column))
		{
			return false;
		}
	}
	return true;
}

ECampaignMode UCampaignSubsystem::GetMode()
{
	const UCampaignSubsystem* Campaign = Instance.Get();
	return Campaign ? Campaign->Data.Mode : ECampaignMode::Lessons;
}

void UCampaignSubsystem::SetMode(ECampaignMode NewMode)
{
	if (Data.Mode == NewMode)
	{
		return;
	}

	// The session belongs to the track it was started in
	Data.bInSession = false;
	Data.bPuzzleOpen = false;
	Data.Mode = NewMode;
	UncelebratedLesson.Reset();
	Save();
	OnProgressChanged.Broadcast();
}

bool UCampaignSubsystem::IsCampaignModeUnlocked() const
{
	for (const TArray<ECampaignLesson>& Column : UCampaignTree::GetColumns())
	{
		for (ECampaignLesson Lesson : Column)
		{
			const FLessonProgress* Progress = Data.Lessons.Find(Lesson);
			if (!Progress || !Progress->bFinalCompleted)
			{
				return false;
			}
		}
	}
	return true;
}

bool UCampaignSubsystem::IsCampaignCompleted() const
{
	for (const TArray<ECampaignLesson>& Column : UCampaignTree::GetColumns())
	{
		for (ECampaignLesson Lesson : Column)
		{
			const FLessonProgress* Progress = Data.CampaignLessons.Find(Lesson);
			if (!Progress || !Progress->bFinalCompleted)
			{
				return false;
			}
		}
	}
	return true;
}

int32 UCampaignSubsystem::GetNumStagesFor(ECampaignMode Mode)
{
	return GetStages(Mode).Num();
}

int32 UCampaignSubsystem::GetStageSizeFor(ECampaignMode Mode, int32 Stage)
{
	return GetStage(Mode, Stage).Size;
}

int32 UCampaignSubsystem::GetStageDifficultyFor(ECampaignMode Mode, int32 Stage)
{
	return GetStage(Mode, Stage).Difficulty;
}

int32 UCampaignSubsystem::GetNumStages()
{
	return GetNumStagesFor(GetMode());
}

float UCampaignSubsystem::GetCompletionFraction(ECampaignMode Mode, bool bMaster) const
{
	const TArray<FStage>& Stages = bMaster ? GetMasterStages(Mode) : GetStages(Mode);
	if (Stages.IsEmpty())
	{
		return 0.f;
	}
	const int32 Required = Stages.Last().Required;
	const int32 Maximum = Required + (bMaster ? 4 : Mode == ECampaignMode::Lessons ? 3 : 1);
	const auto& ProgressByLesson = Mode == ECampaignMode::Lessons ? Data.Lessons : Data.CampaignLessons;
	int32 Earned = 0;
	int32 Possible = 0;
	for (const TArray<ECampaignLesson>& Column : UCampaignTree::GetColumns())
	{
		for (ECampaignLesson Lesson : Column)
		{
			Possible += Maximum;
			if (const FLessonProgress* Progress = ProgressByLesson.Find(Lesson))
			{
				Earned += bMaster
					? (Progress->bFinalCompleted ? FMath::Clamp(Progress->MasterPoints, 0, Maximum) : 0)
					: (Progress->bFinalCompleted ? Maximum : FMath::Clamp(Progress->Points, 0, Required));
			}
		}
	}
	return Possible > 0 ? static_cast<float>(Earned) / Possible : 0.f;
}

int32 UCampaignSubsystem::GetMaxPoints()
{
	return GetStages(GetMode()).Last().Required;
}

int32 UCampaignSubsystem::GetMaxPuzzleScore()
{
	return GetMode() == ECampaignMode::Campaign ? 1 : 3;
}

int32 UCampaignSubsystem::GetStageSize(int32 Stage)
{
	// A lesson tutorial about to be set up is played as the lesson's first stage (WBP_GameSelect's OnLessonStageChosen
	// sizes the puzzle with this), at its own size (4x4 for Between, Chain and Either Neighbor)
	const UCampaignSubsystem* Campaign = Instance.Get();
	if (Stage == 0 && Campaign && Campaign->bTutorialPending && Campaign->TutorialLesson.IsSet())
	{
		return GetLessonTutorialSize(Campaign->TutorialLesson.GetValue());
	}
	return GetStageSizeFor(GetMode(), Stage);
}

int32 UCampaignSubsystem::GetStageDifficulty(int32 Stage)
{
	return GetStageDifficultyFor(GetMode(), Stage);
}

int32 UCampaignSubsystem::GetStagePointsRequired(int32 Stage)
{
	return GetStage(GetMode(), Stage).Required;
}

FText UCampaignSubsystem::GetStageDisplayName(int32 Stage)
{
	if (Stage == GetFinalStage())
	{
		return LOCTEXT("StageFinal", "Final");
	}

	static const FText Difficulties[] = { LOCTEXT("Easy", "Easy"), LOCTEXT("Normal", "Normal"), LOCTEXT("Hard", "Hard") };
	const FStage& Def = GetStage(GetMode(), Stage);
	const FText Name = FText::Format(LOCTEXT("StageName", "{0}x{0} {1}"), Def.Size, Difficulties[FMath::Clamp(Def.Difficulty, 0, 2)]);
	return IsMasterStage(Stage) ? FText::Format(LOCTEXT("MasterStageName", "Master {0}"), Name) : Name;
}

const TMap<ECampaignLesson, FLessonProgress>& UCampaignSubsystem::GetProgressMap() const
{
	return Data.Mode == ECampaignMode::Campaign ? Data.CampaignLessons : Data.Lessons;
}

FLessonProgress UCampaignSubsystem::GetLessonProgress(ECampaignLesson Lesson) const
{
	const FLessonProgress* Progress = GetProgressMap().Find(Lesson);
	return Progress ? *Progress : FLessonProgress();
}

int32 UCampaignSubsystem::GetLessonPoints(ECampaignLesson Lesson) const
{
	return GetLessonProgress(Lesson).Points;
}

double UCampaignSubsystem::GetTotalPlaySeconds(ECampaignMode Mode) const
{
	const auto& ProgressByLesson = Mode == ECampaignMode::Lessons ? Data.Lessons : Data.CampaignLessons;
	double Total = 0.0;
	for (const auto& Entry : ProgressByLesson)
	{
		Total += FMath::Max(Entry.Value.PlaySeconds, 0.f);
	}
	return Total;
}

float UCampaignSubsystem::GetLessonPlaySeconds(ECampaignLesson Lesson) const
{
	return GetLessonProgress(Lesson).PlaySeconds;
}

int32 UCampaignSubsystem::GetCurrentStage(ECampaignLesson Lesson) const
{
	// The last stage whose requirement is met
	const int32 Points = GetLessonPoints(Lesson);
	int32 Stage = 0;
	while (Stage + 1 < GetNumStages() && Points >= GetStagePointsRequired(Stage + 1))
	{
		Stage++;
	}
	return Stage;
}

bool UCampaignSubsystem::IsStageUnlocked(ECampaignLesson Lesson, int32 Stage) const
{
	if (IsMasterStage(Stage))
	{
		return IsMasterUnlocked(Lesson) && GetMasterPoints(Lesson) >= GetMasterStagePointsRequired(Stage);
	}
	return Stage >= 0 && Stage < GetNumStages() && GetLessonPoints(Lesson) >= GetStagePointsRequired(Stage);
}

bool UCampaignSubsystem::IsLessonCompleted(ECampaignLesson Lesson) const
{
	return GetLessonProgress(Lesson).bFinalCompleted;
}

bool UCampaignSubsystem::IsLessonUnlocked(ECampaignLesson Lesson) const
{
	const int32 LessonColumn = UCampaignTree::GetLessonColumn(Lesson);
	if (LessonColumn == INDEX_NONE)
	{
		return false;
	}

	for (int32 Column = 0; Column < LessonColumn; Column++)
	{
		for (ECampaignLesson Earlier : UCampaignTree::GetColumnLessons(Column))
		{
			if (!IsLessonCompleted(Earlier))
			{
				return false;
			}
		}
	}
	return true;
}

TArray<ECampaignLesson> UCampaignSubsystem::GetCompletedLessons() const
{
	TArray<ECampaignLesson> Completed;
	for (const TPair<ECampaignLesson, FLessonProgress>& Pair : GetProgressMap())
	{
		if (Pair.Value.bFinalCompleted)
		{
			Completed.Add(Pair.Key);
		}
	}
	return Completed;
}

void UCampaignSubsystem::RequestLessonPuzzle(ECampaignLesson Lesson, int32 Stage)
{
	if (!IsLessonUnlocked(Lesson) || !IsStageUnlocked(Lesson, Stage))
	{
		return;
	}

	// Lessons and the daily puzzle don't mix
	UDailySubsystem::StopDaily(this);
	ForgetTutorialIcons();

	// A different lesson or stage abandons the open puzzle; the same one resumes it
	if (!Data.bInSession || Data.SessionLesson != Lesson || Data.SessionStage != Stage)
	{
		Data.bPuzzleOpen = false;
	}

	Data.bInSession = true;
	Data.SessionLesson = Lesson;
	Data.SessionStage = Stage;
	Save();

	OnLessonPuzzleRequested.Broadcast(Lesson, Stage);
}

int32 UCampaignSubsystem::GetGenerationSeed(ECampaignMode Mode, ECampaignLesson Lesson, int32 Stage, int32 Seed, bool bPoolSequence)
{
	// Each stage's puzzle counter starts at 0, but every lesson and stage gets its own puzzles:
	// a unique generator seed per (lesson, stage, counter). Campaign puzzles are flagged in bit 28, Master Mode
	// puzzles also in bit 27 (their own range, so the campaign's seeds are unchanged).
	const int32 NumStages = GetNumStagesFor(Mode);
	const int32 NumMaster = GetMasterStages(Mode).Num();
	if (Stage >= NumStages && NumMaster > 0)
	{
		// The first 20 counters address the compiled pool. Live generation starts after its 100 sampled seeds.
		// The offline exporter passes false to sample that original contiguous range.
		if (bPoolSequence && Seed >= FMasterPuzzlePool::PuzzlesPerStage)
			Seed += FMasterPuzzlePool::SamplesPerStage - FMasterPuzzlePool::PuzzlesPerStage;
		return (((Seed * NumMaster + (Stage - NumStages)) << 6) | (int32(Lesson) & 63)) | (1 << 28) | (1 << 27);
	}
	const int32 Seeds = ((Seed * NumStages + Stage) << 6) | (int32(Lesson) & 63);
	return Mode == ECampaignMode::Campaign ? (Seeds | (1 << 28)) : Seeds;
}

int32 UCampaignSubsystem::GetGenerationCandidates(ECampaignMode Mode, int32 Stage)
{
	// Master difficulty is curated offline; after that pool, generate individual puzzles normally.
	return Stage >= GetNumStagesFor(Mode) && GetMasterStages(Mode).Num() > 0 ? MasterCandidates : 1;
}

bool UCampaignSubsystem::StartLessonPuzzle(ECampaignLesson Lesson, int32 Stage, UPuzzle* Puzzle)
{
	if (!Puzzle || !IsStageUnlocked(Lesson, Stage) || !UPuzzle::IsLessonAvailable(Lesson, GetStageSize(Stage)))
	{
		return false;
	}

	FLessonProgress& Progress = GetMutableProgress(Lesson);
	int32 Seed = Progress.NextSeed[Stage];

	// A seed that can't produce a puzzle requiring the lesson is skipped for good, so the stage's
	// puzzle order stays the same every time
	// Campaign puzzles may use every clue type: all the lessons are done
	const bool bAllClueTypes = Data.Mode == ECampaignMode::Campaign;
	for (int32 Attempt = 0; Attempt < 20; Attempt++, Seed++)
	{
		if (!Puzzle->InitCampaign(GetGenerationSeed(Data.Mode, Lesson, Stage, Seed), GetStageSize(Stage), GetStageDifficulty(Stage), Lesson, bAllClueTypes,
			GetGenerationCandidates(Data.Mode, Stage)))
		{
			continue;
		}

		Progress.NextSeed[Stage] = Seed;

		// Campaign puzzles are scored like Free Play, from the rating: rate it now, while the player is starting
		if (bAllClueTypes)
		{
			Puzzle->GetRating();
		}

		// Every start is a new play of the puzzle: InitCampaign cleared the hint counts
		Data.OpenSeed = Seed;
		Data.bInSession = true;
		Data.SessionLesson = Lesson;
		Data.SessionStage = Stage;
		Data.bPuzzleOpen = true;
		Save();
		return true;
	}

	return false;
}

bool UCampaignSubsystem::IsInLessonSession() const
{
	return Data.bInSession;
}

ECampaignLesson UCampaignSubsystem::GetSessionLesson() const
{
	return Data.SessionLesson;
}

int32 UCampaignSubsystem::GetSessionStage() const
{
	return Data.SessionStage;
}

FLessonPuzzleResult UCampaignSubsystem::FinishLessonPuzzle(UPuzzle* Puzzle)
{
	FLessonPuzzleResult Result;
	if (!Data.bInSession || !Puzzle)
	{
		return Result;
	}

	Result.Lesson = Data.SessionLesson;
	Result.Stage = Data.SessionStage;
	Result.bSolved = Puzzle->IsSolved();
	Result.Score = Data.Mode == ECampaignMode::Campaign ? 1 : Puzzle->GetCampaignScore();
	Result.bUsedHints = Puzzle->m_HintsUsed > 0;
	Result.bUsedLessonHint = Puzzle->m_LessonHintsUsed > 0;
	Result.bFirstFinish = Data.bPuzzleOpen;

	FLessonProgress& Progress = GetMutableProgress(Result.Lesson);
	Result.bMaster = IsMasterStage(Result.Stage);
	Result.PreviousPoints = Result.bMaster ? Progress.MasterPoints : Progress.Points;
	// Before this puzzle's points can move the current stage on
	Result.bReplay = Result.Stage != (Result.bMaster ? GetCurrentMasterStage(Result.Lesson) : GetCurrentStage(Result.Lesson));

	// Scored once, when first solved. A board with mistakes earns nothing and the puzzle stays open, so the
	// player can restart it and still earn its points.
	if (Data.bPuzzleOpen && Result.bSolved)
	{
		Data.bPuzzleOpen = false;
		Progress.NextSeed[Result.Stage] = Data.OpenSeed + 1;

		const int32 MaxPoints = GetMaxPoints();
		if (Result.bMaster)
		{
			// Master Mode keeps its own count: only its current stage counts, like the campaign
			const int32 MasterMax = GetMasterMaxPoints();
			const int32 StageBefore = GetCurrentMasterStage(Result.Lesson);
			if (Result.Stage == StageBefore && Progress.MasterPoints < MasterMax)
			{
				Progress.MasterPoints++;
				Result.PointsEarned = 1;
				Result.bStageUnlocked = GetCurrentMasterStage(Result.Lesson) > StageBefore;
				Result.bMasterCompleted = Progress.MasterPoints == MasterMax;
			}
		}
		else if (Result.Stage == GetFinalStage())
		{
			// The final completes the lesson whatever hints were used
			Result.bLessonCompleted = !Progress.bFinalCompleted;
			Progress.bFinalCompleted = true;
			if (Result.bLessonCompleted)
			{
				UncelebratedLesson = Result.Lesson;
				// The last lesson: Campaign mode and the Garden Visitors open
				bLessonsCompletionPending |= Data.Mode == ECampaignMode::Lessons && IsCampaignModeUnlocked();
				// The campaign's last: the Mythical Creatures open
				bCampaignCompletionPending |= Data.Mode == ECampaignMode::Campaign && IsCampaignCompleted();
			}
		}
		else if (Result.Stage == GetCurrentStage(Result.Lesson) && Progress.Points < MaxPoints)
		{
			// Only the stage currently being worked on earns points; replays of earlier stages don't
			const int32 StageBefore = GetCurrentStage(Result.Lesson);
			Progress.Points = FMath::Min(MaxPoints, Result.PreviousPoints + Result.Score);
			Result.PointsEarned = Progress.Points - Result.PreviousPoints;
			Result.bStageUnlocked = GetCurrentStage(Result.Lesson) > StageBefore;
		}
	}

	Result.TotalPoints = Result.bMaster ? Progress.MasterPoints : Progress.Points;
	LastResult = Result;
	if (Result.bSolved && Result.bFirstFinish)
		if (UPlayerStatsSubsystem* Stats = UPlayerStatsSubsystem::Get(this)) Stats->RecordPuzzle(Puzzle);

	Save();
	OnProgressChanged.Broadcast();
	return Result;
}

void UCampaignSubsystem::PrepareNextLessonPuzzle(const UObject* WorldContextObject, int32& Size, int32& Difficulty)
{
	Size = GetStageSize(0);
	Difficulty = GetStageDifficulty(0);

	UCampaignSubsystem* Campaign = Get(WorldContextObject);
	if (!Campaign)
	{
		return;
	}

	// Next puzzle moves on through the lesson: the stage that currently earns points (the final once all points are
	// earned), as the last puzzle may have unlocked it. In Master Mode, its current stage. (Master Mode itself is only
	// entered from the campaign tree, never by Next.) After a replay of another stage (FLessonPuzzleResult::bReplay),
	// that same stage again.
	FCampaignSaveData& SaveData = Campaign->Data;
	const ECampaignLesson Lesson = SaveData.SessionLesson;
	const bool bToMaster = Campaign->IsMasterUnlocked(Lesson) && IsMasterStage(SaveData.SessionStage);
	const int32 CurrentStage = bToMaster ? Campaign->GetCurrentMasterStage(Lesson) : Campaign->GetCurrentStage(Lesson);
	const FLessonPuzzleResult& Last = Campaign->LastResult;
	const bool bReplaying = Last.bReplay && Last.Lesson == Lesson && Last.Stage == SaveData.SessionStage;
	if (SaveData.bInSession && !bReplaying && SaveData.SessionStage != CurrentStage)
	{
		SaveData.SessionStage = CurrentStage;
		SaveData.bPuzzleOpen = false;
		Campaign->Save();
	}

	Size = GetStageSize(SaveData.SessionStage);
	Difficulty = GetStageDifficulty(SaveData.SessionStage);
}

bool UCampaignSubsystem::ConsumeLessonsCompletion()
{
	const bool bPending = bLessonsCompletionPending;
	bLessonsCompletionPending = false;
	return bPending;
}

bool UCampaignSubsystem::ConsumeCampaignCompletion()
{
	const bool bPending = bCampaignCompletionPending;
	bCampaignCompletionPending = false;
	return bPending;
}

bool UCampaignSubsystem::ConsumeNewPlayerStart()
{
	const bool bNew = bNewPlayerStart;
	bNewPlayerStart = false;
	return bNew;
}

bool UCampaignSubsystem::ConsumeLessonCompletion(ECampaignLesson& Lesson)
{
	if (!UncelebratedLesson.IsSet())
	{
		return false;
	}
	Lesson = UncelebratedLesson.GetValue();
	UncelebratedLesson.Reset();
	return true;
}

int32 UCampaignSubsystem::GetStageSeed(ECampaignLesson Lesson, int32 Stage) const
{
	const FLessonProgress* Progress = GetProgressMap().Find(Lesson);
	return Progress && Progress->NextSeed.IsValidIndex(Stage) ? Progress->NextSeed[Stage] : 0;
}

bool UCampaignSubsystem::CanResumeLessonPuzzle(ECampaignMode Mode, ECampaignLesson Lesson, int32 Stage, int32 Seed) const
{
	// Solving the puzzle moved the stage on to its next seed
	const FLessonProgress* Progress = (Mode == ECampaignMode::Campaign ? Data.CampaignLessons : Data.Lessons).Find(Lesson);
	return Progress && Progress->NextSeed.IsValidIndex(Stage) && Progress->NextSeed[Stage] == Seed &&
		(Mode == ECampaignMode::Lessons || IsCampaignModeUnlocked());
}

bool UCampaignSubsystem::ResumeLessonPuzzle(ECampaignMode Mode, ECampaignLesson Lesson, int32 Stage, int32 Seed)
{
	if (!CanResumeLessonPuzzle(Mode, Lesson, Stage, Seed))
	{
		return false;
	}
	SetMode(Mode);
	if (!IsStageUnlocked(Lesson, Stage))
	{
		return false;
	}
	Data.bInSession = true;
	Data.SessionLesson = Lesson;
	Data.SessionStage = Stage;
	Data.bPuzzleOpen = true;
	Data.OpenSeed = Seed;
	Save();
	return true;
}

void UCampaignSubsystem::EndLessonSession()
{
	if (Data.bInSession)
	{
		Data.bInSession = false;
		Data.bPuzzleOpen = false;
		Save();
	}
}

void UCampaignSubsystem::CompleteAllLessons()
{
	bLessonsCompletionPending |= !IsCampaignModeUnlocked();
	for (const TArray<ECampaignLesson>& Column : UCampaignTree::GetColumns())
	{
		for (ECampaignLesson Lesson : Column)
		{
			FLessonProgress& Progress = Data.Lessons.FindOrAdd(Lesson);
			Progress.Points = GetStages(ECampaignMode::Lessons).Last().Required;
			Progress.bFinalCompleted = true;
		}
	}
	Save();
	OnProgressChanged.Broadcast();
}

void UCampaignSubsystem::DebugSetLesson(ECampaignLesson Lesson, int32 Points, bool bFinalCompleted, bool bCelebrate)
{
	const bool bWasUnlocked = IsCampaignModeUnlocked();
	const bool bWasCompleted = IsCampaignCompleted();
	if (Data.bInSession && Data.SessionLesson == Lesson)
	{
		Data.bInSession = false;
		Data.bPuzzleOpen = false;
	}

	FLessonProgress& Progress = GetMutableProgress(Lesson);
	Progress.Points = FMath::Clamp(Points, 0, GetMaxPoints());
	Progress.bFinalCompleted = bFinalCompleted;
	Progress.MasterPoints = 0;
	Progress.bMasterRevealed = false;
	if (bCelebrate && bFinalCompleted)
	{
		UncelebratedLesson = Lesson;
		bLessonsCompletionPending |= !bWasUnlocked && IsCampaignModeUnlocked();
		bCampaignCompletionPending |= Data.Mode == ECampaignMode::Campaign && !bWasCompleted && IsCampaignCompleted();
	}
	else if (UncelebratedLesson.IsSet() && UncelebratedLesson.GetValue() == Lesson)
	{
		UncelebratedLesson.Reset();
	}
	Save();
	OnProgressChanged.Broadcast();
}

void UCampaignSubsystem::DebugSetMaster(ECampaignLesson Lesson, int32 MasterPoints)
{
	if (GetNumMasterStages() == 0)
	{
		return;
	}
	if (Data.bInSession && Data.SessionLesson == Lesson)
	{
		Data.bInSession = false;
		Data.bPuzzleOpen = false;
	}

	FLessonProgress& Progress = GetMutableProgress(Lesson);
	Progress.Points = GetMaxPoints();
	Progress.bFinalCompleted = true;
	Progress.MasterPoints = FMath::Clamp(MasterPoints, 0, GetMasterMaxPoints());
	Progress.bMasterRevealed = true;
	if (UncelebratedLesson.IsSet() && UncelebratedLesson.GetValue() == Lesson)
	{
		UncelebratedLesson.Reset();
	}
	Save();
	OnProgressChanged.Broadcast();
}

void UCampaignSubsystem::DebugSkipCelebrations()
{
	UncelebratedLesson.Reset();
	bLessonsCompletionPending = false;
	bCampaignCompletionPending = false;
}

void UCampaignSubsystem::DebugResetMode()
{
	(Data.Mode == ECampaignMode::Campaign ? Data.CampaignLessons : Data.Lessons).Reset();
	Data.bInSession = false;
	Data.bPuzzleOpen = false;
	UncelebratedLesson.Reset();
	Save();
	OnProgressChanged.Broadcast();
}

void UCampaignSubsystem::ResetAllProgress()
{
	Data = FCampaignSaveData();
	UncelebratedLesson.Reset();
	Save();
	OnProgressChanged.Broadcast();
}

bool UCampaignSubsystem::AreAssistsAllowed(const UObject* WorldContextObject)
{
	const UCampaignSubsystem* Campaign = Get(WorldContextObject);
	return !Campaign || !Campaign->IsInLessonSession() || !IsMasterStage(Campaign->GetSessionStage());
}

UCampaignSubsystem* UCampaignSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UCampaignSubsystem>() : nullptr;
}

void UCampaignSubsystem::InitPuzzleForPlay(const UObject* WorldContextObject, UPuzzle* Puzzle, int32 Number, int32 Size, int32 Difficulty)
{
	if (!Puzzle)
	{
		return;
	}

	UCampaignSubsystem* Campaign = Get(WorldContextObject);
	// The tutorial puzzle, once: any other puzzle set up after it ends the tutorial
	if (Campaign)
	{
		Campaign->bPlayingTutorial = Campaign->bTutorialPending;
		Campaign->bTutorialPending = false;
	}
	if (Campaign && Campaign->bPlayingTutorial && Campaign->TutorialLesson.IsSet())
	{
		// A lesson's tutorial: its fixed puzzle, made as the lesson's first stage (3x3 Easy) makes its puzzles
		Campaign->TutorialStarts++;
		const ECampaignLesson Lesson = Campaign->TutorialLesson.GetValue();
		if (!Puzzle->InitCampaign(GetLessonTutorialSeed(Lesson), GetLessonTutorialSize(Lesson),
			GetStageDifficultyFor(ECampaignMode::Lessons, 0), Lesson))
		{
			UE_LOG(LogTemp, Warning, TEXT("Lesson tutorial: seed %d makes no puzzle for lesson %d"), GetLessonTutorialSeed(Lesson), int32(Lesson));
		}
		ApplyLessonTutorialSetup(*Puzzle, Lesson);
		Puzzle->GetRating();
		UPuzzleSlotSubsystem::NotePuzzleStarted(WorldContextObject);
		return;
	}
	if (Campaign && Campaign->bPlayingTutorial)
	{
		Campaign->TutorialStarts++;
		Puzzle->m_ExcludedClues = ~((1 << int32(ECampaignLesson::VerticalTwo)) | (1 << int32(ECampaignLesson::TwoNot)) |
			(1 << int32(ECampaignLesson::Span)) | (1 << int32(ECampaignLesson::Given)));
		Puzzle->Init(TutorialSeed, TutorialSize, TutorialDifficulty);
		Puzzle->GetRating();
		UPuzzleSlotSubsystem::NotePuzzleStarted(WorldContextObject);
		return;
	}
	if (Campaign && Campaign->IsInLessonSession())
	{
		if (Campaign->StartLessonPuzzle(Campaign->GetSessionLesson(), Campaign->GetSessionStage(), Puzzle))
		{
			UPuzzleSlotSubsystem::NotePuzzleStarted(WorldContextObject);
			return;
		}
		// The lesson can't be played any more (shouldn't happen); fall back to a classic puzzle
		Campaign->EndLessonSession();
	}

	// The daily puzzle: everything comes from its date (a reload rebuilds the same puzzle)
	FDailyPuzzleSpec Daily;
	const UDailySubsystem* DailySubsystem = UDailySubsystem::Get(WorldContextObject);
	if (DailySubsystem && DailySubsystem->GetActiveSpec(Daily))
	{
		Puzzle->m_ExcludedClues = Daily.ExcludedClueMask;
		Puzzle->Init(Daily.Seed, Daily.Size, Daily.Difficulty);
		Puzzle->GetRating();
		UPuzzleSlotSubsystem::NotePuzzleStarted(WorldContextObject);
		return;
	}

	// Free play: only the clue types the player chose
	if (const UFreePlaySubsystem* FreePlay = UFreePlaySubsystem::Get(WorldContextObject))
	{
		Puzzle->m_ExcludedClues = FreePlay->GetExcludedClueMask();
	}
	Puzzle->Init(Number, Size, Difficulty);

	// Rate it now, while the player is starting, rather than on the end screen
	Puzzle->GetRating();
	UPuzzleSlotSubsystem::NotePuzzleStarted(WorldContextObject);
}

bool UCampaignSubsystem::HandlePuzzleFinished(const UObject* WorldContextObject, UPuzzle* Puzzle)
{
	UCampaignSubsystem* Campaign = Get(WorldContextObject);
	// The tutorial puzzle is no Free Play puzzle: the puzzle number stays
	if (Campaign && Campaign->bPlayingTutorial)
	{
		return true;
	}
	if (!Campaign || !Campaign->IsInLessonSession())
	{
		return false;
	}

	if (Campaign->Data.bPuzzleOpen)
	{
		Campaign->FinishLessonPuzzle(Puzzle);
	}
	return true;
}

bool UCampaignSubsystem::IsPlayingLesson(const UObject* WorldContextObject)
{
	const UCampaignSubsystem* Campaign = Get(WorldContextObject);
	return Campaign && Campaign->IsInLessonSession();
}

namespace
{
	/** The tutorial's icons, a row each: sets from Icons/Basic by Id (whether or not the player has unlocked them),
	 *  then their icons by Id. A 3x3 tutorial uses the first three of each of the first three; a 4x4 one all of them */
	struct FTutorialIconRow
	{
		const TCHAR* Set;
		const TCHAR* Icons[UCampaignSubsystem::MaxTutorialSize];
	};
	const FTutorialIconRow TutorialIcons[UCampaignSubsystem::MaxTutorialSize] = {
		{ TEXT("MasterRewardGems"), { TEXT("Heart"), TEXT("Triangle"), TEXT("Star"), TEXT("Crescent") } },
		{ TEXT("MythicalCreatures"), { TEXT("Dragon"), TEXT("Unicorn"), TEXT("Phoenix"), TEXT("Griffin") } },
		{ TEXT("GardenVisitors"), { TEXT("Butterfly"), TEXT("Bee"), TEXT("Ladybug"), TEXT("Snail") } },
		{ TEXT("Fruits"), { TEXT("Apple"), TEXT("Orange"), TEXT("Pear"), TEXT("Peach") } },
	};

	/** Fills one of PC_Happiness's string (or name) arrays */
	void SetStringArray(UObject* Object, const TCHAR* PropertyName, const TArray<FString>& Values)
	{
		const FArrayProperty* Property = Object ? FindFProperty<FArrayProperty>(Object->GetClass(), PropertyName) : nullptr;
		if (!Property)
		{
			UE_LOG(LogTemp, Warning, TEXT("Tutorial: the player controller has no %s"), PropertyName);
			return;
		}
		FScriptArrayHelper Array(Property, Property->ContainerPtrToValuePtr<void>(Object));
		Array.Resize(Values.Num());
		for (int32 i = 0; i < Values.Num(); i++)
		{
			if (const FStrProperty* Str = CastField<FStrProperty>(Property->Inner))
			{
				Str->SetPropertyValue(Array.GetRawPtr(i), Values[i]);
			}
			else if (const FNameProperty* Name = CastField<FNameProperty>(Property->Inner))
			{
				Name->SetPropertyValue(Array.GetRawPtr(i), FName(*Values[i]));
			}
		}
	}
}

void UCampaignSubsystem::StartTutorial()
{
	UDailySubsystem::StopDaily(this);
	EndLessonSession();
	bTutorialPending = true;
	TutorialLesson.Reset();
	SetPuzzleIcons(true);
}

void UCampaignSubsystem::StartLessonTutorial(ECampaignLesson Lesson)
{
	if (!HasLessonTutorial(Lesson))
	{
		return;
	}
	StartTutorial();
	TutorialLesson = Lesson;
	if (GetLessonTutorialSize(Lesson) != TutorialSize)
	{
		SetPuzzleIcons(true, GetLessonTutorialSize(Lesson));
	}
}

void UCampaignSubsystem::ApplyLessonTutorialSetup(UPuzzle& Puzzle, ECampaignLesson Lesson)
{
	if (Lesson == ECampaignLesson::EitherOr)
	{
		Puzzle.AddGiven(2, 2);	// the bee (seed 12)
	}
}

int32 UCampaignSubsystem::GetLessonTutorialSize(ECampaignLesson Lesson)
{
	return Lesson == ECampaignLesson::Between || Lesson == ECampaignLesson::Chain || Lesson == ECampaignLesson::NextToEitherOr
		? MaxTutorialSize : GetStageSizeFor(ECampaignMode::Lessons, 0);
}

int32 UCampaignSubsystem::GetLessonTutorialSeed(ECampaignLesson Lesson)
{
	switch (Lesson)
	{
		// Each lesson's 3x3 Easy first stage puzzle, from seeds 1-40 (Tools/puzzle.sh -lesson=<Lesson> -size=3 -diff=0
		// -seeds=1-40 -mode=trace): the first hint from the lesson's clue (EitherOr has none: there the second), and as
		// many of the hints from it as there can be
		case ECampaignLesson::VerticalTwo:		return 10;
		case ECampaignLesson::VerticalThree:	return 27;
		case ECampaignLesson::NextTo:			return 1041;	// no ruled-out icons, one given; five Next To eliminations, then two placements from its one vertical clue (seeds 1-3000)
		case ECampaignLesson::DirectlyLeftOf:	return 14;
		case ECampaignLesson::Span:				return 8;
		case ECampaignLesson::Edge:				return 32;
		case ECampaignLesson::TwoNot:			return 23;
		case ECampaignLesson::ThreeNot:			return 10;
		case ECampaignLesson::NotNextTo:		return 13;
		case ECampaignLesson::SpanNotSide:		return 6;
		case ECampaignLesson::Gap:				return 11;
		case ECampaignLesson::SpanNotMid:		return 9;
		case ECampaignLesson::LeftOf:			return 8;
		case ECampaignLesson::NotLeftOf:		return 30;
		case ECampaignLesson::Between:			return 88;	// 4x4 (GetLessonTutorialSize): every one of its 12 steps from a Between clue, the first two the star out of the end columns (seeds 1-300)
		case ECampaignLesson::Chain:			return 193;	// 4x4 (GetLessonTutorialSize): every one of its 11 steps from a Chain clue, the shortest such (seeds 1-300)
		case ECampaignLesson::AllApart:			return 14;
		case ECampaignLesson::EitherOr:			return 12;
		case ECampaignLesson::NextToEitherOr:	return 1205;	// 4x4 (GetLessonTutorialSize): every one of its 13 steps from a Next To Either clue, the first a plain elimination (seeds 1-5000)
		default:								return INDEX_NONE;
	}
}

void UCampaignSubsystem::SetTutorialCompleted()
{
	if (!Data.bTutorialCompleted)
	{
		Data.bTutorialCompleted = true;
		Save();
	}
}

void UCampaignSubsystem::SetLessonTutorialDone(ECampaignLesson Lesson)
{
	if (!Data.LessonTutorialsDone.Contains(Lesson))
	{
		Data.LessonTutorialsDone.Add(Lesson);
		Save();
	}
}

void UCampaignSubsystem::SetPuzzleIcons(bool bTutorial, int32 Size) const
{
	UObject* PC = GetGameInstance() ? UGameplayStatics::GetPlayerController(GetGameInstance()->GetWorld(), 0) : nullptr;
	TArray<FString> Sets, Icons;
	Size = FMath::Clamp(Size, 1, MaxTutorialSize);
	for (int32 Row = 0; bTutorial && Row < Size; Row++)
	{
		Sets.Add(TutorialIcons[Row].Set);
		for (int32 Icon = 0; Icon < Size; Icon++)
		{
			Icons.Add(TutorialIcons[Row].Icons[Icon]);
		}
	}
	SetStringArray(PC, TEXT("HappinessIconSets"), Sets);
	SetStringArray(PC, TEXT("HappinessIcons"), Icons);
	// The tutorial's sets may still be locked: the player's collection, where the puzzle finds them, has them meanwhile
	if (UIconSetSubsystem* IconSets = GetGameInstance() ? GetGameInstance()->GetSubsystem<UIconSetSubsystem>() : nullptr)
	{
		TArray<FName> Ids;
		for (const FString& Set : Sets)
		{
			Ids.Add(FName(*Set));
		}
		IconSets->SetBorrowedSets(Ids);
	}
}

void UCampaignSubsystem::ForgetTutorialIcons()
{
	if (bPlayingTutorial || bTutorialPending)
	{
		bTutorialPending = false;
		bPlayingTutorial = false;
		TutorialLesson.Reset();
		SetPuzzleIcons(false);
	}
}

bool UCampaignSubsystem::IsPlayingTutorial(const UObject* WorldContextObject)
{
	const UCampaignSubsystem* Campaign = Get(WorldContextObject);
	return Campaign && Campaign->bPlayingTutorial;
}

bool UCampaignSubsystem::IsPlayingMainTutorial(const UObject* WorldContextObject)
{
	const UCampaignSubsystem* Campaign = Get(WorldContextObject);
	return Campaign && Campaign->bPlayingTutorial && !Campaign->TutorialLesson.IsSet();
}

TOptional<ECampaignLesson> UCampaignSubsystem::GetPlayingLessonTutorial(const UObject* WorldContextObject)
{
	const UCampaignSubsystem* Campaign = Get(WorldContextObject);
	return Campaign && Campaign->bPlayingTutorial ? Campaign->TutorialLesson : TOptional<ECampaignLesson>();
}

int32 UCampaignSubsystem::GetTutorialStarts(const UObject* WorldContextObject)
{
	const UCampaignSubsystem* Campaign = Get(WorldContextObject);
	return Campaign ? Campaign->TutorialStarts : 0;
}

void UCampaignSubsystem::StopPlayingLesson(const UObject* WorldContextObject)
{
	if (UCampaignSubsystem* Campaign = Get(WorldContextObject))
	{
		Campaign->ForgetTutorialIcons();
		Campaign->EndLessonSession();
	}
}

FLessonProgress& UCampaignSubsystem::GetMutableProgress(ECampaignLesson Lesson)
{
	TMap<ECampaignLesson, FLessonProgress>& Map = Data.Mode == ECampaignMode::Campaign ? Data.CampaignLessons : Data.Lessons;
	FLessonProgress& Progress = Map.FindOrAdd(Lesson);
	if (Progress.NextSeed.Num() < GetNumStages() + GetNumMasterStages())
	{
		Progress.NextSeed.SetNumZeroed(GetNumStages() + GetNumMasterStages());
	}
	return Progress;
}

bool UCampaignSubsystem::TickPlayTime(float DeltaTime)
{
	// The session puzzle is being played while PC_Happiness holds it (HappinessPuzzle: set when it starts or resumes,
	// cleared on leaving it) and the puzzle screen's pause menu is closed. Solving it closes it (bPuzzleOpen).
	// The time goes to disk with the next save, which every move makes.
	const UPuzzleSlotSubsystem* Slots = UPuzzleSlotSubsystem::Get(this);
	const EPuzzleSlot PlayingSlot = Slots ? Slots->GetPlayingSlot() : EPuzzleSlot::None;
	const bool bLesson = PlayingSlot == EPuzzleSlot::Lessons || PlayingSlot == EPuzzleSlot::Campaign;
	if (PlayingSlot == EPuzzleSlot::None || (bLesson && (!Data.bInSession || !Data.bPuzzleOpen)))
	{
		return true;
	}
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const FObjectPropertyBase* PuzzleProperty = PC ? FindFProperty<FObjectPropertyBase>(PC->GetClass(), TEXT("HappinessPuzzle")) : nullptr;
	const FObjectPropertyBase* ScreenProperty = PC ? FindFProperty<FObjectPropertyBase>(PC->GetClass(), TEXT("HappinessWidget")) : nullptr;
	if (!PuzzleProperty || !ScreenProperty || !PuzzleProperty->GetObjectPropertyValue_InContainer(PC))
	{
		return true;
	}
	const UUserWidget* Screen = Cast<UUserWidget>(ScreenProperty->GetObjectPropertyValue_InContainer(PC));
	const UWidget* PauseMenu = Screen ? Screen->GetWidgetFromName(TEXT("PauseMenu")) : nullptr;
	if (!Screen || !Screen->IsVisible() || (PauseMenu && PauseMenu->IsVisible()))
	{
		return true;
	}
	UPuzzle* Puzzle = Cast<UPuzzle>(PuzzleProperty->GetObjectPropertyValue_InContainer(PC));
	if (!Puzzle || Puzzle->IsCompleted())
	{
		return true;
	}
	// A long frame (back from the background, a hitch) counts as one normal frame at most.
	const float Seconds = FMath::Clamp(DeltaTime, 0.f, 0.25f);
	if (bLesson)
	{
		GetMutableProgress(Data.SessionLesson).PlaySeconds += Seconds;
	}
	else if (PlayingSlot == EPuzzleSlot::Daily)
	{
		if (UDailySubsystem* Daily = UDailySubsystem::GetInstance()) Daily->AddPlaySeconds(Seconds);
	}
	else if (PlayingSlot == EPuzzleSlot::FreePlay)
	{
		if (UFreePlaySubsystem* FreePlay = UFreePlaySubsystem::GetInstance()) FreePlay->AddPlaySeconds(Seconds);
	}
	return true;
}

void UCampaignSubsystem::Save()
{
	UHappinessSaveGame::SaveCurrentSettings();
}

#undef LOCTEXT_NAMESPACE
