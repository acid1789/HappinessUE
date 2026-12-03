#include "PuzzleCommandlet.h"
#include "HappinessClassic/Puzzle.h"
#include "HappinessClassic/Clue.h"
#include "HappinessClassic/ClueExample.h"
#include "HappinessClassic/Hint.h"
#include "HappinessClassic/CampaignTree.h"
#include "HappinessClassic/CampaignProgress.h"
#include "HappinessClassic/DailyPuzzle.h"
#include "HappinessClassic/PuzzleSlots.h"
#include "HappinessClassic/SaveTransfer.h"
#include "HappinessClassic/PlayerStats.h"
#include "HappinessClassic/MasterPuzzlePool.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/OutputDevice.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	// Counts error-level log lines (e.g. "SetFinalIcon conflict") emitted by the puzzle core
	struct FErrorCounter : public FOutputDevice
	{
		int32 Count = 0;
		FString First;

		virtual void Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			if ((Verbosity & ELogVerbosity::VerbosityMask) <= ELogVerbosity::Error)
			{
				if (Count++ == 0)
					First = V;
			}
		}
	};

	struct FSolveResult
	{
		bool bSolved = false;
		int32 Steps = 0;
		FString Failure;
	};

	FString CellString(const FPuzzleCell& Cell)
	{
		if (Cell.m_iFinalIcon >= 0)
			return FString::FromInt(Cell.m_iFinalIcon);

		FString S = TEXT("{");
		for (int i = 0; i < Cell.m_bValues.Num(); i++)
		{
			if (Cell.m_bValues[i])
				S += FString::FromInt(i);
		}
		return S + TEXT("}");
	}

	FString StateString(UPuzzle& P)
	{
		FString S;
		for (int r = 0; r < P.m_iSize; r++)
		{
			S += FString::Printf(TEXT("  r%d:"), r);
			for (int c = 0; c < P.m_iSize; c++)
				S += TEXT(" ") + CellString(P.m_Rows[r].m_Cells[c]);
			S += TEXT("\n");
		}
		return S;
	}

	FString SolutionString(UPuzzle& P)
	{
		FString S;
		for (int r = 0; r < P.m_iSize; r++)
		{
			S += FString::Printf(TEXT("  r%d:"), r);
			for (int c = 0; c < P.m_iSize; c++)
				S += FString::Printf(TEXT(" %d"), P.SolutionIcon(r, c));
			S += TEXT("\n");
		}
		return S;
	}

	// Returns an empty string if the board agrees with the solution, otherwise a description of the first conflict
	FString CheckConsistent(UPuzzle& P)
	{
		for (int r = 0; r < P.m_iSize; r++)
		{
			for (int c = 0; c < P.m_iSize; c++)
			{
				const FPuzzleCell& Cell = P.m_Rows[r].m_Cells[c];
				int Sol = P.SolutionIcon(r, c);
				if (Cell.m_iFinalIcon >= 0 && Cell.m_iFinalIcon != Sol)
					return FString::Printf(TEXT("r%dc%d final=%d sol=%d"), r, c, Cell.m_iFinalIcon, Sol);
				if (!Cell.m_bValues[Sol])
					return FString::Printf(TEXT("r%dc%d sol=%d eliminated"), r, c, Sol);
			}
		}
		return FString();
	}

	// Repeatedly applies every clue's full analysis until solved or no progress
	FSolveResult AnalyzeSolve(UPuzzle& P)
	{
		FSolveResult Res;
		P.Reset();

		FString Prev = StateString(P);
		while (!P.IsSolved())
		{
			for (UClue* C : P.m_Clues)
				C->Analyze(P);
			Res.Steps++;

			FString Bad = CheckConsistent(P);
			if (!Bad.IsEmpty())
			{
				Res.Failure = TEXT("wrong: ") + Bad;
				return Res;
			}

			FString Cur = StateString(P);
			if (Cur == Prev)
			{
				Res.Failure = TEXT("stuck");
				return Res;
			}
			Prev = MoveTemp(Cur);
		}

		Res.bSolved = true;
		return Res;
	}

	// Solves the way a player relying on hints would: ask for a hint, apply it, repeat
	// -explain: per clue type, hint steps explained / steps that fell back to the plain action; a few examples
	int32 ExplainedByLesson[256] = {}, FallbackByLesson[256] = {};
	FString ExplainExamples;
	int32 NumExplainExamples = 0;

	// -mistakes: partway through each hint solve, a wrong placement and (separately) a correct icon ruled out; the
	// hint must point at the mistake (UPuzzle::FindErrorHint)
	bool bCheckMistakes = false;
	int32 MistakeChecks = 0, MistakesFound = 0, MistakesProved = 0, UnplaceChecks = 0, UnplaceFails = 0;
	// ... and a given broken (its icon ruled out of its cell, or another icon placed there): the hint must say it
	// was given (UHint::bErrorGiven)
	int32 GivenChecks = 0, GivenFound = 0;
	FString GivenExamples;
	FString MistakeFailures, MistakeExamples;
	int32 NumMistakeExamples = 0;

	FString HelpString(const FClueHelp& Help);

	void CheckMistakeHints(UPuzzle& P)
	{
		const TArray<FPuzzleRow> Board = P.m_Rows;
		// The first open cell
		int Row = -1, Col = -1;
		for (int r = 0; r < P.m_iSize && Row < 0; r++)
			for (int c = 0; c < P.m_iSize && Row < 0; c++)
				if (P.m_Rows[r].m_Cells[c].m_iFinalIcon < 0)
				{
					Row = r;
					Col = c;
				}
		if (Row < 0)
			return;
		const int Sol = P.SolutionIcon(Row, Col);
		int Wrong = -1;
		for (int i = 0; i < P.m_iSize && Wrong < 0; i++)
			if (i != Sol && P.m_Rows[Row].m_Cells[Col].m_bValues[i])
				Wrong = i;

		for (int Kind = 0; Kind < 2; Kind++)
		{
			const bool bPlace = Kind == 0;
			if (bPlace && Wrong < 0)
				continue;
			P.m_Rows = Board;
			P.m_bHypothetical = true;
			if (bPlace)
				P.PlayerSetFinalIcon(Row, Col, Wrong, nullptr);	// a player move, so it can be backed out
			else
				P.EliminateIcon(Row, Col, Sol);
			P.m_bHypothetical = false;
			MistakeChecks++;
			const TArray<FPuzzleRow> Mistaken = P.m_Rows;
			UHint* H = P.GenerateHint(P.m_Clues);
			const bool bBoardKept = P.m_Rows.Num() == Mistaken.Num();
			// It must name a real mistake: an icon placed where it doesn't go, or the right icon ruled out
			const bool bReal = H && H->bError && (H->bSetFinalIcon
				? P.SolutionIcon(H->Row, H->Col) == H->Icon && !P.m_Rows[H->Row].m_Cells[H->Col].m_bValues[H->Icon]
				: P.m_Rows[H->Row].m_Cells[H->Col].m_iFinalIcon == H->Icon && P.SolutionIcon(H->Row, H->Col) != H->Icon);
			if (bReal && bBoardKept)
			{
				MistakesFound++;
				MistakesProved += H->bErrorProvedByClue ? 1 : 0;
				if (NumMistakeExamples < 12)
				{
					MistakeExamples += FString::Printf(TEXT("  %s %s r%dc%d icon=%d | %s | %s\n"), bPlace ? TEXT("placed") : TEXT("ruledout"),
						H->bErrorProvedByClue ? TEXT("proved") : TEXT("LATER"), H->Row, H->Col, H->Icon, H->TheClue ? *H->TheClue->ToString() : TEXT("(no clue)"),
						*HelpString(H->GetExplanation()));
					NumMistakeExamples++;
				}
			}
			else if (MistakeFailures.Len() < 4000)
			{
				MistakeFailures += FString::Printf(TEXT("  %s r%dc%d: %s\n"), bPlace ? TEXT("placed") : TEXT("ruledout"), Row, Col,
					!H ? TEXT("no hint") : !H->bError ? TEXT("not a mistake hint") : TEXT("points elsewhere"));
			}
			if (bPlace)
			{
				// Backing the placement out by ruling the icon out of its cell: the icon is possible again in the row's
				// other open cells (or placed in the only one left), gone from this cell, and the row's other placed
				// icons stay as they were
				UnplaceChecks++;
				P.m_Rows = Mistaken;
				P.PlayerEliminateIcon(Row, Col, Wrong, nullptr);
				bool bOk = P.m_Rows[Row].m_Cells[Col].m_iFinalIcon != Wrong && !P.m_Rows[Row].m_Cells[Col].m_bValues[Wrong];
				for (int c = 0; c < P.m_iSize && bOk; c++)
				{
					const FPuzzleCell& Before = Mistaken[Row].m_Cells[c];
					const FPuzzleCell& After = P.m_Rows[Row].m_Cells[c];
					if (c != Col)
						bOk = Before.m_iFinalIcon >= 0 ? After.m_iFinalIcon == Before.m_iFinalIcon
							: After.m_bValues[Wrong] || After.m_iFinalIcon == Wrong;
				}
				if (!bOk)
				{
					UnplaceFails++;
					if (MistakeFailures.Len() < 4000)
						MistakeFailures += FString::Printf(TEXT("  unplace r%dc%d icon=%d: row not restored\n"), Row, Col, Wrong);
				}
			}
		}

		for (const UClue* Given : P.m_GivenClues)
		{
			if (!Given || Given->m_Type != eClueType::Given)
				continue;
			const int GivenRow = Given->m_iRow, GivenCol = Given->m_iCol, GivenIcon = P.SolutionIcon(GivenRow, GivenCol);
			for (int Kind = 0; Kind < 2; Kind++)
			{
				P.m_Rows = Board;
				// Ruling out a placed icon unplaces it first, as the game does (not in a hypothetical move)
				P.m_bHypothetical = Kind != 0;
				if (Kind == 0)
					P.PlayerEliminateIcon(GivenRow, GivenCol, GivenIcon, nullptr);
				else
					P.PlayerSetFinalIcon(GivenRow, GivenCol, (GivenIcon + 1) % P.m_iSize, nullptr);
				P.m_bHypothetical = false;
				GivenChecks++;
				UHint* H = P.GenerateHint(P.m_Clues);
				GivenFound += H && H->bErrorGiven ? 1 : 0;
				if (GivenExamples.Len() < 3000)
				{
					GivenExamples += FString::Printf(TEXT("  given r%dc%d icon=%d %s -> %s r%dc%d icon=%d | %s\n"), GivenRow, GivenCol, GivenIcon,
						Kind == 0 ? TEXT("ruledout") : TEXT("otherplaced"), !H ? TEXT("no hint") : !H->bError ? TEXT("not a mistake hint")
						: H->bErrorGiven ? TEXT("GIVEN") : TEXT("not given"), H ? H->Row : -1, H ? H->Col : -1, H ? H->Icon : -1,
						H ? *HelpString(H->GetExplanation()) : TEXT(""));
				}
			}
			break;
		}
		P.m_Rows = Board;
	}

	FString HelpString(const FClueHelp& Help)
	{
		FString S;
		for (const FClueHelpSegment& Seg : Help.Segments)
		{
			S += (S.IsEmpty() ? TEXT("") : TEXT(" ")) + (Seg.Type == EClueHelpSegementType::Text ? Seg.Text : FString::Printf(TEXT("[r%d:%d]"), Seg.IconRow, Seg.IconColumn));
		}
		return S;
	}

	FSolveResult HintSolve(UPuzzle& P, FString* Trace, int32* HintsByLesson, bool bExplain = false)
	{
		FSolveResult Res;
		P.Reset();

		const int MaxSteps = P.m_iSize * P.m_iSize * P.m_iSize * 2;
		while (!P.IsSolved())
		{
			if (Res.Steps >= MaxSteps)
			{
				Res.Failure = TEXT("step limit");
				return Res;
			}

			if (bCheckMistakes && (Res.Steps == 8 || Res.Steps == 25))
				CheckMistakeHints(P);

			UHint* H = P.GenerateHint(P.m_Clues);
			if (!H)
			{
				// List clues whose Analyze still makes progress, i.e. GetHintAction couldn't express it
				Res.Failure = TEXT("no hint; progress by:");
				const FString Before = StateString(P);
				for (int i = 0; i < P.m_Clues.Num(); i++)
				{
					UClue* C = P.m_Clues[i];
					if (C->m_Type == eClueType::Given)
						continue;
					TArray<FPuzzleRow> Saved = P.m_Rows;
					C->Analyze(P);
					if (StateString(P) != Before)
						Res.Failure += FString::Printf(TEXT(" C%d[%s]"), i, *C->ToString());
					P.m_Rows = Saved;
				}
				return Res;
			}

			int ClueIdx = P.m_Clues.IndexOfByKey(H->TheClue);
			if (H->Row < 0 || H->Row >= P.m_iSize || H->Col < 0 || H->Col >= P.m_iSize || H->Icon < 0 || H->Icon >= P.m_iSize)
			{
				Res.Failure = FString::Printf(TEXT("invalid hint #%d C%d (%s) %s r%dc%d icon=%d"), Res.Steps, ClueIdx,
					H->TheClue ? *H->TheClue->ToString() : TEXT("null"), H->bSetFinalIcon ? TEXT("set") : TEXT("elim"), H->Row, H->Col, H->Icon);
				return Res;
			}

			int Sol = P.SolutionIcon(H->Row, H->Col);
			FString Desc = FString::Printf(TEXT("#%d C%d %s r%dc%d%s%d"), Res.Steps, ClueIdx,
				H->bSetFinalIcon ? TEXT("set") : TEXT("elim"), H->Row, H->Col, H->bSetFinalIcon ? TEXT("=") : TEXT("-"), H->Icon);

			if (bExplain)
			{
				const FClueHelp Explanation = H->GetExplanation();
				const bool bFallback = Explanation.Segments.Num() > 0 && Explanation.Segments[0].Type == EClueHelpSegementType::Text && Explanation.Segments[0].Text == TEXT("So");
				const int32 Lesson = (int32)H->TheClue->GetCampaignLesson();
				(bFallback ? FallbackByLesson : ExplainedByLesson)[Lesson]++;
				const FString Line = FString::Printf(TEXT("  %s | %s\n"), *H->TheClue->ToString(), *HelpString(Explanation));
				if (Trace)
					*Trace += Line;
				else if (NumExplainExamples < 60 && (bFallback || NumExplainExamples < 30))
				{
					ExplainExamples += (bFallback ? TEXT("  FALLBACK") : TEXT("  ")) + Line;
					NumExplainExamples++;
				}
			}

			if (Trace)
				*Trace += TEXT("  ") + Desc + TEXT("\n");

			if (H->ShouldHide(P))
			{
				Res.Failure = TEXT("noop hint ") + Desc;
				return Res;
			}
			if (H->bSetFinalIcon ? (H->Icon != Sol) : (H->Icon == Sol))
			{
				Res.Failure = FString::Printf(TEXT("bad hint %s (sol=%d)"), *Desc, Sol);
				return Res;
			}

			if (H->bSetFinalIcon)
				P.SetFinalIcon(H->Row, H->Col, H->Icon);
			else
				P.EliminateIcon(H->Row, H->Col, H->Icon);
			Res.Steps++;
			HintsByLesson[(int32)H->TheClue->GetCampaignLesson()]++;

			FString Bad = CheckConsistent(P);
			if (!Bad.IsEmpty())
			{
				Res.Failure = FString::Printf(TEXT("wrong after %s: %s"), *Desc, *Bad);
				return Res;
			}
		}

		Res.bSolved = true;
		return Res;
	}

	// -hintaudit: every kind of hint each clue type gives, for Tools/hint_audit.sh's page. A kind is the hint's lesson,
	// its action and its explanation with the clue's icons as [A] [B] [C] (its slots), the hint's own icon as [T] when
	// it isn't one of them, other icons as [X], and numbers as N. Each kind keeps its count and up to three example
	// boards (the board, the solution, the clue, the hint)
	struct FAuditKind
	{
		FString Lesson, Template;
		int32 Order = 0;	// the lesson's place in the lesson order (ECampaignLesson)
		bool bSet = false, bFallback = false;
		int32 Count = 0;
		TArray<FString> Examples;
	};

	FString JsonEscape(const FString& In)
	{
		FString Out;
		for (const TCHAR Ch : In)
		{
			if (Ch == TEXT('"') || Ch == TEXT('\\'))
				Out.AppendChar(TEXT('\\'));
			if (Ch == TEXT('\n'))
			{
				Out += TEXT("\\n");
				continue;
			}
			Out.AppendChar(Ch);
		}
		return Out;
	}

	FString HelpJson(const FClueHelp& Help)
	{
		TArray<FString> Parts;
		for (const FClueHelpSegment& Seg : Help.Segments)
		{
			Parts.Add(Seg.Type == EClueHelpSegementType::Text
				? FString::Printf(TEXT("{\"t\":\"%s\"}"), *JsonEscape(Seg.Text.TrimStartAndEnd()))
				: FString::Printf(TEXT("{\"r\":%d,\"i\":%d}"), Seg.IconRow, Seg.IconColumn));
		}
		return TEXT("[") + FString::Join(Parts, TEXT(",")) + TEXT("]");
	}

	void AuditHints(UPuzzle& P, TMap<FString, FAuditKind>& Kinds, int32& Steps)
	{
		P.Reset();
		const int32 MaxSteps = P.m_iSize * P.m_iSize * P.m_iSize * 2;
		for (int32 Step = 0; Step < MaxSteps && !P.IsSolved(); Step++)
		{
			Steps++;
			for (UClue* C : P.m_Clues)
			{
				if (!C || C->m_Type == eClueType::Given)
					continue;
				// Only a clue that can do something now (as UPuzzle::FindBestHint)
				const TArray<FPuzzleRow> Saved = P.m_Rows;
				const int32 UseCount = C->m_iUseCount;
				P.m_bHypothetical = true;
				C->Analyze(P);
				P.m_bHypothetical = false;
				const bool bProgress = C->m_iUseCount > UseCount;
				P.m_Rows = Saved;
				C->m_iUseCount = UseCount;
				if (!bProgress)
					continue;

				TArray<int> SlotRows, SlotIcons;
				C->GetRows(SlotRows);
				C->GetIcons(&P, SlotIcons);
				// The hint as the Hint button makes it from this clue (UHint::Init as UPuzzle::FindBestHint calls it)
				{
					UHint* H = NewObject<UHint>(&P);
					if (!H->Init(P, *C))
						continue;
					const FClueHelp Why = H->GetExplanation();
					P.m_Rows = Saved;
					FString Template;
					for (const FClueHelpSegment& Seg : Why.Segments)
					{
						if (Seg.Type == EClueHelpSegementType::Text)
						{
							FString Piece;
							for (const TCHAR Ch : Seg.Text.TrimStartAndEnd())
							{
								if (FChar::IsDigit(Ch))
								{
									if (!Piece.EndsWith(TEXT("N")))
										Piece.AppendChar(TEXT('N'));
								}
								else
									Piece.AppendChar(Ch);
							}
							// One kind however many columns it lists ("column N", "column N or N", "columns N and N")
							while (Piece.ReplaceInline(TEXT("N, N"), TEXT("N")) > 0) {}
							Piece.ReplaceInline(TEXT("N or N"), TEXT("N"));
							Piece.ReplaceInline(TEXT("N and N"), TEXT("N"));
							// One kind however far a place is ("two columns right of this one", "three columns ...")
							for (const TCHAR* Count : { TEXT("two columns"), TEXT("three columns"), TEXT("four columns"), TEXT("five columns"), TEXT("six columns"), TEXT("seven columns") })
								Piece.ReplaceInline(Count, TEXT("N columns"));
							// Punctuation joins the icon before it, as the hint window shows it
							const bool bPunctuation = Piece.StartsWith(TEXT(",")) || Piece.StartsWith(TEXT("."));
							Template += (Template.IsEmpty() || bPunctuation ? TEXT("") : TEXT(" ")) + Piece;
							continue;
						}
						FString Role = TEXT("X");
						for (int32 Slot = 0; Slot < SlotRows.Num() && Slot < SlotIcons.Num(); Slot++)
						{
							if (SlotRows[Slot] == Seg.IconRow && SlotIcons[Slot] == Seg.IconColumn)
							{
								Role = FString::Chr(TEXT('A') + Slot);
								break;
							}
						}
						if (Role == TEXT("X") && Seg.IconRow == H->Row && Seg.IconColumn == H->Icon)
							Role = TEXT("T");
						Template += (Template.IsEmpty() ? TEXT("[") : TEXT(" [")) + Role + TEXT("]");
					}
					const FString Lesson = UCampaignTree::GetLessonDisplayName(C->GetCampaignLesson()).ToString();
					const FString TypeName = C->m_Type == eClueType::Vertical ? StaticEnum<eVerticalType>()->GetNameStringByValue((int64)C->m_VerticalType)
						: C->m_Type == eClueType::Horizontal ? StaticEnum<eHorizontalType>()->GetNameStringByValue((int64)C->m_HorizontalType)
						: TEXT("NotHere");
					const FString Key = Lesson + TEXT("|") + (H->bSetFinalIcon ? TEXT("set") : TEXT("elim")) + TEXT("|") + Template;
					FAuditKind& Kind = Kinds.FindOrAdd(Key);
					if (Kind.Count == 0)
					{
						Kind.Lesson = Lesson;
						Kind.Order = (int32)C->GetCampaignLesson();
						Kind.Template = Template;
						Kind.bSet = H->bSetFinalIcon;
						Kind.bFallback = Why.Segments.Num() > 0 && Why.Segments[0].Type == EClueHelpSegementType::Text && Why.Segments[0].Text == TEXT("So");
					}
					Kind.Count++;
					if (Kind.Examples.Num() >= 3)
						continue;
					// The board: each cell's placed icon (-1: none) and the icons still possible there
					TArray<FString> Rows, Solution;
					for (int32 r = 0; r < P.m_iSize; r++)
					{
						TArray<FString> Cells, SolRow;
						for (int32 c = 0; c < P.m_iSize; c++)
						{
							const FPuzzleCell& Cell = P.m_Rows[r].m_Cells[c];
							TArray<FString> Can;
							for (int32 v = 0; v < P.m_iSize; v++)
								if (Cell.m_bValues[v])
									Can.Add(FString::FromInt(v));
							Cells.Add(FString::Printf(TEXT("[%d,[%s]]"), Cell.m_iFinalIcon, *FString::Join(Can, TEXT(","))));
							SolRow.Add(FString::FromInt(P.SolutionIcon(r, c)));
						}
						Rows.Add(TEXT("[") + FString::Join(Cells, TEXT(",")) + TEXT("]"));
						Solution.Add(TEXT("[") + FString::Join(SolRow, TEXT(",")) + TEXT("]"));
					}
					TArray<FString> Slots;
					for (int32 Slot = 0; Slot < SlotRows.Num() && Slot < SlotIcons.Num(); Slot++)
						Slots.Add(FString::Printf(TEXT("[%d,%d]"), SlotRows[Slot], SlotIcons[Slot]));
					Kind.Examples.Add(FString::Printf(TEXT("{\"size\":%d,\"type\":\"%s\",\"clue\":%s,\"slots\":[%s],\"row\":%d,\"col\":%d,\"icon\":%d,")
						TEXT("\"text\":%s,\"board\":[%s],\"solution\":[%s]}"),
						P.m_iSize, *TypeName, *HelpJson(C->ClueHelp), *FString::Join(Slots, TEXT(",")), H->Row, H->Col, H->Icon,
						*HelpJson(Why), *FString::Join(Rows, TEXT(",")), *FString::Join(Solution, TEXT(","))));
				}
			}
			UHint* Next = P.GenerateHint(P.m_Clues);
			if (!Next)
				break;
			if (Next->bSetFinalIcon)
				P.SetFinalIcon(Next->Row, Next->Col, Next->Icon);
			else
				P.EliminateIcon(Next->Row, Next->Col, Next->Icon);
		}
	}
}

UPuzzleCommandlet::UPuzzleCommandlet()
{
	LogToConsole = false;
	ShowErrorCount = false;
}

int32 UPuzzleCommandlet::Main(const FString& Params)
{
	const TCHAR* Cmd = *Params;

	int32 SeedMin = 1, SeedMax = 1, Size = 6, Diff = 1;
	FString SeedRange, Mode = TEXT("batch");
	FString OutPath = FPaths::ProjectSavedDir() / TEXT("PuzzleCLI.txt");

	if (FParse::Value(Cmd, TEXT("seeds="), SeedRange))
	{
		FString A, B;
		if (SeedRange.Split(TEXT("-"), &A, &B))
		{
			SeedMin = FCString::Atoi(*A);
			SeedMax = FCString::Atoi(*B);
		}
		else
		{
			SeedMin = SeedMax = FCString::Atoi(*SeedRange);
		}
	}
	else if (FParse::Value(Cmd, TEXT("seed="), SeedMin))
	{
		SeedMax = SeedMin;
	}
	FParse::Value(Cmd, TEXT("size="), Size);
	FParse::Value(Cmd, TEXT("diff="), Diff);
	FParse::Value(Cmd, TEXT("mode="), Mode);
	FParse::Value(Cmd, TEXT("out="), OutPath);
#if WITH_EDITOR
	if (FParse::Param(Cmd, TEXT("masterpooltest")))
	{
		FString Report;
		const bool Passed = FMasterPuzzlePool::Test(Report);
		FFileHelper::SaveStringToFile(Report, *OutPath);
		return Passed ? 0 : 1;
	}
	if (FParse::Param(Cmd, TEXT("playerstats")))
	{
		FString Report;
		const bool Passed = UPlayerStatsSubsystem::TestStats(Report);
		FFileHelper::SaveStringToFile(Report, *OutPath);
		return Passed ? 0 : 1;
	}
	if (FParse::Param(Cmd, TEXT("savetransfer")))
	{
		FString Report;
		const bool Passed = FSaveTransfer::TestJson(Report);
		FFileHelper::SaveStringToFile(Report, *OutPath);
		return Passed ? 0 : 1;
	}
	if (FParse::Param(Cmd, TEXT("saveresume")))
	{
		FString Report;
		const bool Passed = UPuzzleSlotSubsystem::TestSaveResume(Report);
		FFileHelper::SaveStringToFile(Report, *OutPath);
		return Passed ? 0 : 1;
	}
#endif
	const bool bAll = FParse::Param(Cmd, TEXT("all"));
	const bool bNoAuto = FParse::Param(Cmd, TEXT("noauto"));
	// -checkexamples: every clue's FClueExample (the game rules' boards) must hold in the solution and have a broken arrangement
	const bool bCheckExamples = FParse::Param(Cmd, TEXT("checkexamples"));
	int32 ExamplesChecked = 0;
	TMap<FString, int32> ExampleHoldFails;
	TMap<FString, int32> ExampleNoBroken;
	const bool bShow = Mode == TEXT("show") || Mode == TEXT("trace");
	const bool bTrace = Mode == TEXT("trace");
	// -explain: build every hint's explanation (UHint::GetExplanation) and report how many fell back to the plain action
	const bool bExplain = FParse::Param(Cmd, TEXT("explain"));
	// -tutorial (with -lesson): replay the lesson tutorial's generated steps (UGamePanelWidget::MakeTutorialHint: one
	// deduction straight from a clue, the lesson's clues first) and print each step's explanation and move
	const bool bTutorial = FParse::Param(Cmd, TEXT("tutorial"));
	bCheckMistakes = FParse::Param(Cmd, TEXT("mistakes"));

	// -hintaudit [-auditseeds=N]: every kind of hint by clue type, with example boards, to Saved/HintAudit/hints.json
	// (Tools/hint_audit.sh makes the page). Free puzzles 3x3 to 7x7 at every difficulty, seeds 1-N (20), and each
	// lesson's own puzzles (4x4 and 5x5), so the rarer clue types show up too
	if (FParse::Param(Cmd, TEXT("hintaudit")))
	{
		int32 AuditSeeds = 20;
		FParse::Value(Cmd, TEXT("auditseeds="), AuditSeeds);
		TMap<FString, FAuditKind> Kinds;
		int32 Puzzles = 0, Steps = 0;
		for (int32 AuditSize = 3; AuditSize <= 7; AuditSize++)
		{
			for (int32 AuditDiff = 0; AuditDiff <= 2; AuditDiff++)
			{
				for (int32 Seed = 1; Seed <= AuditSeeds; Seed++)
				{
					TStrongObjectPtr<UPuzzle> Puzzle(NewObject<UPuzzle>(GetTransientPackage()));
					Puzzle->Init(Seed, AuditSize, AuditDiff);
					AuditHints(*Puzzle, Kinds, Steps);
					Puzzles++;
				}
			}
		}
		for (int32 LessonValue = (int32)ECampaignLesson::VerticalTwo; LessonValue <= (int32)ECampaignLesson::NextToEitherOr; LessonValue++)
		{
			for (const int32 AuditSize : { 4, 5 })
			{
				for (int32 Seed = 1; Seed <= AuditSeeds; Seed++)
				{
					TStrongObjectPtr<UPuzzle> Puzzle(NewObject<UPuzzle>(GetTransientPackage()));
					if (!Puzzle->InitCampaign(Seed, AuditSize, 1, (ECampaignLesson)LessonValue))
						continue;
					AuditHints(*Puzzle, Kinds, Steps);
					Puzzles++;
				}
			}
		}
		TArray<FString> KindJson;
		for (const TPair<FString, FAuditKind>& Pair : Kinds)
		{
			const FAuditKind& Kind = Pair.Value;
			KindJson.Add(FString::Printf(TEXT("{\"lesson\":\"%s\",\"order\":%d,\"template\":\"%s\",\"set\":%s,\"fallback\":%s,\"count\":%d,\"examples\":[%s]}"),
				*JsonEscape(Kind.Lesson), Kind.Order, *JsonEscape(Kind.Template), Kind.bSet ? TEXT("true") : TEXT("false"),
				Kind.bFallback ? TEXT("true") : TEXT("false"), Kind.Count, *FString::Join(Kind.Examples, TEXT(","))));
		}
		const FString JsonPath = FPaths::ProjectSavedDir() / TEXT("HintAudit/hints.json");
		FFileHelper::SaveStringToFile(TEXT("{\"kinds\":[") + FString::Join(KindJson, TEXT(",\n")) + TEXT("]}"), *JsonPath,
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("HINTAUDIT puzzles=%d boards=%d kinds=%d -> %s\n"), Puzzles, Steps, Kinds.Num(),
			*FPaths::ConvertRelativePathToFull(JsonPath)), *OutPath);
		return 0;
	}

	// -dailies=YYYYMMDD:N checks the daily puzzles of N dates from that one, one summary line per date
	FString Dailies;
	if (FParse::Value(Cmd, TEXT("dailies="), Dailies))
	{
		FString Start, CountText;
		Dailies.Split(TEXT(":"), &Start, &CountText);
		const int32 First = FCString::Atoi(*Start);
		FDateTime Day(First / 10000, (First / 100) % 100, First % 100);
		const FString TempOut = FPaths::ProjectSavedDir() / TEXT("PuzzleCLI_daily.txt");
		FString AllOut;
		for (int32 i = 0; i < FMath::Max(1, FCString::Atoi(*CountText)); i++, Day += FTimespan::FromDays(1))
		{
			const int32 Date = Day.GetYear() * 10000 + Day.GetMonth() * 100 + Day.GetDay();
			FString SubParams = Params.Replace(*(TEXT("-dailies=") + Dailies), *FString::Printf(TEXT("-daily=%d"), Date));
			SubParams = SubParams.Replace(*(TEXT("-out=") + OutPath), TEXT("")) + TEXT(" -out=") + TempOut;
			Main(SubParams);

			FString Result, Daily, Summary;
			FFileHelper::LoadFileToString(Result, *TempOut);
			TArray<FString> Lines;
			Result.ParseIntoArrayLines(Lines);
			for (const FString& Line : Lines)
			{
				if (Line.StartsWith(TEXT("DAILY")))
					Daily = Line.Replace(TEXT("DAILY "), TEXT(""));
				else if (Line.StartsWith(TEXT("SUMMARY")))
					Summary = Line.Replace(TEXT("SUMMARY "), TEXT(""));
			}
			AllOut += FString::Printf(TEXT("%s | %s\n"), *Daily, *Summary);
		}
		FFileHelper::SaveStringToFile(AllOut, *OutPath);
		return 0;
	}

	// -lesson=Name generates campaign puzzles for that lesson
	FString LessonName;
	int64 LessonValue = INDEX_NONE;
	if (FParse::Value(Cmd, TEXT("lesson="), LessonName) && LessonName == TEXT("all"))
	{
		// Run every lesson in this one process (engine startup dominates), one summary line per lesson
		const UEnum* LessonEnum = StaticEnum<ECampaignLesson>();
		const FString TempOut = FPaths::ProjectSavedDir() / TEXT("PuzzleCLI_lesson.txt");
		FString AllOut;
		for (int32 i = 0; i < LessonEnum->NumEnums() - 1; i++)
		{
			const ECampaignLesson ThisLesson = (ECampaignLesson)LessonEnum->GetValueByIndex(i);
			if (ThisLesson == ECampaignLesson::Given)
				continue;	// Not a playable lesson

			const FString Name = LessonEnum->GetNameStringByIndex(i);
			if (!UPuzzle::IsLessonAvailable(ThisLesson, Size))
			{
				AllOut += FString::Printf(TEXT("%-15s not available at size %d\n"), *Name, Size);
				continue;
			}
			FString SubParams = Params.Replace(TEXT("-lesson=all"), *(TEXT("-lesson=") + Name));
			SubParams = SubParams.Replace(*(TEXT("-out=") + OutPath), TEXT("")) + TEXT(" -out=") + TempOut;
			Main(SubParams);

			FString Result;
			FFileHelper::LoadFileToString(Result, *TempOut);
			FString Summary, Campaign;
			TArray<FString> Lines;
			Result.ParseIntoArrayLines(Lines);
			for (const FString& Line : Lines)
			{
				if (Line.StartsWith(TEXT("SUMMARY")))
					Summary = Line;
				else if (Line.StartsWith(TEXT("CAMPAIGN")))
					Campaign = Line;
			}
			AllOut += FString::Printf(TEXT("%-15s %s | %s\n"), *Name, *Summary.Replace(TEXT("SUMMARY "), TEXT("")), *Campaign.Replace(TEXT("CAMPAIGN "), TEXT("")));
		}
		FFileHelper::SaveStringToFile(AllOut, *OutPath);
		return 0;
	}
	else if (!LessonName.IsEmpty())
	{
		LessonValue = StaticEnum<ECampaignLesson>()->GetValueByNameString(LessonName);
		if (LessonValue == INDEX_NONE)
		{
			FFileHelper::SaveStringToFile(FString::Printf(TEXT("Unknown lesson '%s'\n"), *LessonName), *OutPath);
			return 1;
		}
	}
	const bool bCampaign = LessonValue != INDEX_NONE;

	// -stage=N (with -lesson): generate exactly what the campaign plays for that stage: its size, difficulty and seed mapping
	// -campaignmode: Campaign mode's stages, puzzles and clue types instead of the lessons'
	// -lessonbias=0.75: the chance a generated clue insists on the lesson's type (default per mode)
	float LessonBias = -1.f;
	FParse::Value(Cmd, TEXT("lessonbias="), LessonBias);
	const ECampaignMode TrackMode = FParse::Param(Cmd, TEXT("campaignmode")) ? ECampaignMode::Campaign : ECampaignMode::Lessons;
	int32 Stage = -1;
	if (bCampaign && FParse::Value(Cmd, TEXT("stage="), Stage))
	{
		Size = UCampaignSubsystem::GetStageSizeFor(TrackMode, Stage);
		Diff = UCampaignSubsystem::GetStageDifficultyFor(TrackMode, Stage);
	}
	const ECampaignLesson Lesson = bCampaign ? (ECampaignLesson)LessonValue : ECampaignLesson::Given;
	int32 CampaignFails = 0;

	// Free play clue selection (without -lesson): -only=A,B keeps just those clue types, -exclude=A,B drops them
	int32 ExcludedClues = 0;
	FString OnlyList, ExcludeList;
	const bool bOnly = FParse::Value(Cmd, TEXT("only="), OnlyList, false);
	if (bOnly || FParse::Value(Cmd, TEXT("exclude="), ExcludeList, false))
	{
		TArray<FString> Names;
		(bOnly ? OnlyList : ExcludeList).ParseIntoArray(Names, TEXT(","));
		int32 Listed = 0;
		for (const FString& Name : Names)
		{
			const int64 Value = StaticEnum<ECampaignLesson>()->GetValueByNameString(Name.TrimStartAndEnd());
			if (Value == INDEX_NONE)
			{
				FFileHelper::SaveStringToFile(FString::Printf(TEXT("Unknown clue type '%s'\n"), *Name), *OutPath);
				return 1;
			}
			Listed |= 1 << int32(Value);
		}
		ExcludedClues = bOnly ? ~Listed : Listed;
		ExcludedClues &= ~(1 << int32(ECampaignLesson::Given));
	}

	// -daily=YYYYMMDD: exactly that date's daily puzzle (its size, difficulty, seed and clue types)
	// -dailycolumns=N: as for a player who has unlocked the lessons of the first N tree columns only
	int32 DailyDate = 0;
	FString DailyLine;
	if (FParse::Value(Cmd, TEXT("daily="), DailyDate))
	{
		int32 DailyColumns = UCampaignTree::GetNumColumns();
		FParse::Value(Cmd, TEXT("dailycolumns="), DailyColumns);
		int32 LockedClues = 0;
		for (int32 Column = DailyColumns; Column < UCampaignTree::GetNumColumns(); Column++)
		{
			for (ECampaignLesson Locked : UCampaignTree::GetColumnLessons(Column))
			{
				LockedClues |= 1 << int32(Locked);
			}
		}
		const FDailyPuzzleSpec Daily = UDailySubsystem::GetSpec(DailyDate, LockedClues);
		Size = Daily.Size;
		Diff = Daily.Difficulty;
		SeedMin = SeedMax = Daily.Seed;
		ExcludedClues = Daily.ExcludedClueMask;
		TArray<FString> ClueNames;
		for (ECampaignLesson Clue : Daily.Clues)
		{
			ClueNames.Add(StaticEnum<ECampaignLesson>()->GetNameStringByValue(int64(Clue)));
		}
		DailyLine = FString::Printf(TEXT("DAILY date=%d size=%d diff=%d seed=%d clueTypes=%d (%s)\n"), DailyDate, Size, Diff, Daily.Seed,
			Daily.Clues.Num(), *FString::Join(ClueNames, TEXT(",")));
	}

	if (bCampaign && !UPuzzle::IsLessonAvailable(Lesson, Size))
	{
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("Lesson %s is not available at size %d\n"), *LessonName, Size), *OutPath);
		return 0;
	}

	// The puzzle core logs every generated clue to LogTemp; keep only errors (Shipping builds have no logging)
#if !NO_LOGGING
	LogTemp.SetVerbosity(ELogVerbosity::Error);
#endif

	FErrorCounter Errors;
	GLog->AddOutputDevice(&Errors);

	FString Out = FString::Printf(TEXT("size=%d diff=%d seeds=%d-%d mode=%s%s\n"), Size, Diff, SeedMin, SeedMax, *Mode,
		bNoAuto ? TEXT(" noauto") : TEXT(""));
	Out += DailyLine;

	int32 Total = 0, AnalyzeFails = 0, HintFails = 0, ErrorPuzzles = 0;
	int32 CluesByLesson[256] = {}, HintsByLesson[256] = {}, NotHereClues = 0;
	int32 GivenCounts[16] = {};
	int64 ClueSum = 0, HintStepSum = 0;
	TArray<float> Ratings;
	int64 RatingStepSum = 0;
	int32 RatingFails = 0, HardestClueCounts[256] = {};
	double RatingTime = 0.0;
	double GenTime = 0.0;
	FString MasterPoolOut, MasterPoolJson;
	FParse::Value(Cmd, TEXT("masterpoolout="), MasterPoolOut);
	const double StartTime = FPlatformTime::Seconds();

	for (int32 Seed = SeedMin; Seed <= SeedMax; Seed++)
	{
		Errors.Count = 0;
		Errors.First.Empty();

		TStrongObjectPtr<UPuzzle> Puzzle(NewObject<UPuzzle>(GetTransientPackage()));
		UPuzzle& P = *Puzzle;
		P.bUseClueDirtyTracking = !FParse::Param(Cmd, TEXT("nodirtyclues"));
		P.bUseMasterPuzzlePool = !FParse::Param(Cmd, TEXT("nomasterpool"));

		double T0 = FPlatformTime::Seconds();
		if (bCampaign)
		{
			P.m_LessonClueBiasOverride = LessonBias;
			if (!P.InitCampaign(Stage >= 0 ? UCampaignSubsystem::GetGenerationSeed(TrackMode, Lesson, Stage, Seed, MasterPoolOut.IsEmpty() || P.bUseMasterPuzzlePool) : Seed, Size, Diff, Lesson, TrackMode == ECampaignMode::Campaign,
				Stage >= 0 ? UCampaignSubsystem::GetGenerationCandidates(TrackMode, Stage) : 1))
				CampaignFails++;
		}
		else
		{
			P.m_ExcludedClues = ExcludedClues;
			P.Init(Seed, Size, Diff);
		}
		if (!MasterPoolOut.IsEmpty())
		{
			const FPuzzleRating PoolRating = P.ComputeRating();
			TArray<FString> Solution, Clues;
			for (int32 Icon : P.m_Solution)
				Solution.Add(FString::FromInt(Icon));
			for (const UClue* Clue : P.m_Clues)
				Clues.Add(FString::Printf(TEXT("%llu"), uint64(Clue->GetId())));
			MasterPoolJson += FString::Printf(TEXT("{\"seed\":%d,\"lesson\":%d,\"difficulty\":%d,\"randomSeed\":%d,\"rating\":%.9g,\"steps\":%d,\"pooled\":%s,\"solution\":[%s],\"clues\":[%s]}\n"),
				P.m_iSeed, int32(Lesson), Diff, P.m_Rand.GetCurrentSeed(), PoolRating.Rating, PoolRating.Steps,
				P.bUsedMasterSeedPool ? TEXT("true") : TEXT("false"), *FString::Join(Solution, TEXT(",")), *FString::Join(Clues, TEXT(",")));
		}
		// A lesson tutorial's own puzzle (its seed and size, no stage): set up as the game sets it up
		if (bCampaign && Stage < 0 && Seed == UCampaignSubsystem::GetLessonTutorialSeed(Lesson)
			&& Size == UCampaignSubsystem::GetLessonTutorialSize(Lesson))
		{
			UCampaignSubsystem::ApplyLessonTutorialSetup(P, Lesson);
		}
		double GenMs = (FPlatformTime::Seconds() - T0) * 1000.0;
		GenTime += GenMs;
		const int32 GenErrors = Errors.Count;

		if (bTutorial && bCampaign)
		{
			// The tutorial puzzles' icon names by row and icon (UCampaignSubsystem's TutorialIcons)
			static const TCHAR* const Names[4][4] = { { TEXT("Heart"), TEXT("Triangle"), TEXT("Star"), TEXT("Crescent") },
				{ TEXT("Dragon"), TEXT("Unicorn"), TEXT("Phoenix"), TEXT("Griffin") },
				{ TEXT("Butterfly"), TEXT("Bee"), TEXT("Ladybug"), TEXT("Snail") }, { TEXT("Apple"), TEXT("Orange"), TEXT("Pear"), TEXT("Peach") } };
			const auto Name = [](int32 Row, int32 Icon) { return Row >= 0 && Row < 4 && Icon >= 0 && Icon < 4 ? Names[Row][Icon] : TEXT("?"); };
			const auto Text = [&Name](const FClueHelp& Help)
			{
				FString S;
				for (const FClueHelpSegment& Seg : Help.Segments)
				{
					const FString Piece = Seg.Type == EClueHelpSegementType::Text ? Seg.Text.TrimStartAndEnd()
						: FString::Printf(TEXT("[%s]"), Name(Seg.IconRow, Seg.IconColumn));
					S += (S.IsEmpty() || (Seg.Type == EClueHelpSegementType::Text && FString(TEXT(".,;:!?)")).Contains(Piece.Left(1)))
						? TEXT("") : TEXT(" ")) + Piece;
				}
				return S;
			};
			const TArray<FPuzzleRow> Start = P.m_Rows;
			Out += FString::Printf(TEXT("TUTORIAL lesson=%s seed=%d\n"), *LessonName, Seed);
			// -premoves=e:1:3:0/s:2:2:2 (eliminate / set, row, column, icon; from 0): moves made first, as a tutorial's
			// hand-written steps make them, so the steps listed are the generated ones that follow them
			FString PreMoves;
			if (FParse::Value(Cmd, TEXT("premoves="), PreMoves))
			{
				TArray<FString> Moves;
				PreMoves.ParseIntoArray(Moves, TEXT("/"));
				for (const FString& Move : Moves)
				{
					TArray<FString> Parts;
					Move.ParseIntoArray(Parts, TEXT(":"));
					if (Parts.Num() != 4)
						continue;
					const int32 MoveRow = FCString::Atoi(*Parts[1]), MoveCol = FCString::Atoi(*Parts[2]), MoveIcon = FCString::Atoi(*Parts[3]);
					if (Parts[0] == TEXT("s"))
						P.PlayerSetFinalIcon(MoveRow, MoveCol, MoveIcon, nullptr);
					else
						P.PlayerEliminateIcon(MoveRow, MoveCol, MoveIcon, nullptr);
					Out += FString::Printf(TEXT("  pre %s r%dc%d %s\n"), Parts[0] == TEXT("s") ? TEXT("set") : TEXT("elim"), MoveRow + 1,
						MoveCol + 1, Name(MoveRow, MoveIcon));
				}
			}
			for (int32 Step = 1; Step <= 40 && !P.IsSolved(); Step++)
			{
				UHint* Hint = nullptr;
				for (const bool bLessonClues : { true, false })
				{
					for (UClue* Clue : P.m_Clues)
					{
						if (Hint || !Clue || Clue->m_Type == eClueType::Given || Clue->m_Type == eClueType::NotHere
							|| (Clue->GetCampaignLesson() == (ECampaignLesson)LessonValue) != bLessonClues)
						{
							continue;
						}
						UHint* H = NewObject<UHint>(&P);
						if (H->Init(P, *Clue, false))
						{
							Hint = H;
						}
					}
				}
				if (!Hint)
				{
					Out += TEXT("  (no step)\n");
					break;
				}
				// The clue as the trace numbers it (C<n>: its place in the puzzle's clues)
				Out += FString::Printf(TEXT("  %d %s r%dc%d %s | C%d %s | %s\n"), Step, Hint->bSetFinalIcon ? TEXT("set") : TEXT("elim"),
					Hint->Row + 1, Hint->Col + 1, Name(Hint->Row, Hint->Icon), P.m_Clues.IndexOfByKey(Hint->TheClue),
					*Hint->TheClue->ToString(), *Text(Hint->GetExplanation()));
				if (Hint->bSetFinalIcon)
				{
					P.PlayerSetFinalIcon(Hint->Row, Hint->Col, Hint->Icon, nullptr);
				}
				else
				{
					P.PlayerEliminateIcon(Hint->Row, Hint->Col, Hint->Icon, nullptr);
				}
			}
			P.m_Rows = Start;
		}

		if (bCheckExamples)
		{
			for (UClue* C : P.m_Clues)
			{
				FClueExample Example;
				if (!C || !Example.Build(*C, P))
					continue;
				ExamplesChecked++;
				const FString Type = C->m_Type == eClueType::Vertical ? StaticEnum<eVerticalType>()->GetNameStringByValue((int64)C->m_VerticalType)
					: StaticEnum<eHorizontalType>()->GetNameStringByValue((int64)C->m_HorizontalType);
				if (!Example.Holds(Example.SolutionColumns()))
					ExampleHoldFails.FindOrAdd(Type)++;
				TArray<int32> Broken;
				int32 Moved = 0;
				if (!Example.FindBroken(Broken, Moved))
					ExampleNoBroken.FindOrAdd(Type)++;
			}
		}

		if (bCampaign)
		{
			// No clue may come from a later lesson, and the puzzle must need the lesson's clues
			for (UClue* C : P.m_Clues)
			{
				if (TrackMode == ECampaignMode::Lessons && !UCampaignTree::IsClueLessonAllowed(C->GetCampaignLesson(), Lesson))
					UE_LOG(LogTemp, Error, TEXT("Clue above lesson: %s"), *C->ToString());
			}
			if (!P.RequiresLesson(Lesson))
				UE_LOG(LogTemp, Error, TEXT("Puzzle does not require lesson"));
		}
		else if (ExcludedClues != 0)
		{
			// No excluded clue type may appear
			for (UClue* C : P.m_Clues)
			{
				if (P.IsClueExcluded(C->GetCampaignLesson()))
					UE_LOG(LogTemp, Error, TEXT("Excluded clue type: %s"), *C->ToString());
			}
		}

		FSolveResult A = AnalyzeSolve(P);

		P.AutoSetIcons = !bNoAuto;
		FString Trace;
		FSolveResult H = HintSolve(P, bTrace ? &Trace : nullptr, HintsByLesson, bExplain);
		P.AutoSetIcons = true;

		const double RatingStart = FPlatformTime::Seconds();
		const FPuzzleRating Rating = P.ComputeRating();
		RatingTime += FPlatformTime::Seconds() - RatingStart;
		if (Rating.bSolved)
		{
			Ratings.Add(Rating.Rating);
			RatingStepSum += Rating.Steps;
			HardestClueCounts[(int32)Rating.HardestClue]++;
		}
		else
		{
			RatingFails++;
			UE_LOG(LogTemp, Error, TEXT("Rating solve failed"));
		}

		Total++;
		ClueSum += P.m_Clues.Num();
		int32 MinGivens, MaxGivens;
		UPuzzle::GetGivenRangeForDifficulty(Size, Diff, MinGivens, MaxGivens);
		const int32 NumGivens = P.GetNumGivenClues();
		GivenCounts[FMath::Clamp(NumGivens, 0, 15)]++;
		if (NumGivens < MinGivens || NumGivens > MaxGivens)
			UE_LOG(LogTemp, Error, TEXT("Given count %d, expected %d-%d"), NumGivens, MinGivens, MaxGivens);

		for (UClue* C : P.m_Clues)
		{
			// Saved games store clues by id; every clue must survive the round trip
			UClue* Copy = NewObject<UClue>(GetTransientPackage());
			Copy->SetFromId(C->GetId());
			if (!Copy->IsSameClue(*C))
				UE_LOG(LogTemp, Error, TEXT("Id round trip failed: %s -> %s"), *C->ToString(), *Copy->ToString());

			CluesByLesson[(int32)C->GetCampaignLesson()]++;
			NotHereClues += C->m_Type == eClueType::NotHere ? 1 : 0;
		}
		HintStepSum += H.Steps;
		AnalyzeFails += A.bSolved ? 0 : 1;
		HintFails += H.bSolved ? 0 : 1;
		ErrorPuzzles += Errors.Count > 0 ? 1 : 0;

		const bool bFailed = !A.bSolved || !H.bSolved || Errors.Count > 0;
		if (bShow || bAll || bFailed)
		{
			Out += FString::Printf(TEXT("seed=%d clues=%d(g%d v%d h%d) gen=%.0fms analyze=%s/%d hint=%s/%d rating=%.1f/%d(%s) errs=%d(gen %d)"),
				Seed, P.m_Clues.Num(), P.m_GivenClues.Num(), P.m_VeritcalClues.Num(), P.m_HorizontalClues.Num(), GenMs,
				A.bSolved ? TEXT("OK") : TEXT("FAIL"), A.Steps, H.bSolved ? TEXT("OK") : TEXT("FAIL"), H.Steps,
				Rating.Rating, Rating.Steps, *StaticEnum<ECampaignLesson>()->GetNameStringByValue((int64)Rating.HardestClue), Errors.Count, GenErrors);
			if (!A.bSolved)
				Out += TEXT(" | analyze: ") + A.Failure;
			if (!H.bSolved)
				Out += TEXT(" | hint: ") + H.Failure;
			if (Errors.Count > 0)
				Out += TEXT(" | firstErr: ") + Errors.First;
			Out += TEXT("\n");
		}

		if (bShow)
		{
			Out += TEXT(" solution:\n") + SolutionString(P);
			Out += TEXT(" clues:\n");
			for (int i = 0; i < P.m_Clues.Num(); i++)
			{
				const UClue* C = P.m_Clues[i];
				const FString Column = C->m_Type == eClueType::Vertical ? FString::Printf(TEXT(" [col %d]"), C->m_iCol) : FString();
				Out += FString::Printf(TEXT("  C%d %s%s\n"), i, *C->ToString(), *Column);
			}
			if (!H.bSolved)
				Out += TEXT(" board at hint failure:\n") + StateString(P);
			if (bTrace)
				Out += TEXT(" hints:\n") + Trace;
		}

		Puzzle.Reset();
		if (Total % 200 == 0)
			CollectGarbage(RF_NoFlags);
	}

	GLog->RemoveOutputDevice(&Errors);
	if (!MasterPoolOut.IsEmpty() && !FFileHelper::SaveStringToFile(MasterPoolJson, *MasterPoolOut, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		return 1;

	if (bCheckExamples)
	{
		auto Counts = [](const TMap<FString, int32>& Map)
		{
			FString Text;
			for (const TPair<FString, int32>& Pair : Map)
				Text += FString::Printf(TEXT(" %s=%d"), *Pair.Key, Pair.Value);
			return Text.IsEmpty() ? FString(TEXT(" none")) : Text;
		};
		Out += FString::Printf(TEXT("EXAMPLES checked=%d holdFails:%s noBroken:%s\n"), ExamplesChecked, *Counts(ExampleHoldFails), *Counts(ExampleNoBroken));
	}

	Out += FString::Printf(TEXT("SUMMARY n=%d analyzeFail=%d hintFail=%d withErrors=%d avgClues=%.1f avgHintSteps=%.1f avgGen=%.1fms total=%.1fs\n"),
		Total, AnalyzeFails, HintFails, ErrorPuzzles, Total ? (double)ClueSum / Total : 0.0, Total ? (double)HintStepSum / Total : 0.0,
		Total ? GenTime / Total : 0.0, FPlatformTime::Seconds() - StartTime);

	// Difficulty ratings (UPuzzle::ComputeRating): spread, deductions, and how often each clue type was the hardest needed
	Ratings.Sort();
	auto Percentile = [&Ratings](float Fraction)
	{
		return Ratings.Num() ? Ratings[FMath::Clamp(FMath::FloorToInt(Fraction * Ratings.Num()), 0, Ratings.Num() - 1)] : 0.f;
	};
	float RatingSum = 0.f;
	for (float R : Ratings)
	{
		RatingSum += R;
	}
	Out += FString::Printf(TEXT("RATING avg=%.1f min=%.1f p10=%.1f p50=%.1f p90=%.1f max=%.1f avgSteps=%.1f perStep=%.2f avgMs=%.1f fails=%d hardest:"),
		Ratings.Num() ? RatingSum / Ratings.Num() : 0.f, Percentile(0.f), Percentile(0.1f), Percentile(0.5f), Percentile(0.9f), Percentile(1.f),
		Ratings.Num() ? (double)RatingStepSum / Ratings.Num() : 0.0, RatingStepSum ? RatingSum / RatingStepSum : 0.f,
		Total ? RatingTime * 1000.0 / Total : 0.0, RatingFails);
	{
		const UEnum* Lessons = StaticEnum<ECampaignLesson>();
		for (int32 i = 0; i < Lessons->NumEnums() - 1; i++)
		{
			const int32 Value = (int32)Lessons->GetValueByIndex(i);
			if (HardestClueCounts[Value])
				Out += FString::Printf(TEXT(" %s=%d"), *Lessons->GetNameStringByIndex(i), HardestClueCounts[Value]);
		}
	}
	Out += TEXT("\n");

	// Per campaign lesson: clues in the final puzzles / hint steps that used that lesson's clues
	Out += TEXT("LESSONS clues/hints:");
	const UEnum* LessonEnum = StaticEnum<ECampaignLesson>();
	for (int32 i = 0; i < LessonEnum->NumEnums() - 1; i++)
	{
		int32 Value = (int32)LessonEnum->GetValueByIndex(i);
		if (CluesByLesson[Value] || HintsByLesson[Value])
			Out += FString::Printf(TEXT(" %s=%d/%d"), *LessonEnum->GetNameStringByIndex(i), CluesByLesson[Value], HintsByLesson[Value]);
	}
	Out += FString::Printf(TEXT(" (NotHere clues=%d)\n"), NotHereClues);

	// How many puzzles got each number of givens
	if (bCampaign)
	{
		// The lesson's share of the non-given clues and of the hint steps
		int32 AllClues = 0, AllHints = 0;
		for (int32 i = 0; i < 256; i++)
		{
			if (i != (int32)ECampaignLesson::Given)
				AllClues += CluesByLesson[i];
			AllHints += HintsByLesson[i];
		}
		const int32 Own = (int32)Lesson;
		Out += FString::Printf(TEXT("CAMPAIGN lesson=%s failedToRequireLesson=%d lessonClues=%.0f%% lessonHints=%.0f%% lessonCluesPerPuzzle=%.1f\n"),
			*LessonName, CampaignFails, AllClues ? 100.0 * CluesByLesson[Own] / AllClues : 0.0,
			AllHints ? 100.0 * HintsByLesson[Own] / AllHints : 0.0, double(CluesByLesson[Own]) / FMath::Max(1, SeedMax - SeedMin + 1));
	}

	if (bCheckMistakes)
	{
		Out += FString::Printf(TEXT("MISTAKES checks=%d found=%d proved=%d unplace=%d unplaceFails=%d\n"), MistakeChecks, MistakesFound,
			MistakesProved, UnplaceChecks, UnplaceFails);
		Out += MistakeFailures + MistakeExamples;
		Out += FString::Printf(TEXT("GIVEN MISTAKES checks=%d saidGiven=%d\n"), GivenChecks, GivenFound) + GivenExamples;
	}

	if (bExplain)
	{
		// Per clue type: hints explained / hints that fell back to "So [icon] can't be in column N"
		Out += TEXT("EXPLAIN explained/fallback:");
		const UEnum* Lessons = StaticEnum<ECampaignLesson>();
		for (int32 i = 0; i < Lessons->NumEnums() - 1; i++)
		{
			const int32 Value = (int32)Lessons->GetValueByIndex(i);
			if (ExplainedByLesson[Value] || FallbackByLesson[Value])
				Out += FString::Printf(TEXT(" %s=%d/%d"), *Lessons->GetNameStringByIndex(i), ExplainedByLesson[Value], FallbackByLesson[Value]);
		}
		Out += TEXT("\n") + ExplainExamples;
	}

	Out += TEXT("GIVENS count:puzzles");
	for (int32 i = 0; i < 16; i++)
	{
		if (GivenCounts[i])
			Out += FString::Printf(TEXT(" %d:%d"), i, GivenCounts[i]);
	}
	Out += TEXT("\n");

	FFileHelper::SaveStringToFile(Out, *OutPath);
	return 0;
}
