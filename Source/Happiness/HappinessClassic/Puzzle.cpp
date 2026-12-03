#include "Puzzle.h"
#include "Components/PanelSlot.h"
#include "Components/PanelWidget.h"
#include "Kismet/GameplayStatics.h"
#include "UI/PauseMenuWidget.h"
#include "UI/FixReportWidget.h"
#include "CampaignTree.h"
#include "Clue.h"
#include "PuzzleRow.h"
#include "Hint.h"
#include "UObject/StrongObjectPtr.h"
#include "MasterPuzzlePool.h"



void UPuzzle::Init(int Seed, int Size, int Difficulty)
{
	m_iSeed = Seed;
	m_iSize = Size;
	m_iDifficulty = Difficulty;
	m_bCampaign = false;
	bUsedMasterSeedPool = false;
	bStatsSolveRecorded = false;
	m_Rating = -1.f;
	m_HintsUsed = m_LessonHintsUsed = 0;

	m_Rand.Initialize(Seed);

	Generate();
}

bool UPuzzle::InitCampaign(int Seed, int Size, int Difficulty, ECampaignLesson Lesson, bool bAllClueTypes, int Candidates)
{
	if (!IsLessonAvailable(Lesson, Size))
	{
		UE_LOG(LogTemp, Warning, TEXT("InitCampaign: lesson %s is not available on size %d"),
			*StaticEnum<ECampaignLesson>()->GetNameStringByValue((int64)Lesson), Size);
		return false;
	}

	m_iSeed = Seed;
	m_iSize = Size;
	m_iDifficulty = Difficulty;
	m_bCampaign = true;
	bUsedMasterSeedPool = false;
	bStatsSolveRecorded = false;
	m_HintsUsed = m_LessonHintsUsed = 0;
	m_CampaignLesson = Lesson;
	m_bCampaignAllClues = bAllClueTypes;
	m_LessonClueBias = m_LessonClueBiasOverride >= 0.f ? m_LessonClueBiasOverride : (bAllClueTypes ? CampaignClueBias : LessonClueBias);
	m_ExcludedClues = 0;
	m_Rating = -1.f;

	m_Rand.Initialize(Seed);

	int32 SourceSeed = 0;
	if (bUseMasterPuzzlePool && bAllClueTypes && Candidates == FMasterPuzzlePool::Candidates
		&& m_LessonClueBiasOverride < 0.f && m_LessonClueBias == CampaignClueBias
		&& FMasterPuzzlePool::Find(Seed, Size, Difficulty, Lesson, SourceSeed))
	{
		// Keep m_iSeed as the stage's stable lookup seed for saves; regenerate just the selected candidate.
		m_Rand.Initialize(SourceSeed);
		bUsedMasterSeedPool = true;
	}

	// Keep generating from the same random stream until the lesson's clues are needed to solve the puzzle (Candidates
	// times, keeping the one with the longest solve). Retain the winner so its clue reduction isn't repeated.
	TArray<int> BestSolution;
	TArray<FPuzzleRow> BestRows;
	// Later candidates replace m_Clues; strong references keep the winner's clue objects alive until restored.
	TArray<TStrongObjectPtr<UClue>> BestClues;
	FRandomStream BestStream;
	int32 BestSteps = -1;
	int32 Found = 0;
	for (int Attempt = 0; Attempt < 50 && Found < FMath::Max(Candidates, 1); Attempt++)
	{
		Generate();

		if (!RequiresLesson(Lesson))
			continue;
		Found++;
		if (Candidates <= 1)
			return true;

		const FRandomStream After = m_Rand;
		const int32 Steps = ComputeRating().Steps;
		m_Rand = After;
		if (Steps > BestSteps)
		{
			BestSteps = Steps;
			BestStream = After;
			BestSolution = m_Solution;
			BestRows = m_Rows;
			BestClues.Reset(m_Clues.Num());
			for (UClue* C : m_Clues)
			{
				BestClues.Emplace(C);
			}
		}
	}

	if (Found > 0)
	{
		m_Rand = BestStream;
		m_Solution = MoveTemp(BestSolution);
		m_Rows = MoveTemp(BestRows);
		m_Clues.Reset(BestClues.Num());
		for (const TStrongObjectPtr<UClue>& C : BestClues)
		{
			m_Clues.Add(C.Get());
		}
		BuildClueLists();
		Reset();
		m_Rating = -1.f;
		return true;
	}

	UE_LOG(LogTemp, Warning, TEXT("InitCampaign: no puzzle requiring lesson %s (seed %d, size %d)"),
		*StaticEnum<ECampaignLesson>()->GetNameStringByValue((int64)Lesson), Seed, Size);
	return false;
}

bool UPuzzle::IsLessonAvailable(ECampaignLesson Lesson, int Size)
{
	// Only lessons in the campaign tree are playable (Given just ranks givens and NotHere).
	// Edge, Between and Chain are kept out of other 3x3 puzzles but still used by their own lesson.
	return UCampaignTree::GetLessonColumn(Lesson) != INDEX_NONE && Size >= 3;
}

bool UPuzzle::RequiresLesson(ECampaignLesson Lesson)
{
	// Remove the lesson's clues. Clues with a "not" component keep their positive part instead
	// (SpanNotMid -> Gap, ThreeTopNot -> Two, ...), so the puzzle only counts if the "not" itself is needed.
	TArray<UClue*> Without;
	for (UClue* C : m_Clues)
	{
		if (C->GetCampaignLesson() != Lesson)
		{
			Without.Add(C);
			continue;
		}

		TArray<UClue*> Parts;
		C->GetPositiveParts(*this, Parts);
		if (!Parts.Contains(C))
			Without.Append(Parts);
	}

	SortCluesByLesson(Without);
	const bool bSolvableWithout = IsSolvableWith(Without);

	// IsSolvableWith leaves the board part solved
	Reset();

	return !bSolvableWithout;
}

void UPuzzle::Generate()
{
	m_Rows.Empty();
	m_Rows.Reserve(m_iSize);
	for (int i = 0; i < m_iSize; i++)
	{
		m_Rows.Emplace(m_iSize);
	}

	GenerateSolution();
	GenerateClues();
}

void UPuzzle::GetGivenRangeForDifficulty(int Size, int Difficulty, int& Min, int& Max)
{
	switch (Difficulty)
	{
		case 0:		// Easy
			Min = Max = FMath::Max(Size - 2, 0);
			break;
		case 1:		// Normal
			Min = 1;
			Max = FMath::Max(Size - 3, 1);
			break;
		default:	// Hard
			Min = Max = 0;
			break;
	}
}

int UPuzzle::GetNumGivenClues()
{
	int Count = 0;

	for (UClue* C : m_Clues)
	{
		if (C->m_Type == eClueType::Given)
			Count++;
	}

	return Count;
}

void UPuzzle::RandomDistribution(FRandomStream& Rand, TArray<int>& Rands)
{
	for (int i = 0; i < Rands.Num(); i++)
	{
		int RandValue = Rand.RandRange(0, Rands.Num() - 1);

		bool bGoodRandom = true;

		for (int j = 0; j < i; j++)
		{
			if (Rands[j] == RandValue)
			{
				bGoodRandom = false;
				break;
			}
		}

		if (bGoodRandom)
			Rands[i] = RandValue;
		else
			i--;
	}
}

void UPuzzle::GenerateSolution()
{
	m_Solution.SetNum(m_iSize * m_iSize);

	TArray<int> Rands;
	Rands.SetNum(m_iSize);

	for (int i = 0; i < m_iSize; i++)
	{
		RandomDistribution(m_Rand, Rands);

		for (int j = 0; j < m_iSize; j++)
		{
			m_Solution[(i * m_iSize) + j] = Rands[j];
		}
	}
}

void UPuzzle::GenerateClues()
{
	UE_LOG(LogTemp, Log, TEXT("-- Generating Clues --"));
	m_Clues.Empty();

	// Givens are placed up front, a count within GetGivenRangeForDifficulty(); the random clues below never pick Given
	int MinGivens, MaxGivens;
	GetGivenRangeForDifficulty(m_iSize, m_iDifficulty, MinGivens, MaxGivens);
	const int NumGivens = m_Rand.RandRange(MinGivens, MaxGivens);
	for (int i = 0; i < NumGivens; i++)
	{
		UClue* C = NewObject<UClue>(this);
		C->InitGiven(*this, m_Rand);
		m_Clues.Add(C);
		C->Analyze(*this);
	}

	while (!IsSolved())
	{
		UClue* C = NewObject<UClue>(this);
		UE_LOG(LogTemp, Log, TEXT("Initializing Clue"));

		C->Init(*this, m_Rand);

		UE_LOG(LogTemp, Log, TEXT("Validating Clue: %s"), *C->ToString());

		if (ValidateClue(*C))
		{
			// Add to front of array
			m_Clues.Insert(C, 0);
			AnalyzeAllClues();
			UE_LOG(LogTemp, Log, TEXT("UClue Added: %d"), m_Clues.Num());
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("Generated Invalid Clue"));
		}
	}

	Reset();

	UE_LOG(LogTemp, Log, TEXT("UClue Count after initial generation: %d"), m_Clues.Num());

	// Optimize the clues
	OptimizeClues();

	UE_LOG(LogTemp, Log, TEXT("UClue Count after optimization: %d"), m_Clues.Num());

	// Scramble all the clues
	ScrambleClues();

	// Reset the UPuzzle for actual play
	Reset();
}

bool UPuzzle::IsDuplicateClue(UClue& testClue)
{
	for (int i = 0; i < m_Clues.Num(); i++)
	{
		UClue& C = *m_Clues[i];
		if (testClue.m_Type == C.m_Type)
		{
			if (C.m_Type == eClueType::Vertical)
			{
				if (C.m_VerticalType == testClue.m_VerticalType)
				{
					if (C.m_iCol == testClue.m_iCol)
					{
						switch (C.m_VerticalType)
						{
						case eVerticalType::Two:
							if (C.m_iRow == testClue.m_iRow && C.m_iRow2 == testClue.m_iRow2)
								return true;
							break;
						case eVerticalType::Three:
							if (C.m_iRow == testClue.m_iRow && C.m_iRow2 == testClue.m_iRow2 && C.m_iRow3 == testClue.m_iRow3)
								return true;
							break;
						case eVerticalType::TwoNot:
							if (C.m_iRow == testClue.m_iRow && C.m_iRow2 == testClue.m_iRow2 && C.m_iNotCell == testClue.m_iNotCell)
								return true;
							break;
						case eVerticalType::EitherOr:
						case eVerticalType::ThreeTopNot:
						case eVerticalType::ThreeMidNot:
						case eVerticalType::ThreeBotNot:
							if (C.m_iRow == testClue.m_iRow && C.m_iRow2 == testClue.m_iRow2 && C.m_iRow3 == testClue.m_iRow3 && C.m_iNotCell == testClue.m_iNotCell)
								return true;
							break;
						}
					}
				}
			}
			else if (C.m_Type == eClueType::Horizontal)
			{
				if (C.m_HorizontalType == testClue.m_HorizontalType)
				{
					switch (C.m_HorizontalType)
					{
					case eHorizontalType::NextTo:
						// Order doesn't matter for NextTo: A next to B is B next to A
						if (C.m_iRow == testClue.m_iRow2 && C.m_iCol == testClue.m_iCol2 && C.m_iRow2 == testClue.m_iRow && C.m_iCol2 == testClue.m_iCol)
							return true;
						// fall through to the same-order check
					case eHorizontalType::LeftOf:
					case eHorizontalType::NotLeftOf:
						if (C.m_iRow == testClue.m_iRow && C.m_iCol == testClue.m_iCol && C.m_iRow2 == testClue.m_iRow2 && C.m_iCol2 == testClue.m_iCol2)
							return true;
						break;
					case eHorizontalType::NotNextTo:
						if (C.m_iRow == testClue.m_iRow && C.m_iCol == testClue.m_iCol && C.m_iRow2 == testClue.m_iRow2 && C.m_iHorizontal1 == testClue.m_iHorizontal1)
							return true;
						break;
					case eHorizontalType::Span:
						if (C.m_iRow == testClue.m_iRow && C.m_iCol == testClue.m_iCol && C.m_iRow2 == testClue.m_iRow2 && C.m_iCol2 == testClue.m_iCol2 && C.m_iRow3 == testClue.m_iRow3 && C.m_iCol3 == testClue.m_iCol3)
							return true;
						// The outer two can be either way round
						if (C.m_iRow == testClue.m_iRow3 && C.m_iCol == testClue.m_iCol3 && C.m_iRow2 == testClue.m_iRow2 && C.m_iCol2 == testClue.m_iCol2 && C.m_iRow3 == testClue.m_iRow && C.m_iCol3 == testClue.m_iCol)
							return true;
						break;
					case eHorizontalType::SpanNotLeft:
					case eHorizontalType::SpanNotMid:
					case eHorizontalType::SpanNotRight:
						if (C.m_iRow == testClue.m_iRow && C.m_iCol == testClue.m_iCol && C.m_iRow2 == testClue.m_iRow2 && C.m_iCol2 == testClue.m_iCol2 && C.m_iRow3 == testClue.m_iRow3 && C.m_iCol3 == testClue.m_iCol3 && C.m_iHorizontal1 == testClue.m_iHorizontal1)
							return true;
						break;
					case eHorizontalType::Edge:
					case eHorizontalType::NotEdge:
					case eHorizontalType::DirectlyLeftOf:
					case eHorizontalType::Gap:
					case eHorizontalType::Between:
					case eHorizontalType::Chain:
					case eHorizontalType::NextToEitherOr:
					case eHorizontalType::AllApart:
						if (C.IsSameClue(testClue))
							return true;
						break;
					}
				}
			}
			else if (C.m_Type == eClueType::NotHere)
			{
				if (C.IsSameClue(testClue))
					return true;
			}
			else // Given
			{
				if (C.m_iCol == testClue.m_iCol && C.m_iRow == testClue.m_iRow)
					return true;
			}
		}
	}
	return false;
}

bool UPuzzle::ValidateClue(UClue& C)
{
	if (IsDuplicateClue(C))
		return false;

	if (C.m_Type == eClueType::Vertical)
	{
		int iRow1 = -1;
		int iRow2 = -1;
		int iCol = C.m_iCol;
		switch (C.m_VerticalType)
		{
		case eVerticalType::Two:
		case eVerticalType::ThreeBotNot:
			iRow1 = C.m_iRow;
			iRow2 = C.m_iRow2;
			break;
		case eVerticalType::ThreeMidNot:
			iRow1 = C.m_iRow;
			iRow2 = C.m_iRow3;
			break;
		case eVerticalType::ThreeTopNot:
			iRow1 = C.m_iRow2;
			iRow2 = C.m_iRow3;
			break;
		}
		if (iRow1 >= 0)
		{
			for (int i = 0; i < m_Clues.Num(); i++)
			{
				UClue& cTest = *m_Clues[i];
				if (cTest.m_Type == eClueType::Vertical)
				{
					switch (cTest.m_VerticalType)
					{
					case eVerticalType::Two:
					case eVerticalType::ThreeBotNot:
						if (iRow1 == cTest.m_iRow && iRow2 == cTest.m_iRow2)
							return false;
						break;
					case eVerticalType::ThreeMidNot:
						if (iRow1 == cTest.m_iRow && iRow2 == cTest.m_iRow3)
							return false;
						break;
					case eVerticalType::ThreeTopNot:
						if (iRow1 == cTest.m_iRow2 && iRow2 == cTest.m_iRow3)
							return false;
						break;
					}
				}
			}
		}

		// Two Three clues on the same rows look like the same clue (on a 3x3 every Three spans all rows)
		if (C.m_VerticalType == eVerticalType::Three)
		{
			for (const UClue* cTest : m_Clues)
			{
				if (cTest->m_Type == eClueType::Vertical && cTest->m_VerticalType == eVerticalType::Three &&
					cTest->m_iRow == C.m_iRow && cTest->m_iRow2 == C.m_iRow2 && cTest->m_iRow3 == C.m_iRow3)
				{
					return false;
				}
			}
		}

		// In one column, a clue whose "same column" rows sit inside (or contain) another's says nothing new
		// and looks like a piece of it, e.g. a Two inside a Three
		auto PositiveRows = [](const UClue& Clue) -> TArray<int>
		{
			switch (Clue.m_VerticalType)
			{
				case eVerticalType::Two:			return { Clue.m_iRow, Clue.m_iRow2 };
				case eVerticalType::Three:			return { Clue.m_iRow, Clue.m_iRow2, Clue.m_iRow3 };
				case eVerticalType::ThreeTopNot:	return { Clue.m_iRow2, Clue.m_iRow3 };
				case eVerticalType::ThreeMidNot:	return { Clue.m_iRow, Clue.m_iRow3 };
				case eVerticalType::ThreeBotNot:	return { Clue.m_iRow, Clue.m_iRow2 };
				default:							return {};
			}
		};
		auto IsSubset = [](const TArray<int>& Small, const TArray<int>& Large)
		{
			for (int Row : Small)
			{
				if (!Large.Contains(Row))
					return false;
			}
			return true;
		};

		const TArray<int> NewRows = PositiveRows(C);
		if (NewRows.Num() > 0)
		{
			for (const UClue* cTest : m_Clues)
			{
				if (cTest->m_Type != eClueType::Vertical || cTest->m_iCol != C.m_iCol)
					continue;

				const TArray<int> TestRows = PositiveRows(*cTest);
				if (TestRows.Num() > 0 && (IsSubset(NewRows, TestRows) || IsSubset(TestRows, NewRows)))
					return false;
			}
		}
	}
	return true;
}

void UPuzzle::AnalyzeAllClues()
{
	for (UClue* C : m_Clues)
	{
		C->Analyze(*this);
	}
}

void UPuzzle::Reset()
{
	if (m_SolverRevisions)
	{
		for (int i = 0; i < m_iSize * (m_iSize + 1); i++)
			++m_SolverRevisions[i];
	}
	for (FPuzzleRow& Row : m_Rows)
	{
		Row.Reset();
	}

	for (UClue* C : m_Clues)
	{
		C->m_iUseCount = 0;
	}

	ApplyAllGiven();

	bStatsSolveRecorded = false;
	// Restarting the puzzle starts over without hints
	m_HintsUsed = m_LessonHintsUsed = 0;
}

void UPuzzle::ResetBoard()
{
	const int32 HintsUsed = m_HintsUsed, LessonHintsUsed = m_LessonHintsUsed;
	const bool WasStatsRecorded = bStatsSolveRecorded;
	Reset();
	bStatsSolveRecorded = WasStatsRecorded;
	m_HintsUsed = HintsUsed;
	m_LessonHintsUsed = LessonHintsUsed;
}

void UPuzzle::ResetRow(int Row)
{
	for (int i = 0; i < m_iSize; i++)
	{
		m_Rows[Row].m_Cells[i].Reset();
	}

	ApplyAllGiven();
}

bool UPuzzle::IsCompleted()
{
	ReEnforceFinalIcons();

	for (FPuzzleRow& Row : m_Rows)
	{
		if (!Row.IsCompleted())
			return false;
	}

	return true;
}

bool UPuzzle::IsSolved()
{
	if (!IsCompleted())
		return false;

	for (int i = 0; i < m_iSize; i++)
	{
		for (int j = 0; j < m_iSize; j++)
		{
			int Final = m_Rows[i].m_Cells[j].m_iFinalIcon;

			if (Final != m_Solution[(i * m_iSize) + j])
				return false;
		}
	}

	return true;
}

bool UPuzzle::IsCorrect(int Row, int Col)
{
	int Final = m_Rows[Row].m_Cells[Col].m_iFinalIcon;
	return Final >= 0 && Final == m_Solution[(Row * m_iSize) + Col];
}

int UPuzzle::SolutionIcon(int Row, int Col)
{
	return m_Solution[(Row * m_iSize) + Col];
}

void UPuzzle::SetFinalIcon(int Row, int Col, int Icon)
{
	SetFinalIconWithClue(nullptr, Row, Col, Icon);
}

void UPuzzle::SetFinalIconWithClue(UClue* TheClue, int Row, int Col, int Icon)
{
	// Some analyzers reach two or three columns out without checking the edge (SolveSpan on small boards, or on
	// a board with a wrongly placed icon); there's nothing to do off the board
	if (!m_Rows.IsValidIndex(Row) || !m_Rows[Row].m_Cells.IsValidIndex(Col))
	{
		return;
	}

	int Final = m_Rows[Row].m_Cells[Col].m_iFinalIcon;

	// A player move's knock-on placement that can't be made (the cell holds another icon, or this one is ruled out
	// of it): the board is impossible, and the move stops here (RecordPlayerMove tells the player)
	if (m_bRecordingCollateral && !m_bHypothetical)
	{
		if (m_bImpossibleMove)
			return;
		if (m_CollateralStep > 0 && ((Final >= 0 && Final != Icon) || !m_Rows[Row].m_Cells[Col].m_bValues[Icon]))
		{
			m_bImpossibleMove = true;
			return;
		}
	}

	if (Final >= 0 && Final != Icon)
	{
		if (!m_bHypothetical)
		{
			UE_LOG(LogTemp, Error, TEXT("SetFinalIcon conflict"));
			DebugError();
		}
	}

	if (!m_Rows[Row].m_Cells[Col].m_bValues[Icon])
	{
		if (!m_bHypothetical)
		{
			UE_LOG(LogTemp, Error, TEXT("SetFinalIcon already eliminated"));
			DebugError();
		}
	}

	if (Final != Icon)
	{
		if (TheClue)
			TheClue->m_iUseCount += 5;

		m_Rows[Row].m_Cells[Col].m_iFinalIcon = Icon;
		MarkSolverChange(Row, Icon);
		if (m_bRecordingCollateral)
			m_CollateralChanges.Add({ true, Row, Col, Icon, m_CollateralStep });

		// The cell's other icons go with the placement; the icon leaving the rest of the row is the next step
		for (int i = 0; i < m_iSize; i++)
		{
			if (i != Icon)
				EliminateIconWithClue(TheClue, Row, Col, i);
		}

		m_CollateralStep++;
		for (int i = 0; i < m_iSize; i++)
		{
			if (i != Col)
				EliminateIconWithClue(TheClue, Row, i, Icon);
		}
		m_CollateralStep--;
	}
}

void UPuzzle::EliminateIcon(int Row, int Col, int Icon)
{
	EliminateIconWithClue(nullptr, Row, Col, Icon);
}

void UPuzzle::EliminateIconWithClue(UClue* TheClue, int Row, int Col, int Icon)
{
	// Some analyzers reach two or three columns out without checking the edge (SolveSpan on small boards, or on
	// a board with a wrongly placed icon); there's nothing to do off the board
	if (!m_Rows.IsValidIndex(Row) || !m_Rows[Row].m_Cells.IsValidIndex(Col))
	{
		return;
	}

	auto& Cell = m_Rows[Row].m_Cells[Col];

	if (m_bRecordingCollateral && !m_bHypothetical)
	{
		if (m_bImpossibleMove)
			return;
		if (Cell.m_iFinalIcon == Icon)
		{
			// The player ruling out the cell's placed icon (the move itself) clears the placement first. A knock-on
			// elimination of a placed icon makes the board impossible instead: nothing is cleared, and the move stops
			// here (RecordPlayerMove tells the player)
			if (m_CollateralStep > 0)
			{
				m_bImpossibleMove = true;
				return;
			}
			UnplaceIcon(Row, Col);
		}
	}

	if (Cell.m_iFinalIcon == Icon)
	{
		if (!m_bHypothetical)
		{
			UE_LOG(LogTemp, Error, TEXT("EliminateIcon removing final"));
			DebugError();
		}
	}

	if (Cell.m_bValues[Icon])
	{
		if (TheClue)
			TheClue->m_iUseCount++;

		Cell.m_bValues[Icon] = false;
		MarkSolverChange(Row, Icon);
		if (m_bRecordingCollateral)
			m_CollateralChanges.Add({ false, Row, Col, Icon, m_CollateralStep });

		// A player move leaving the cell with no icon, or the icon with no cell in its row: impossible, and nothing
		// more follows from it
		if (m_bRecordingCollateral && !m_bHypothetical && IsImpossibleRow(Row))
		{
			m_bImpossibleMove = true;
			return;
		}

		// Placements this leads to are the next step
		TGuardValue<int> NextStep(m_CollateralStep, m_CollateralStep + 1);
		if (AutoSetIcons)
		{
			if (Cell.m_iFinalIcon < 0)
			{
				int Remaining = Cell.GetRemainingIcon();

				if (Remaining >= 0)
				{
					SetFinalIconWithClue(TheClue, Row, Col, Remaining);
				}
			}

			// Check to see if there is only one remaining in the row
			int iFound = -1;
			for (int i = 0; i < m_iSize; i++)
			{
				if (m_Rows[Row].m_Cells[i].m_bValues[Icon]) {
					if (iFound >= 0)
					{
						// We found a second one, no need to set a final ion here
						iFound = -1;
						break;
					}
					else
					{
						// Haven't found one yet, this is the first one
						iFound = i;
					}
				}
			}
			if (iFound >= 0)
			{
				SetFinalIconWithClue(TheClue, Row, iFound, Icon);
			}
		}
	}
}

void UPuzzle::ReEnforceFinalIcons()
{
	for (int iRow = 0; iRow < m_iSize; iRow++)
	{
		for (int iCol = 0; iCol < m_iSize; iCol++)
		{
			int iFinal = m_Rows[iRow].m_Cells[iCol].m_iFinalIcon;
			if (iFinal >= 0)
			{
				for (int j = 0; j < m_iSize; j++)
				{
					if (j != iCol)
						m_Rows[iRow].m_Cells[j].m_bValues[iFinal] = false;
				}
			}
		}
	}
}

UHint* UPuzzle::GenerateHint(const TArray<UClue*>& VisibleClues)
{
	UClue* BestClue = nullptr;
	UHint* Best = FindBestHint(VisibleClues, BestClue);
	if (Best)
	{
		m_HintsUsed++;
		if (m_bCampaign && BestClue && BestClue->GetCampaignLesson() == m_CampaignLesson)
		{
			m_LessonHintsUsed++;
		}
	}
	return Best;
}

UClue* UPuzzle::GetHintClue(const TArray<UClue*>& VisibleClues)
{
	UClue* BestClue = nullptr;
	FindBestHint(VisibleClues, BestClue);
	return BestClue;
}

UHint* UPuzzle::FindBestHint(const TArray<UClue*>& VisibleClues, UClue*& OutClue)
{
	// Mistakes come first: a hint from a wrong board would only lead further astray
	if (UHint* ErrorHint = FindErrorHint(VisibleClues, OutClue))
		return ErrorHint;

	// Every clue that can do something now, hidden or not, ranked: a placement first, then the clue that works out
	// the most (candidates removed when applied fully), then one on screen, then the easier clue type
	UHint* Best = nullptr;
	UClue* BestClue = nullptr;
	auto Better = [&VisibleClues](const UHint& Hint, const UHint& Than, const UClue& HintClue, const UClue& ThanClue)
	{
		if (Hint.bSetFinalIcon != Than.bSetFinalIcon)
			return Hint.bSetFinalIcon;
		if (Hint.Impact != Than.Impact)
			return Hint.Impact > Than.Impact;
		const bool bShown = VisibleClues.Contains(&HintClue);
		if (bShown != VisibleClues.Contains(&ThanClue))
			return bShown;
		return GetClueRatingWeight(HintClue.GetCampaignLesson()) < GetClueRatingWeight(ThanClue.GetCampaignLesson());
	};

	TArray<UClue*> AllClues = m_VeritcalClues;
	AllClues.Append(m_HorizontalClues);
	for (UClue* Clue : AllClues)
	{
		if (Clue == nullptr)
			continue;

		SetMarker();
		const int iUseCount = Clue->m_iUseCount;
		Clue->Analyze(*this);
		RestoreMarker();
		const bool bProgress = Clue->m_iUseCount > iUseCount;
		Clue->m_iUseCount = iUseCount;
		if (!bProgress)
			continue;

		UHint* Hint = NewObject<UHint>(this);
		if (Hint->Init(*this, *Clue) && (!Best || Better(*Hint, *Best, *Clue, *BestClue)))
		{
			Best = Hint;
			BestClue = Clue;
		}
	}

	OutClue = BestClue;
	return Best;
}

UHint* UPuzzle::FindErrorHint(const TArray<UClue*>& VisibleClues, UClue*& OutClue)
{
	struct FMistake
	{
		int Row;
		int Col;
		int Icon;
		bool bPlaced;	// Icon placed in this cell where it doesn't go; else Icon, which goes here, ruled out of it
	};
	TArray<FMistake> Mistakes;
	for (int Row = 0; Row < m_Rows.Num(); Row++)
	{
		for (int Col = 0; Col < m_Rows[Row].m_Cells.Num(); Col++)
		{
			const FPuzzleCell& Cell = m_Rows[Row].m_Cells[Col];
			const int Solution = SolutionIcon(Row, Col);
			if (Cell.m_iFinalIcon >= 0 && Cell.m_iFinalIcon != Solution)
				Mistakes.Add({ Row, Col, Cell.m_iFinalIcon, true });
			else if (Cell.m_iFinalIcon < 0 && !Cell.m_bValues[Solution])
				Mistakes.Add({ Row, Col, Solution, false });
		}
	}
	if (Mistakes.Num() == 0)
		return nullptr;

	// The reasons come from the board as it would be without any mistakes: what the player got right
	const TArray<FPuzzleRow> Board = m_Rows;
	FixPuzzle();
	const TArray<FPuzzleRow> Corrected = m_Rows;

	// A given broken comes first, as the givens settle it from the start: its cell's icon ruled out or another icon
	// placed there, or a Not Here given's icon placed in its cell
	for (const FMistake& Mistake : Mistakes)
	{
		for (const UClue* Given : m_GivenClues)
		{
			if (!Given || Given->m_iRow != Mistake.Row || Given->m_iCol != Mistake.Col)
				continue;
			const bool bGiven = Given->m_Type == eClueType::Given;
			if (!bGiven && !(Given->m_Type == eClueType::NotHere && Mistake.bPlaced && Mistake.Icon == Given->m_iHorizontal1))
				continue;
			FClueHelp Reason;
			if (bGiven)
			{
				Reason.AddIcon(Mistake.Row, SolutionIcon(Mistake.Row, Mistake.Col));
				Reason.AddText(TEXT("was given in this cell at the start."));
			}
			else
			{
				Reason.AddText(TEXT("The puzzle gave at the start that"));
				Reason.AddIcon(Mistake.Row, Mistake.Icon);
				Reason.AddText(TEXT("isn't in this cell."));
			}
			// Not aimed at a clue: givens have no clue widget to show
			m_Rows = Corrected;
			UHint* Hint = NewObject<UHint>(this);
			Hint->Row = Mistake.Row;
			Hint->Col = Mistake.Col;
			Hint->Icon = Mistake.Icon;
			Hint->MakeError(Mistake.bPlaced, true, &Reason);
			Hint->bErrorGiven = true;
			m_Rows = Board;
			OutClue = nullptr;
			return Hint;
		}
	}

	// The board (after a clue's analysis) shows the mistake for what it is: the placed icon ruled out of the cell, or
	// the ruled out icon placed in it
	auto Shows = [this](const FMistake& Mistake)
	{
		const FPuzzleCell& Cell = m_Rows[Mistake.Row].m_Cells[Mistake.Col];
		return Mistake.bPlaced ? !Cell.m_bValues[Mistake.Icon]
			: Cell.m_iFinalIcon == Mistake.Icon || Cell.GetRemainingIcon() == Mistake.Icon;
	};
	// Applies the clue to the board as it is; true if it worked anything out
	auto Apply = [this](UClue& Clue)
	{
		const int UseCount = Clue.m_iUseCount;
		Clue.Analyze(*this);
		const bool bProgress = Clue.m_iUseCount > UseCount;
		Clue.m_iUseCount = UseCount;
		return bProgress;
	};
	TArray<UClue*> AllClues = m_VeritcalClues;
	AllClues.Append(m_HorizontalClues);
	AllClues.RemoveAll([](const UClue* Clue) { return Clue == nullptr; });
	// The clues on screen first
	AllClues.StableSort([&VisibleClues](const UClue& A, const UClue& B) { return VisibleClues.Contains(&A) && !VisibleClues.Contains(&B); });

	// A clue that shows one of the mistakes straight from that board: a wrong placement before a wrong ruling out,
	// then a clue on screen, then the easier clue type
	int BestMistake = INDEX_NONE;
	UClue* BestClue = nullptr;
	for (int Index = 0; Index < Mistakes.Num(); Index++)
	{
		for (UClue* Clue : AllClues)
		{
			m_Rows = Corrected;
			if (!Apply(*Clue) || !Shows(Mistakes[Index]))
				continue;
			const bool bBetter = BestMistake == INDEX_NONE
				|| (Mistakes[Index].bPlaced && !Mistakes[BestMistake].bPlaced)
				|| (Mistakes[Index].bPlaced == Mistakes[BestMistake].bPlaced
					&& (VisibleClues.Contains(Clue) != VisibleClues.Contains(BestClue) ? VisibleClues.Contains(Clue)
						: GetClueRatingWeight(Clue->GetCampaignLesson()) < GetClueRatingWeight(BestClue->GetCampaignLesson())));
			if (bBetter)
			{
				BestMistake = Index;
				BestClue = Clue;
			}
		}
	}

	// Else a clue that, were the mistake right, leaves something with nowhere to go: an icon with no column in its
	// row, or a cell with no icon
	FClueHelp ContradictionReason;
	bool bByContradiction = false;
	if (!BestClue)
	{
		struct FDeadEnd
		{
			bool bFound = false;
			int Row = 0;
			int Icon = -1;	// an icon with no column left; -1: the cell at Col has no icon left
			int Col = 0;
		};
		auto FindDeadEnd = [this]()
		{
			FDeadEnd Dead;
			for (int Row = 0; Row < m_Rows.Num() && !Dead.bFound; Row++)
			{
				for (int Icon = 0; Icon < m_iSize && !Dead.bFound; Icon++)
				{
					bool bSomewhere = false;
					for (int Col = 0; Col < m_iSize && !bSomewhere; Col++)
						bSomewhere = m_Rows[Row].m_Cells[Col].m_bValues[Icon];
					if (!bSomewhere)
						Dead = { true, Row, Icon, 0 };
				}
				for (int Col = 0; Col < m_iSize && !Dead.bFound; Col++)
				{
					if (!m_Rows[Row].m_Cells[Col].m_bValues.Contains(true))
						Dead = { true, Row, -1, Col };
				}
			}
			return Dead;
		};
		TGuardValue<bool> Hypothetical(m_bHypothetical, true);
		FDeadEnd BestDead;
		for (int Index = 0; Index < Mistakes.Num(); Index++)
		{
			const FMistake& Mistake = Mistakes[Index];
			m_Rows = Corrected;
			// The mistake alone, before any clue
			if (Mistake.bPlaced)
				SetFinalIcon(Mistake.Row, Mistake.Col, Mistake.Icon);
			else
				EliminateIcon(Mistake.Row, Mistake.Col, Mistake.Icon);
			if (FindDeadEnd().bFound)
				continue;
			const TArray<FPuzzleRow> Assumed = m_Rows;
			for (UClue* Clue : AllClues)
			{
				m_Rows = Assumed;
				Apply(*Clue);
				const FDeadEnd Dead = FindDeadEnd();
				if (!Dead.bFound)
					continue;
				const bool bBetter = BestMistake == INDEX_NONE
					|| (Mistake.bPlaced && !Mistakes[BestMistake].bPlaced)
					|| (Mistake.bPlaced == Mistakes[BestMistake].bPlaced
						&& (VisibleClues.Contains(Clue) != VisibleClues.Contains(BestClue) ? VisibleClues.Contains(Clue)
							: GetClueRatingWeight(Clue->GetCampaignLesson()) < GetClueRatingWeight(BestClue->GetCampaignLesson())));
				if (bBetter)
				{
					BestMistake = Index;
					BestClue = Clue;
					BestDead = Dead;
				}
			}
		}
		if (BestClue)
		{
			// "If [X] were in this cell, this clue would leave [Y] nowhere to go." / "... no icon for column 3 of [Y]'s row."
			bByContradiction = true;
			const FMistake& Mistake = Mistakes[BestMistake];
			ContradictionReason.AddText(Mistake.bPlaced ? TEXT("If") : TEXT("Without"));
			ContradictionReason.AddIcon(Mistake.Row, Mistake.Icon);
			ContradictionReason.AddText(Mistake.bPlaced ? TEXT("were in this cell, this clue would leave") : TEXT("in this cell, this clue would leave"));
			if (BestDead.Icon >= 0)
			{
				ContradictionReason.AddIcon(BestDead.Row, BestDead.Icon);
				ContradictionReason.AddText(TEXT("nowhere to go."));
			}
			else
			{
				ContradictionReason.AddText(FString::Printf(TEXT("nothing at all for column %d of that row."), BestDead.Col + 1));
			}
		}
	}

	// No single clue shows any of them yet: the hint points at the first mistake alone, with no clue. A clue found by
	// working the puzzle on from the corrected board would be about a board the player doesn't have, and look unrelated.
	const bool bProvedByClue = BestClue != nullptr;
	if (!BestClue)
	{
		// A wrong placement before a wrong ruling out
		BestMistake = Mistakes.IndexOfByPredicate([](const FMistake& Mistake) { return Mistake.bPlaced; });
		if (BestMistake == INDEX_NONE)
			BestMistake = 0;
	}

	// The hint, made on the corrected board, aimed at the mistake's cell
	m_Rows = Corrected;
	const FMistake& Mistake = Mistakes[BestMistake];
	UHint* Hint = NewObject<UHint>(this);
	if (BestClue)
		Hint->Init(*this, *BestClue);
	Hint->TheClue = BestClue;
	Hint->Row = Mistake.Row;
	Hint->Col = Mistake.Col;
	Hint->Icon = Mistake.Icon;
	Hint->MakeError(Mistake.bPlaced, bProvedByClue, bByContradiction ? &ContradictionReason : nullptr);
	m_Rows = Board;
	OutClue = BestClue;
	return Hint;
}

void UPuzzle::BuildClueLists()
{
	m_GivenClues.Empty();
	m_VeritcalClues.Empty();
	m_HorizontalClues.Empty();
	for (int i = 0; i < m_Clues.Num(); i++)
	{
		UClue* c = m_Clues[i];
		switch (c->m_Type)
		{
			case eClueType::Given:
			case eClueType::NotHere:
				m_GivenClues.Add(c);
				break;
			case eClueType::Vertical:
				m_VeritcalClues.Add(c);
				break;
			case eClueType::Horizontal:
				m_HorizontalClues.Add(c);
				break;
		}
	}
}

void UPuzzle::ScrambleClues()
{
	int NumClues = m_Clues.Num();

	TArray<UClue*> Copy = m_Clues;
	TArray<int> Scramble;
	Scramble.SetNum(NumClues);
	RandomDistribution(m_Rand, Scramble);

	for (int i = 0; i < NumClues; i++)
	{
		m_Clues[i] = Copy[Scramble[i]];
	}

	BuildClueLists();
}

void UPuzzle::AddGiven(int Row, int Col)
{
	UClue* Given = NewObject<UClue>(this);
	Given->m_Type = eClueType::Given;
	Given->m_iRow = Row;
	Given->m_iCol = Col;
	Given->m_iRow2 = Given->m_iRow3 = -1;
	Given->m_iCol2 = Given->m_iCol3 = -1;
	Given->m_iHorizontal1 = Given->m_iNotCell = -1;
	m_Clues.Add(Given);
	BuildClueLists();
	ApplyAllGiven();
	m_Rating = -1.f;
}

void UPuzzle::ApplyAllGiven()
{
	for (int i = 0; i < m_GivenClues.Num(); i++)
	{
		UClue* c = m_GivenClues[i];
		c->Analyze(*this);	
	}
}

void UPuzzle::SortCluesByLesson(TArray<UClue*>& Clues)
{
	// Easiest campaign lesson first; stable so clues of the same type keep their random generation order
	Clues.StableSort([](const UClue& A, const UClue& B) { return A.GetCampaignLesson() < B.GetCampaignLesson(); });
}

bool UPuzzle::IsSolvableWith(const TArray<UClue*>& SortedClues)
{
	struct FClueRevisions
	{
		int Indices[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE };
		uint32 Last[3] = { MAX_uint32, MAX_uint32, MAX_uint32 };
	};
	TArray<uint32, TInlineAllocator<272>> Revisions;
	TArray<FClueRevisions, TInlineAllocator<256>> ClueRevisions;
	if (bUseClueDirtyTracking)
	{
		Revisions.SetNumZeroed(m_iSize * (m_iSize + 1));
		ClueRevisions.SetNum(SortedClues.Num());
		for (int i = 0; i < SortedClues.Num(); i++)
		{
			const UClue* C = SortedClues[i];
			if (C->m_Type != eClueType::Vertical && C->m_Type != eClueType::Horizontal)
				continue;

			int Rows[3] = { C->m_iRow, C->m_iRow2, C->m_iRow3 };
			int Icons[3] = { m_iSize, m_iSize, m_iSize };
			// Constraint analyzers read only their slots' candidates and placements. Legacy analyzers can
			// inspect other placements in these rows, so conservatively invalidate on any row change.
			if (C->IsConstraintClue())
				C->GetSlots(*this, Rows, Icons);
			for (int Slot = 0; Slot < 3; Slot++)
			{
				if (Rows[Slot] >= 0 && Rows[Slot] < m_iSize)
					ClueRevisions[i].Indices[Slot] = Rows[Slot] * (m_iSize + 1) + Icons[Slot];
			}
		}
	}
	TGuardValue<uint32*> TrackRevisions(m_SolverRevisions, bUseClueDirtyTracking ? Revisions.GetData() : nullptr);
	for (FPuzzleRow& Row : m_Rows)
		Row.Reset();

	for (UClue* C : SortedClues)
		C->m_iUseCount = 0;

	// Givens and NotHeres are applied up front, the same as Reset()
	for (UClue* C : SortedClues)
	{
		if (C->m_Type == eClueType::Given || C->m_Type == eClueType::NotHere)
			C->Analyze(*this);
	}

	// Each pass tries the clues easiest first; any deduction bumps a clue's use count, so no change means stuck
	while (!IsSolved())
	{
		int UseBefore = 0;
		for (UClue* C : SortedClues)
			UseBefore += C->m_iUseCount;

		for (int i = 0; i < SortedClues.Num(); i++)
		{
			UClue* C = SortedClues[i];
			if (C->m_Type != eClueType::Vertical && C->m_Type != eClueType::Horizontal)
				continue;
			if (bUseClueDirtyTracking)
			{
				FClueRevisions& Cached = ClueRevisions[i];
				bool bDirty = false;
				for (int Slot = 0; Slot < 3; Slot++)
				{
					const int Index = Cached.Indices[Slot];
					if (Index != INDEX_NONE && Cached.Last[Slot] != Revisions[Index])
						bDirty = true;
				}
				if (!bDirty)
					continue;
				// Capture before Analyze: deductions made by this clue must keep it dirty for the next pass.
				for (int Slot = 0; Slot < 3; Slot++)
				{
					const int Index = Cached.Indices[Slot];
					if (Index != INDEX_NONE)
						Cached.Last[Slot] = Revisions[Index];
				}
			}
			C->Analyze(*this);
		}

		int UseAfter = 0;
		for (UClue* C : SortedClues)
			UseAfter += C->m_iUseCount;

		if (UseAfter == UseBefore)
			return false;
	}

	return true;
}

void UPuzzle::OptimizeClues()
{
	TArray<UClue*> Clues = m_Clues;
	SortCluesByLesson(Clues);

	if (!IsSolvableWith(Clues))
	{
		UE_LOG(LogTemp, Error, TEXT("Unsolvable in the optimize stage?"));
		BuildClueLists();
		DebugError();
		return;
	}

	// Throw away the hardest clues first: drop each non-given clue unless the puzzle can't be solved without it.
	// Easier clue types are tried first when solving, so harder ones are the likeliest to be redundant.
	// In campaign mode the lesson being taught goes last (second pass), so its clues are the ones that stay needed.
	for (int Pass = 0; Pass < 2; Pass++)
	{
		for (int i = Clues.Num() - 1; i >= 0; i--)
		{
			UClue* C = Clues[i];
			if (C->m_Type == eClueType::Given)
				continue;

			const bool bLessonClue = m_bCampaign && C->GetCampaignLesson() == m_CampaignLesson;
			if (bLessonClue != (Pass == 1))
				continue;

			Clues.RemoveAt(i);
			if (!IsSolvableWith(Clues))
				Clues.Insert(C, i);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("UClue Count after optimization: %d"), Clues.Num());

	m_Clues = Clues;
	BuildClueLists();

	// Easy gets some extra clues; normal and hard use exactly the clues needed (they differ only in givens)
	Reset();

	int iUsableClueCount = m_HorizontalClues.Num() + m_VeritcalClues.Num();

	// Skip if the givens alone already solve the board: the clue generators search for an
	// unsolved cell and would never find one
	if (m_iDifficulty == 0 && !IsSolved())
	{
		// Add some clues		
		int iCluesToAdd = FMath::Max((int)(iUsableClueCount * 0.1f), 1);
		int iNewClueCount = m_Clues.Num() + iCluesToAdd;
		while (m_Clues.Num() < iNewClueCount)
		{
			UClue* C = NewObject<UClue>(this);
			C->Init(*this, m_Rand);

			if (ValidateClue(*C))
			{
				m_Clues.Add(C);
			}
		}
	}

	// Rebuild the clues list
	BuildClueLists();

	// Reset the UPuzzle again
	Reset();
}

void UPuzzle::DumpPuzzle()
{
	FString Output;

	for (int i = 0; i < m_iSize; i++)
	{
		for (int j = 0; j < m_iSize; j++)
		{
			Output += TEXT("[");

			for (int k = 0; k < m_iSize; k++)
			{
				if (!m_Rows[i].m_Cells[j].m_bValues[k])
					Output += TEXT(" ");
				else
					Output += FString::FromInt(k);

				if (k < m_iSize - 1)
					Output += TEXT(",");
			}

			if (j < m_iSize - 1)
			{
				Output += TEXT("], ");
			}
			else
			{
				UE_LOG(LogTemp, Log, TEXT("%s]"), *Output);
				Output.Empty();
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT(""));
	UE_LOG(LogTemp, Log, TEXT(""));
}

void UPuzzle::DumpSolution()
{
	FString Output;

	for (int i = 0; i < m_iSize; i++)
	{
		for (int j = 0; j < m_iSize; j++)
		{
			Output += TEXT("[");
			Output += FString::FromInt(m_Solution[(i * m_iSize) + j]);

			if (j < m_iSize - 1)
			{
				Output += TEXT("], ");
			}
			else
			{
				UE_LOG(LogTemp, Log, TEXT("%s]"), *Output);
				Output.Empty();
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT(""));
	UE_LOG(LogTemp, Log, TEXT(""));
}

void UPuzzle::DumpClues()
{
	for (int i = 0; i < m_Clues.Num(); i++)
	{
		UClue* C = m_Clues[i];
		C->Dump(i, *this);
	}
}

void UPuzzle::DebugError()
{
	Reset();
	DumpSolution();
	DumpPuzzle();
	DumpClues();
}

void UPuzzle::SetMarker()
{
	m_MarkerRows.SetNum(m_Rows.Num());
	for (int i = 0; i < m_MarkerRows.Num(); i++)
	{
		m_MarkerRows[i] = FPuzzleRow(m_Rows[i]);
	}
}

void UPuzzle::RestoreMarker()
{
	m_Rows.SetNum(m_MarkerRows.Num());
	for (int i = 0; i < m_Rows.Num(); i++)
	{
		m_Rows[i] = FPuzzleRow(m_MarkerRows[i]);
	}
}

FString UPuzzle::FormatTimeString(float Seconds) const
{
	int Hours = (int)(Seconds / 3600.0f);
	Seconds -= Hours * 3600;

	int Minutes = (int)(Seconds / 60.0f);
	Seconds -= Minutes * 60;

	int Secs = (int)Seconds;

	return FString::Printf(TEXT("%02d:%02d:%02d"), Hours, Minutes, Secs);
}

bool UPuzzle::IsImpossibleRow(int Row) const
{
	if (!m_Rows.IsValidIndex(Row))
		return false;
	const TArray<FPuzzleCell>& Cells = m_Rows[Row].m_Cells;
	for (int Col = 0; Col < Cells.Num(); Col++)
	{
		// An open cell with no icon left
		if (Cells[Col].m_iFinalIcon < 0 && !Cells[Col].m_bValues.Contains(true))
			return true;
	}
	for (int Icon = 0; Icon < m_iSize; Icon++)
	{
		// An icon with no cell left, or placed twice
		int Places = 0, Placed = 0;
		for (const FPuzzleCell& Cell : Cells)
		{
			Placed += Cell.m_iFinalIcon == Icon;
			Places += Cell.m_iFinalIcon == Icon || (Cell.m_iFinalIcon < 0 && Cell.m_bValues.IsValidIndex(Icon) && Cell.m_bValues[Icon]);
		}
		if (Places == 0 || Placed > 1)
			return true;
	}
	return false;
}

void UPuzzle::ShowImpossible(UObject* View)
{
	// The puzzle screen's (WBP_Happiness) PuzzleFailed banner, UPuzzleFailedWidget::ShowImpossible
	const FObjectPropertyBase* Banner = View ? FindFProperty<FObjectPropertyBase>(View->GetClass(), TEXT("PuzzleFailed")) : nullptr;
	UObject* PuzzleFailed = Banner ? Banner->GetObjectPropertyValue_InContainer(View) : nullptr;
	if (UFunction* Show = PuzzleFailed ? PuzzleFailed->FindFunction(TEXT("ShowImpossible")) : nullptr)
		PuzzleFailed->ProcessEvent(Show, nullptr);
}

bool UPuzzle::IsImpossible() const
{
	for (int Row = 0; Row < m_Rows.Num(); Row++)
	{
		if (IsImpossibleRow(Row))
			return true;
	}
	return false;
}

bool UPuzzle::IsBroken()
{
	for (int Row = 0; Row < m_Rows.Num(); Row++)
	{
		for (int Col = 0; Col < m_Rows[Row].m_Cells.Num(); Col++)
		{
			const FPuzzleCell& Cell = m_Rows[Row].m_Cells[Col];
			const int Solution = SolutionIcon(Row, Col);
			if (Cell.m_iFinalIcon >= 0 ? Cell.m_iFinalIcon != Solution : !Cell.m_bValues[Solution])
				return true;
		}
	}
	return false;
}

namespace
{
	/** The puzzle screen's (WBP_Happiness) pause menu */
	UPauseMenuWidget* FixPauseMenu(const UObject* View)
	{
		const FObjectPropertyBase* Property = View ? FindFProperty<FObjectPropertyBase>(View->GetClass(), TEXT("PauseMenu")) : nullptr;
		return Property ? Cast<UPauseMenuWidget>(Property->GetObjectPropertyValue_InContainer(View)) : nullptr;
	}

	/** The puzzle screen's RefreshPuzzle (a function without parameters), which shows the board as it is */
	void FixRefreshView(UObject* View)
	{
		UFunction* Refresh = View ? View->FindFunction(TEXT("RefreshPuzzle")) : nullptr;
		if (Refresh && Refresh->ParmsSize == 0)
			View->ProcessEvent(Refresh, nullptr);
	}
}

void UPuzzle::FixPuzzleWithUndo(UObject* Owner)
{
	if (IsFixing())
		return;
	StopCollateral();
	m_FixUndone = 0;
	m_FixLastRow = INDEX_NONE;
	m_bFixWasBroken = IsBroken();
	UUserWidget* View = Cast<UUserWidget>(Owner);
	if (!View || FixStepDelay <= 0.f)
	{
		while (UndoForFix(Owner))
			m_FixUndone++;
		if (IsBroken())
			FixPuzzle();
		return;
	}

	// Confirmed over the pause menu: the puzzle resumes (WBP_Happiness's UnPause: the clock runs again and the menu
	// goes, bringing back the board). The board takes no taps until the report is closed.
	UPauseMenuWidget* Menu = FixPauseMenu(View);
	UFunction* UnPause = View->FindFunction(TEXT("UnPause"));
	if (Menu && Menu->IsVisible())
	{
		if (UnPause && UnPause->ParmsSize == 0)
			View->ProcessEvent(UnPause, nullptr);
		else
			Menu->SetVisibility(ESlateVisibility::Collapsed);
	}
	m_FixView = View;
	m_FixViewVisibility = View->GetVisibility();
	View->SetVisibility(ESlateVisibility::HitTestInvisible);
	m_NextFixTime = FPlatformTime::Seconds() + FixStepDelay;
	m_FixTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float DeltaTime)
	{
		return TickFix(DeltaTime);
	}));
}

bool UPuzzle::TickFix(float DeltaTime)
{
	if (!m_FixView.IsValid())
	{
		m_FixTicker.Reset();
		return false;
	}
	if (FPlatformTime::Seconds() < m_NextFixTime)
		return true;

	// One move undone, then a wait so it can be seen; once the board is right (after that wait), the end
	if (UndoForFix(m_FixView.Get()))
	{
		m_FixUndone++;
		m_NextFixTime = FPlatformTime::Seconds() + FixStepDelay;
		if (USoundBase* Sound = FixUndoSound.LoadSynchronous())
			UGameplayStatics::PlaySound2D(m_FixView.Get(), Sound);
		FixRefreshView(m_FixView.Get());
		return true;
	}
	m_FixTicker.Reset();
	FinishFix();
	return false;
}

UHint* UPuzzle::FindFixMistake()
{
	// The last move undone is the player's first mistake: the board had none before it. With that move put back on
	// it, its mistakes are the only ones on the board, and the error hint explains one (a wrong placement first).
	if (m_FixUndone == 0 || !m_Rows.IsValidIndex(m_FixLastRow) || IsBroken())
		return nullptr;
	const FPuzzleRow Before = m_Rows[m_FixLastRow];
	m_Rows[m_FixLastRow] = m_FixLastAfter;
	UClue* Clue = nullptr;
	UHint* Mistake = FindErrorHint(TArray<UClue*>(), Clue);
	m_Rows[m_FixLastRow] = Before;
	// The move took a rightly placed icon off its cell (the row before it, Before, had it placed): the report says so
	if (Mistake && Mistake->bSetFinalIcon && Mistake->Row == m_FixLastRow && Before.m_Cells.IsValidIndex(Mistake->Col)
		&& Before.m_Cells[Mistake->Col].m_iFinalIcon == Mistake->Icon)
		Mistake->bErrorWasPlaced = true;
	return Mistake;
}

void UPuzzle::FinishFix()
{
	UUserWidget* View = m_FixView.Get();
	m_FixView.Reset();
	UHint* Mistake = FindFixMistake();
	if (IsBroken())
	{
		FixPuzzle();
		FixRefreshView(View);
	}
	if (!View)
		return;

	FText Message;
	if (m_FixUndone > 0)
		Message = FText::Format(NSLOCTEXT("Puzzle", "FixUndid", "Undid {0} {0}|plural(one=move,other=moves). Puzzle is in a good state again"), m_FixUndone);
	else if (m_bFixWasBroken)
		Message = NSLOCTEXT("Puzzle", "FixFixed", "Fixed the mistakes. Puzzle is in a good state again");
	else
		Message = NSLOCTEXT("Puzzle", "FixNothing", "No mistakes found. Puzzle is in a good state");

	// The board takes taps again once the report is closed
	const ESlateVisibility Visibility = m_FixViewVisibility;
	TWeakObjectPtr<UUserWidget> WeakView = View;
	UFixReportWidget::Open(View, Mistake, Message, [WeakView, Visibility]()
	{
		if (UUserWidget* Screen = WeakView.Get())
			Screen->SetVisibility(Visibility);
	});
}

bool UPuzzle::UndoForFix(UObject* Owner)
{
	// The undo list: an array of the Blueprint struct HappinessAction, whose members are named by the Blueprint
	// (with suffixes): the row (Row) and the row as it was (an FPuzzleRow)
	const FArrayProperty* ActionList = Owner ? FindFProperty<FArrayProperty>(Owner->GetClass(), TEXT("ActionList")) : nullptr;
	const FStructProperty* Action = ActionList ? CastField<FStructProperty>(ActionList->Inner) : nullptr;
	const FIntProperty* RowIndex = nullptr;
	const FStructProperty* RowCopy = nullptr;
	if (Action)
	{
		for (TFieldIterator<FProperty> It(Action->Struct); It; ++It)
		{
			if (const FIntProperty* Int = CastField<FIntProperty>(*It); Int && It->GetAuthoredName() == TEXT("Row"))
				RowIndex = Int;
			else if (const FStructProperty* Struct = CastField<FStructProperty>(*It); Struct && Struct->Struct == FPuzzleRow::StaticStruct())
				RowCopy = Struct;
		}
	}
	if (!RowIndex || !RowCopy || !IsBroken())
		return false;
	FScriptArrayHelper Actions(ActionList, ActionList->ContainerPtrToValuePtr<void>(Owner));
	if (Actions.Num() == 0)
		return false;

	// As Undo does: the clues hidden after the last board move come back first
	while (UndoClueHide(Actions.Num()))
	{
	}
	const int32 Last = Actions.Num() - 1;
	const uint8* Element = Actions.GetRawPtr(Last);
	const int32 Row = RowIndex->GetPropertyValue_InContainer(Element);
	if (m_Rows.IsValidIndex(Row))
	{
		m_FixLastRow = Row;
		m_FixLastAfter = m_Rows[Row];
		m_Rows[Row] = *RowCopy->ContainerPtrToValuePtr<FPuzzleRow>(Element);
	}
	Actions.RemoveValues(Last, 1);
	return true;
}

void UPuzzle::FixPuzzle()
{
	for (int i = 0; i < m_Rows.Num(); i++)
	{
		FPuzzleRow& Row = m_Rows[i];
		for (int j = 0; j < Row.m_Cells.Num(); j++) {
			FPuzzleCell& Cell = Row.m_Cells[j];

			int iFinalIcon = m_Solution[(i * m_iSize) + j];
			if (Cell.m_iFinalIcon >= 0 && Cell.m_iFinalIcon != iFinalIcon) 
			{
				// This one is wrong, undo it
				Cell.m_iFinalIcon = -1;

				// Set all small icons to visible for this cell
				for (int k = 0; k < m_iSize; k++)
				{
					Cell.m_bValues[k] = true;
				}
			}
			else if (Cell.m_iFinalIcon < 0)
			{
				// Restore missing icon
				Cell.m_bValues[iFinalIcon] = true;
			}
		}
	}
}
float UPuzzle::GetClueRatingWeight(ECampaignLesson Clue)
{
	// Roughly the campaign's teaching order, rising steeply: a deduction with one of the late clue types takes
	// several times as long to find as one with a same-column clue
	switch (Clue)
	{
		case ECampaignLesson::Given:			return 0.5f;	// NotHere and givens are applied up front; shouldn't come up
		case ECampaignLesson::VerticalTwo:		return 1.0f;
		case ECampaignLesson::VerticalThree:	return 1.0f;
		case ECampaignLesson::NextTo:			return 1.5f;
		case ECampaignLesson::DirectlyLeftOf:	return 1.5f;
		case ECampaignLesson::TwoNot:			return 1.5f;
		case ECampaignLesson::Span:				return 2.5f;
		case ECampaignLesson::Edge:				return 2.5f;
		case ECampaignLesson::ThreeNot:			return 2.5f;
		case ECampaignLesson::NotNextTo:		return 2.5f;
		case ECampaignLesson::Gap:				return 2.5f;
		case ECampaignLesson::SpanNotSide:		return 3.5f;
		case ECampaignLesson::SpanNotMid:		return 3.5f;
		case ECampaignLesson::LeftOf:			return 3.5f;
		case ECampaignLesson::NotLeftOf:		return 3.5f;
		case ECampaignLesson::Between:			return 5.0f;
		case ECampaignLesson::Chain:			return 5.0f;
		case ECampaignLesson::AllApart:			return 5.0f;
		case ECampaignLesson::EitherOr:			return 5.0f;
		case ECampaignLesson::NextToEitherOr:	return 6.0f;
		default:								return 1.0f;
	}
}

float UPuzzle::GetRating()
{
	if (m_Rating < 0.f)
	{
		m_Rating = ComputeRating().Rating;
	}
	return m_Rating;
}

FPuzzleRating UPuzzle::ComputeRating()
{
	FPuzzleRating Result;

	// Leave everything as it was
	const TArray<FPuzzleRow> SavedRows = m_Rows;
	TArray<int> SavedUseCounts;
	for (UClue* C : m_Clues)
	{
		SavedUseCounts.Add(C->m_iUseCount);
	}
	const int32 SavedHints = m_HintsUsed;
	const int32 SavedLessonHints = m_LessonHintsUsed;

	Reset();

	const int32 MaxSteps = m_iSize * m_iSize * m_iSize * 2;
	while (!IsSolved() && Result.Steps < MaxSteps)
	{
		// The easiest clue that can do something now
		UClue* Best = nullptr;
		float BestWeight = TNumericLimits<float>::Max();
		for (UClue* C : m_Clues)
		{
			if (C->m_Type == eClueType::Given || C->m_Type == eClueType::NotHere)
				continue;

			const float Weight = GetClueRatingWeight(C->GetCampaignLesson());
			if (Weight >= BestWeight)
				continue;

			SetMarker();
			const int UseCount = C->m_iUseCount;
			C->Analyze(*this);
			RestoreMarker();
			if (C->m_iUseCount > UseCount)
			{
				Best = C;
				BestWeight = Weight;
			}
		}

		// One deduction from it, as a hint would give
		UHint* Step = Best ? NewObject<UHint>(GetTransientPackage()) : nullptr;
		if (!Step || !Step->Init(*this, *Best, false))
			break;

		if (Step->bSetFinalIcon)
			SetFinalIcon(Step->Row, Step->Col, Step->Icon);
		else
			EliminateIcon(Step->Row, Step->Col, Step->Icon);

		Result.Steps++;
		Result.Rating += BestWeight;
		if (GetClueRatingWeight(Best->GetCampaignLesson()) > GetClueRatingWeight(Result.HardestClue))
			Result.HardestClue = Best->GetCampaignLesson();
	}

	Result.bSolved = IsSolved();
	if (!Result.bSolved)
		Result.Rating = 0.f;

	m_Rows = SavedRows;
	for (int i = 0; i < m_Clues.Num(); i++)
	{
		m_Clues[i]->m_iUseCount = SavedUseCounts[i];
	}
	m_HintsUsed = SavedHints;
	m_LessonHintsUsed = SavedLessonHints;

	return Result;
}

int32 UPuzzle::GetCampaignScore() const
{
	// 3 for completing it, -1 if any hint was used, and another -1 if any hint was on the lesson's clue
	const bool bHints = m_HintsUsed > 0;
	const bool bLessonHints = m_LessonHintsUsed > 0;
	return 3 - (bHints ? 1 : 0) - (bLessonHints ? 1 : 0);
}

namespace
{
	bool SameRows(const TArray<FPuzzleRow>& A, const TArray<FPuzzleRow>& B)
	{
		if (A.Num() != B.Num())
			return false;
		for (int r = 0; r < A.Num(); r++)
		{
			if (A[r].m_Cells.Num() != B[r].m_Cells.Num())
				return false;
			for (int c = 0; c < A[r].m_Cells.Num(); c++)
			{
				const FPuzzleCell& CA = A[r].m_Cells[c];
				const FPuzzleCell& CB = B[r].m_Cells[c];
				if (CA.m_iFinalIcon != CB.m_iFinalIcon || CA.m_bValues != CB.m_bValues)
					return false;
			}
		}
		return true;
	}
}

void UPuzzle::PlayerSetFinalIcon(int Row, int Col, int Icon, UObject* View)
{
	RecordPlayerMove(View, [&] { SetFinalIcon(Row, Col, Icon); });
}

void UPuzzle::PlayerEliminateIcon(int Row, int Col, int Icon, UObject* View)
{
	RecordPlayerMove(View, [&] { EliminateIcon(Row, Col, Icon); });
}

void UPuzzle::RecordPlayerMove(UObject* View, TFunctionRef<void()> Move)
{
	// A new move shows the last one's remaining steps at once: they're already on the board
	StopCollateral();
	m_CollateralBefore = m_Rows;
	m_CollateralChanges.Reset();
	m_CollateralStep = 0;
	m_bRecordingCollateral = true;
	m_bImpossibleMove = false;
	Move();
	m_bRecordingCollateral = false;
	// What IsCompleted would tidy up next anyway, so it isn't taken for something else changing the board
	ReEnforceFinalIcons();
	m_CollateralAfter = m_Rows;

	// The board can't be solved from here: the screen says so, with Fix and Restart
	if (m_bImpossibleMove || IsImpossible())
		ShowImpossible(View);

	m_LastStep = 0;
	for (const FCollateralChange& Change : m_CollateralChanges)
		m_LastStep = FMath::Max(m_LastStep, Change.Step);
	m_ShownStep = 0;
	if (m_LastStep == 0 || CollateralDelay <= 0.f)
		return;

	m_CollateralView = View;
	m_NextStepTime = FPlatformTime::Seconds() + CollateralDelay;
	m_CollateralTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float DeltaTime)
	{
		return TickCollateral(DeltaTime);
	}));
}

bool UPuzzle::IsShowingCollateral() const
{
	return m_CollateralTicker.IsValid() && m_ShownStep < m_LastStep && SameRows(m_Rows, m_CollateralAfter);
}

void UPuzzle::StopCollateral()
{
	if (m_CollateralTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(m_CollateralTicker);
		m_CollateralTicker.Reset();
	}
	m_ShownStep = m_LastStep;
}

bool UPuzzle::TickCollateral(float DeltaTime)
{
	if (!IsShowingCollateral())
	{
		// Something else changed the board: it shows as it is
		m_CollateralTicker.Reset();
		m_ShownStep = m_LastStep;
		return false;
	}
	if (FPlatformTime::Seconds() < m_NextStepTime)
		return true;

	m_ShownStep++;
	m_NextStepTime = FPlatformTime::Seconds() + CollateralDelay;
	const bool bMore = m_ShownStep < m_LastStep;
	if (!bMore)
		m_CollateralTicker.Reset();
	PlayCollateralSound(m_ShownStep);
	RefreshCollateralView();
	return bMore;
}

void UPuzzle::PlayCollateralSound(int Step)
{
	bool bAny = false;
	bool bSet = false;
	for (const FCollateralChange& Change : m_CollateralChanges)
	{
		if (Change.Step == Step)
		{
			bAny = true;
			bSet |= Change.bSet;
		}
	}
	UObject* View = m_CollateralView.Get();
	USoundBase* Sound = bAny && View ? (bSet ? CollateralSetSound : CollateralEliminateSound).LoadSynchronous() : nullptr;
	if (Sound)
		UGameplayStatics::PlaySound2D(View, Sound);
}

void UPuzzle::RefreshCollateralView()
{
	UObject* View = m_CollateralView.Get();
	UFunction* Refresh = View ? View->FindFunction(TEXT("RefreshPuzzle")) : nullptr;
	if (Refresh && Refresh->ParmsSize == 0)
		View->ProcessEvent(Refresh, nullptr);
}

TArray<FPuzzleRow> UPuzzle::GetShownRows()
{
	if (!IsShowingCollateral())
		return m_Rows;

	TArray<FPuzzleRow> Shown = m_CollateralBefore;
	for (const FCollateralChange& Change : m_CollateralChanges)
	{
		if (Change.Step > m_ShownStep)
			continue;
		FPuzzleCell& Cell = Shown[Change.Row].m_Cells[Change.Col];
		if (Change.bSet)
			Cell.m_iFinalIcon = Change.Icon;
		else
			Cell.m_bValues[Change.Icon] = false;
	}
	return Shown;
}

bool UPuzzle::IsCompletedShown()
{
	return !IsFixing() && !IsShowingCollateral() && IsCompleted();
}

namespace
{
	/** The clue a clue widget (WBP_ClueBase) shows */
	UObject* GetWidgetClue(const UWidget* ClueWidget)
	{
		const FObjectPropertyBase* Property = ClueWidget ? FindFProperty<FObjectPropertyBase>(ClueWidget->GetClass(), TEXT("Clue")) : nullptr;
		return Property ? Property->GetObjectPropertyValue_InContainer(ClueWidget) : nullptr;
	}
}

void UPuzzle::ClearPlacement(int Row, int Col)
{
	if (!m_Rows.IsValidIndex(Row) || !m_Rows[Row].m_Cells.IsValidIndex(Col))
		return;
	const int Placed = m_Rows[Row].m_Cells[Col].m_iFinalIcon;
	if (Placed < 0)
		return;
	// Only the open cells: a placed cell's candidates are just its icon (the analyzers rely on it), and are rebuilt
	// from the row if it's cleared itself
	for (int Other = 0; Other < m_Rows[Row].m_Cells.Num(); Other++)
	{
		if (Other != Col && m_Rows[Row].m_Cells[Other].m_iFinalIcon < 0)
			m_Rows[Row].m_Cells[Other].m_bValues[Placed] = true;
	}
}

bool UPuzzle::IsPlacedElsewhere(int Row, int Col, int Icon) const
{
	if (!m_Rows.IsValidIndex(Row) || Icon < 0)
		return false;
	for (int Other = 0; Other < m_Rows[Row].m_Cells.Num(); Other++)
	{
		if (Other != Col && m_Rows[Row].m_Cells[Other].m_iFinalIcon == Icon)
			return true;
	}
	return false;
}

void UPuzzle::UnplaceIcon(int Row, int Col)
{
	FPuzzleCell& Cell = m_Rows[Row].m_Cells[Col];
	// Every icon not placed elsewhere in the row
	TArray<bool> Candidates;
	Candidates.Init(true, Cell.m_bValues.Num());
	for (int Icon = 0; Icon < Candidates.Num(); Icon++)
		Candidates[Icon] = !IsPlacedElsewhere(Row, Col, Icon);
	ClearPlacement(Row, Col);
	Cell.m_iFinalIcon = -1;
	Cell.m_bValues = Candidates;
}

namespace
{
	UWidget* FindClueWidget(const UPanelWidget* List, const UObject* Clue)
	{
		const TArray<UWidget*> Children = List->GetAllChildren();
		UWidget* const* Found = Children.FindByPredicate([Clue](const UWidget* Child) { return GetWidgetClue(Child) == Clue; });
		return Found ? *Found : nullptr;
	}
}

void UPuzzle::GetHiddenClues(const UPanelWidget* HorizontalList, const UPanelWidget* VerticalList, TArray<FSavedClueHide>& Out) const
{
	Out.Reset();
	if (!HorizontalList || !VerticalList)
	{
		return;
	}
	auto Add = [&Out](bool bVertical, int32 ClueIndex, int32 ActionCount)
	{
		// A clue hidden again (after Unhide Clues) is where it was last hidden
		Out.RemoveAll([&](const FSavedClueHide& Saved) { return Saved.bVertical == bVertical && Saved.ClueIndex == ClueIndex; });
		FSavedClueHide& Saved = Out.AddDefaulted_GetRef();
		Saved.bVertical = bVertical;
		Saved.ClueIndex = ClueIndex;
		Saved.ActionCount = ActionCount;
	};
	// The hides that can be undone, in their order
	for (const FClueHide& Hide : m_ClueHides)
	{
		const bool bVertical = Hide.Panel == VerticalList;
		UClue* Clue = Cast<UClue>(GetWidgetClue(Hide.Widget));
		const int32 ClueIndex = (bVertical ? m_VeritcalClues : m_HorizontalClues).IndexOfByKey(Clue);
		if ((bVertical || Hide.Panel == HorizontalList) && ClueIndex != INDEX_NONE && !FindClueWidget(Hide.Panel, Clue))
		{
			Add(bVertical, ClueIndex, Hide.ActionCount);
		}
	}
	// Any others
	for (const bool bVertical : { false, true })
	{
		const TArray<UClue*>& Clues = bVertical ? m_VeritcalClues : m_HorizontalClues;
		for (int32 ClueIndex = 0; ClueIndex < Clues.Num(); ClueIndex++)
		{
			const bool bSaved = Out.ContainsByPredicate([&](const FSavedClueHide& Saved) { return Saved.bVertical == bVertical && Saved.ClueIndex == ClueIndex; });
			if (!bSaved && !FindClueWidget(bVertical ? VerticalList : HorizontalList, Clues[ClueIndex]))
			{
				Add(bVertical, ClueIndex, -1);
			}
		}
	}
}

void UPuzzle::RestoreHiddenClues(UPanelWidget* HorizontalList, UPanelWidget* VerticalList, const TArray<FSavedClueHide>& Hidden)
{
	m_ClueHides.Reset();
	if (!HorizontalList || !VerticalList)
	{
		return;
	}
	for (const FSavedClueHide& Saved : Hidden)
	{
		UPanelWidget* List = Saved.bVertical ? VerticalList : HorizontalList;
		const TArray<UClue*>& Clues = Saved.bVertical ? m_VeritcalClues : m_HorizontalClues;
		UWidget* Widget = Clues.IsValidIndex(Saved.ClueIndex) ? FindClueWidget(List, Clues[Saved.ClueIndex]) : nullptr;
		if (!Widget)
		{
			continue;
		}
		// Hidden in the same order, each comes off at the place it had then
		if (Saved.ActionCount >= 0)
		{
			RecordClueHide(Widget, Saved.ActionCount);
		}
		Widget->RemoveFromParent();
	}
}

void UPuzzle::RecordClueHide(UWidget* ClueWidget, int32 ActionCount)
{
	UPanelWidget* Panel = ClueWidget ? ClueWidget->GetParent() : nullptr;
	if (!Panel)
	{
		return;
	}
	FClueHide& Hide = m_ClueHides.AddDefaulted_GetRef();
	Hide.Widget = ClueWidget;
	Hide.Panel = Panel;
	Hide.Slot = ClueWidget->Slot;
	Hide.Index = Panel->GetChildIndex(ClueWidget);
	Hide.ActionCount = ActionCount;
}

bool UPuzzle::UndoClueHide(int32 ActionCount)
{
	while (m_ClueHides.Num() > 0)
	{
		const FClueHide Hide = m_ClueHides.Last();
		if (Hide.ActionCount < ActionCount)
		{
			// A board move came after it: that's undone first
			return false;
		}
		m_ClueHides.Pop();
		if (Hide.ActionCount > ActionCount || !Hide.Widget || !Hide.Panel || Hide.Widget->GetParent())
		{
			// Recorded before a reset emptied the undo list, or already back
			continue;
		}
		// The clue panel was rebuilt since (Unhide Clues, a hint) if it shows this clue again with a new widget
		UObject* Clue = GetWidgetClue(Hide.Widget);
		const bool bShown = Clue && Hide.Panel->GetAllChildren().ContainsByPredicate([Clue](const UWidget* Child)
		{
			return GetWidgetClue(Child) == Clue;
		});
		if (bShown)
		{
			continue;
		}

		// Back in its place: the clues after it come off and go back on after it (AddChild updates what's on
		// screen, InsertChildAt doesn't), each in a slot like its own
		struct FChild
		{
			UWidget* Widget;
			UPanelSlot* Slot;
		};
		TArray<FChild> After;
		for (int32 Index = FMath::Max(Hide.Index, 0); Index < Hide.Panel->GetChildrenCount(); Index++)
		{
			UWidget* Child = Hide.Panel->GetChildAt(Index);
			After.Add({ Child, Child->Slot });
		}
		for (const FChild& Child : After)
		{
			Child.Widget->RemoveFromParent();
		}
		Hide.Panel->AddChild(Hide.Widget, Hide.Slot);
		for (const FChild& Child : After)
		{
			Hide.Panel->AddChild(Child.Widget, Child.Slot);
		}
		return true;
	}
	return false;
}

void UPuzzle::BeginDestroy()
{
	if (m_CollateralTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(m_CollateralTicker);
		m_CollateralTicker.Reset();
	}
	if (m_FixTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(m_FixTicker);
		m_FixTicker.Reset();
	}
	Super::BeginDestroy();
}
