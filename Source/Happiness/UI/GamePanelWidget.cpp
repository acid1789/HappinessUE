#include "GamePanelWidget.h"
#include "GameCellWidget.h"
#include "HappinessClassic/Puzzle.h"
#include "HappinessClassic/CampaignProgress.h"
#include "HappinessClassic/CampaignTree.h"
#include "HappinessClassic/Clue.h"
#include "HappinessClassic/Hint.h"
#include "UI/ButtonPanelWidget.h"
#include "UI/CampaignTreeWidget.h"
#include "UI/ClueWidget.h"
#include "UI/FocusOverlay.h"
#include "UI/GameRulesWidget.h"
#include "UI/HappinessModeWidget.h"
#include "UI/TutorialPopup.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/GridPanel.h"
#include "Components/GridSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

namespace TutorialMessageIcons
{
	// The tutorial puzzle's icons a message can show (<icon id="Triangle"/>), from its fixed sets (Icons/Basic, cooked
	// with the sets: DA_IconSetUnlocks lists them)
	const TCHAR* const Heart = TEXT("/Game/Happiness/IconSets/Icons/Basic/MasterRewardGems/T_Heart.T_Heart");
	const TCHAR* const Triangle = TEXT("/Game/Happiness/IconSets/Icons/Basic/MasterRewardGems/T_Triangle.T_Triangle");
	const TCHAR* const Star = TEXT("/Game/Happiness/IconSets/Icons/Basic/MasterRewardGems/T_Star.T_Star");
	const TCHAR* const Dragon = TEXT("/Game/Happiness/IconSets/Icons/Basic/MythicalCreatures/T_Dragon.T_Dragon");
	const TCHAR* const Phoenix = TEXT("/Game/Happiness/IconSets/Icons/Basic/MythicalCreatures/T_Phoenix.T_Phoenix");
	const TCHAR* const Unicorn = TEXT("/Game/Happiness/IconSets/Icons/Basic/MythicalCreatures/T_Unicorn.T_Unicorn");
	const TCHAR* const Butterfly = TEXT("/Game/Happiness/IconSets/Icons/Basic/GardenVisitors/T_Butterfly.T_Butterfly");
	const TCHAR* const Bee = TEXT("/Game/Happiness/IconSets/Icons/Basic/GardenVisitors/T_Bee.T_Bee");
	const TCHAR* const Ladybug = TEXT("/Game/Happiness/IconSets/Icons/Basic/GardenVisitors/T_Ladybug.T_Ladybug");
	// The 4x4 lesson tutorials' extra icons (a fourth of each set, and a fourth set)
	const TCHAR* const Crescent = TEXT("/Game/Happiness/IconSets/Icons/Basic/MasterRewardGems/T_Crescent.T_Crescent");
	const TCHAR* const Griffin = TEXT("/Game/Happiness/IconSets/Icons/Basic/MythicalCreatures/T_Griffin.T_Griffin");
	const TCHAR* const Snail = TEXT("/Game/Happiness/IconSets/Icons/Basic/GardenVisitors/T_Snail.T_Snail");
	const TCHAR* const Apple = TEXT("/Game/Happiness/IconSets/Icons/Basic/Fruits/Apple.Apple");
	const TCHAR* const Orange = TEXT("/Game/Happiness/IconSets/Icons/Basic/Fruits/Orange.Orange");
	const TCHAR* const Pear = TEXT("/Game/Happiness/IconSets/Icons/Basic/Fruits/Pear.Pear");
	const TCHAR* const Peach = TEXT("/Game/Happiness/IconSets/Icons/Basic/Fruits/Peach.Peach");
	// Each by the name a message gives it (<icon id="Heart"/>)
	const TCHAR* const All[][2] = {
		{ TEXT("Heart"), Heart }, { TEXT("Triangle"), Triangle }, { TEXT("Star"), Star },
		{ TEXT("Dragon"), Dragon }, { TEXT("Phoenix"), Phoenix }, { TEXT("Unicorn"), Unicorn },
		{ TEXT("Butterfly"), Butterfly }, { TEXT("Bee"), Bee }, { TEXT("Ladybug"), Ladybug },
		{ TEXT("Crescent"), Crescent }, { TEXT("Griffin"), Griffin }, { TEXT("Snail"), Snail },
		{ TEXT("Apple"), Apple }, { TEXT("Orange"), Orange }, { TEXT("Pear"), Pear }, { TEXT("Peach"), Peach },
	};
	// The icon named Name (as in a message), or null
	const TCHAR* Find(const TCHAR* Name)
	{
		for (const auto& Icon : All)
		{
			if (Name && FCString::Strcmp(Icon[0], Name) == 0)
			{
				return Icon[1];
			}
		}
		return nullptr;
	}

	// The texture an icon's image (WBP_Icon's TheIcon) shows: its brush's, or its material's Icon parameter
	const UTexture* ShownTexture(const UWidget* Image)
	{
		const UImage* AsImage = Cast<UImage>(Image);
		UObject* Resource = AsImage ? AsImage->GetBrush().GetResourceObject() : nullptr;
		if (const UMaterialInterface* Material = Cast<UMaterialInterface>(Resource))
		{
			UTexture* Texture = nullptr;
			return Material->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Icon")), Texture) ? Texture : nullptr;
		}
		return Cast<UTexture>(Resource);
	}

	// The shown WBP_Icon under Widget (into user widgets' trees and panels' children, made at runtime included) that
	// shows Texture
	UWidget* FindShownIcon(UWidget* Widget, const UTexture* Texture)
	{
		if (!Widget || !Widget->IsVisible())
		{
			return nullptr;
		}
		if (UUserWidget* User = Cast<UUserWidget>(Widget))
		{
			const UWidget* Image = User->GetWidgetFromName(TEXT("TheIcon"));
			if (Image && Image->IsVisible() && ShownTexture(Image) == Texture)
			{
				return User;
			}
			return User->WidgetTree ? FindShownIcon(User->WidgetTree->RootWidget, Texture) : nullptr;
		}
		if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (UWidget* Child : Panel->GetAllChildren())
			{
				if (UWidget* Found = FindShownIcon(Child, Texture))
				{
					return Found;
				}
			}
		}
		return nullptr;
	}
}

bool UGamePanelWidget::PlaySolvedFireworks(UPuzzle* Puzzle)
{
	if (Fireworks == EFireworks::Playing)
	{
		return true;
	}
	if (Fireworks == EFireworks::Finished && FireworksPuzzle == Puzzle)
	{
		// Back from the fireworks: the end screen now (a restart and solve plays them again)
		Fireworks = EFireworks::None;
		return false;
	}
	if (!Puzzle || !Puzzle->IsSolved())
	{
		return false;
	}
	// A tutorial puzzle (the main one or a lesson's): no fireworks and no end screen (true: the end screen waits, and
	// OnFireworksFinished never comes). The board stays completed for the rest of the tutorial, which ends it
	if (UCampaignSubsystem::IsPlayingTutorial(this))
	{
		return true;
	}

	EndFireworks();
	WidgetTree->ForEachWidget([this](UWidget* Widget)
	{
		if (UGameCellWidget* Cell = Cast<UGameCellWidget>(Widget))
		{
			FireworkCells.Add(Cell);
		}
	});
	for (int32 i = FireworkCells.Num() - 1; i > 0; i--)
	{
		FireworkCells.Swap(i, FMath::RandRange(0, i));
	}
	for (const TWeakObjectPtr<UGameCellWidget>& Cell : FireworkCells)
	{
		Cell->PrepareFirework();
	}
	bFireworksPrepared = false;
	Fireworks = EFireworks::Playing;
	FireworksPuzzle = Puzzle;
	FireworksTime = 0.f;
	FireworksInterval = FireworkCells.Num() > 0 ? FireworksDuration / FireworkCells.Num() : 0.f;
	NumFired = 0;
	bBursting = true;
	return true;
}

bool UGamePanelWidget::IsFireworksPuzzleComplete() const
{
	const UPuzzle* Puzzle = FireworksPuzzle.Get();
	if (!Puzzle)
	{
		return false;
	}
	for (const FPuzzleRow& Row : Puzzle->m_Rows)
	{
		if (!Row.IsCompleted())
		{
			return false;
		}
	}
	return true;
}

void UGamePanelWidget::EndFireworks()
{
	for (const TWeakObjectPtr<UGameCellWidget>& Cell : FiredCells)
	{
		if (Cell.IsValid())
		{
			Cell->EndFirework();
		}
	}
	FireworkCells.Reset();
	FiredCells.Reset();
	bBursting = false;
}

void UGamePanelWidget::UpdateFireworks(float DeltaTime)
{
	if (!bFireworksPrepared)
	{
		bFireworksPrepared = true;
		return;
	}

	// The icons go off one after another, evenly spread over FireworksDuration: the first at once, the next
	// FireworksInterval later, and so on
	while (FireworkCells.Num() > 0 && FireworksTime >= NumFired * FireworksInterval)
	{
		NumFired++;
		UGameCellWidget* Cell = FireworkCells.Pop().Get();
		if (Cell && Cell->PlayFirework())
		{
			FiredCells.Add(Cell);
		}
	}

	FireworksTime += DeltaTime;
	if (FireworkCells.Num() == 0 && FireworksTime >= FireworksDuration)
	{
		// All gone off. The icons stay gone until the puzzle changes (NativeTick).
		bBursting = false;
	}
	if (Fireworks == EFireworks::Playing && FireworksTime >= EndScreenDelay)
	{
		Fireworks = EFireworks::Finished;
		OnFireworksFinished.Broadcast();
	}
}

void UGamePanelWidget::UpdateTutorialFocus(UGridPanel* Grid)
{
	// The puzzle screen (this panel's screen, WBP_Happiness) and its canvas, which the focus and popup go in
	UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	UCanvasPanel* ScreenCanvas = Screen ? Cast<UCanvasPanel>(Screen->GetRootWidget()) : nullptr;

	// The main tutorial's steps only (a lesson's tutorial puzzle has none of these)
	const int32 Start = UCampaignSubsystem::IsPlayingMainTutorial(this) ? UCampaignSubsystem::GetTutorialStarts(this) : -1;
	if (Start == TutorialFocusStart && (Start < 0 || TutorialFocus.IsValid()))
	{
		// Once the circle has got where the step takes it: the step's popup
		if (Start >= 0 && Grid && ScreenCanvas)
		{
			TutorialFocusTime += FSlateApplication::Get().GetDeltaTime();
			UpdateTutorialRowBoxes(Grid, FSlateApplication::Get().GetDeltaTime());
			// Mouse, a cells step: its icon clicked into its cell (GetTutorialStepCell; the elimination: the ladybug right
			// clicked out of it, and the game sets the butterfly, its only option left). Input stops, and the popup's Next
			// shows at once (it kept its room)
			const UUserWidget* CellDialog = GetCellDialog();
			const bool bMouseCellsStep = !IsTutorialTouch()
				&& (TutorialStep == 6 || TutorialStep == 11 || TutorialStep == 17 || TutorialStep == 23 || TutorialStep == 27);
			int32 StepRow = 0, StepColumn = 0;
			GetTutorialStepCell(StepRow, StepColumn);
			const bool bStepCellPlaced = GetTutorialCellsStep() >= 0 && IsTutorialCellPlaced(StepRow, StepColumn);
			const bool bCellDialogClosed = !(CellDialog && CellDialog->IsVisible());
			if (bMouseCellsStep && !bTutorialPlacedNext && bStepCellPlaced)
			{
				bTutorialPlacedNext = true;
				if (TutorialFocus.IsValid())
				{
					TutorialFocus->SetInputWindow({});
					TutorialFocus->SetBlocksInput(true);
				}
				if (TutorialPopup.IsValid())
				{
					TutorialPopup->ShowNextNow();
				}
				// Not shown yet: it comes now, with Next (ShowTutorialPopup)
				TutorialFocusTime = FMath::Max(TutorialFocusTime, TutorialFocusSeconds);
			}
			// Touch: the step's icon committed in the cell window (now closed): the star, the triangle, the phoenix, the bee,
			// the ladybug's elimination (the game then sets the cell)
			else if (TutorialStep == 9 && bStepCellPlaced && bCellDialogClosed)
			{
				StartTutorialHorizontalStep();
			}
			else if (TutorialStep == 14 && bStepCellPlaced && bCellDialogClosed)
			{
				StartTutorialOnlyOptionStep();
			}
			else if (TutorialStep == 20 && bStepCellPlaced && bCellDialogClosed)
			{
				StartTutorialHintStep();
			}
			else if (TutorialStep == 26 && bStepCellPlaced && bCellDialogClosed)
			{
				StartTutorialEliminateStep();
			}
			else if (TutorialStep == 30 && bStepCellPlaced && bCellDialogClosed)
			{
				StartTutorialSolvedStep();
			}
			// The hint's confirm window confirmed: the screen has its hint (WBP_Happiness.CurrentHint; Cancel leaves none)
			else if (TutorialStep == 21)
			{
				const FObjectPropertyBase* CurrentHint = FindFProperty<FObjectPropertyBase>(Screen->GetClass(), TEXT("CurrentHint"));
				if (CurrentHint && CurrentHint->GetObjectPropertyValue_InContainer(Screen))
				{
					StartTutorialHintShownStep();
				}
			}
			// Touch, a cells step: the cell window open on its cell (it shows the step's icon) starts the window's steps
			else if (TutorialStep == GetTutorialCellsStep() && IsTutorialTouch())
			{
				if (UWidget* Icon = FindCellDialogIcon(LoadObject<UTexture2D>(nullptr, GetTutorialStepIcon())))
				{
					StartTutorialDialogStep(Icon);
				}
			}
			// The window's icon selected (WBP_CellDialog's SelectedIcon, the icon tapped): on to its Confirm (or Eliminate)
			// button
			else if (GetTutorialCellsStep() >= 0 && TutorialStep == GetTutorialCellsStep() + 1)
			{
				UUserWidget* Dialog = GetCellDialog();
				const FObjectPropertyBase* Selected = Dialog
					? FindFProperty<FObjectPropertyBase>(Dialog->GetClass(), TEXT("SelectedIcon")) : nullptr;
				UWidget* Icon = FindCellDialogIcon(LoadObject<UTexture2D>(nullptr, GetTutorialStepIcon()));
				if (Selected && Icon && Selected->GetObjectPropertyValue_InContainer(Dialog) == Icon)
				{
					StartTutorialConfirmStep(Icon);
				}
			}
			// Confirm pressed (only it takes input now): it places the selected icon and clears SelectedIcon. Eliminate
			// pressed: it hides the icon, and its button says Restore (the window's EliminatedButtonText)
			else if (GetTutorialCellsStep() >= 0 && TutorialStep == GetTutorialCellsStep() + 2)
			{
				UUserWidget* Dialog = GetCellDialog();
				if (IsTutorialEliminateStep())
				{
					const FStrProperty* ButtonText = Dialog
						? FindFProperty<FStrProperty>(Dialog->GetClass(), TEXT("EliminatedButtonText")) : nullptr;
					if (ButtonText && Dialog->IsVisible() && ButtonText->GetPropertyValue_InContainer(Dialog) == TEXT("Restore"))
					{
						StartTutorialCommitStep();
					}
				}
				else
				{
					const FObjectPropertyBase* Selected = Dialog
						? FindFProperty<FObjectPropertyBase>(Dialog->GetClass(), TEXT("SelectedIcon")) : nullptr;
					if (Selected && Dialog->IsVisible() && !Selected->GetObjectPropertyValue_InContainer(Dialog))
					{
						StartTutorialCommitStep();
					}
				}
			}
			if (!TutorialPopup.IsValid() && TutorialStep <= 31 && TutorialFocusTime >= TutorialFocusSeconds)
			{
				const FText Messages[] = {
					NSLOCTEXT("Tutorial", "PuzzleGrid",
						"This is the puzzle grid.\nThe objective of the game is to figure out where each icon belongs in the grid."),
					NSLOCTEXT("Tutorial", "Categories",
						"The puzzle has one category per row. Each icon in a category belongs in one of the columns."),
					NSLOCTEXT("Tutorial", "Columns", "Your goal is to figure out which column each icon belongs in."),
					NSLOCTEXT("Tutorial", "VerticalClues",
						"These are vertical clues.\nThey describe true things about a single column.\nYou can use this "
						"information to determine where icons belong in a single column of the puzzle grid."),
					NSLOCTEXT("Tutorial", "HorizontalClues",
						"These are horizontal clues.\nThey describe true things about multiple columns.\nThey compare columns left to "
						"right, no matter which row each icon is in."),
					// <icon/>: the tutorial's icons (ShowTutorialPopup)
					NSLOCTEXT("Tutorial", "SameColumnClue",
						"This clue says <icon id=\"Star\"/> and <icon id=\"Unicorn\"/> are in the same column."),
					IsTutorialTouch()
						? NSLOCTEXT("Tutorial", "SameColumnCells",
							"Since we know where the <icon id=\"Unicorn\"/> is, the <icon id=\"Star\"/> must be in this column too.\n"
							"Tap the cell with the <icon id=\"Star\"/> above the <icon id=\"Unicorn\"/>.")
						: NSLOCTEXT("Tutorial", "SameColumnCellsMouse",
							"Since we know where the <icon id=\"Unicorn\"/> is, the <icon id=\"Star\"/> must be in this column too.\n"
							"Left Click the <icon id=\"Star\"/> icon to set it in this spot in the grid."),
					NSLOCTEXT("Tutorial", "SelectDialogStar", "Tap on the <icon id=\"Star\"/> icon to select it."),
					NSLOCTEXT("Tutorial", "ConfirmDialogStar", "Tap the Confirm button to set the <icon id=\"Star\"/> in this cell."),
					NSLOCTEXT("Tutorial", "CommitDialog", "Tap the Commit button to apply this change to the puzzle."),
					NSLOCTEXT("Tutorial", "NextToClue",
						"This clue says the <icon id=\"Triangle\"/> is in a column next to the <icon id=\"Star\"/>."),
					IsTutorialTouch()
						? NSLOCTEXT("Tutorial", "NextToCells",
							"There is only one place that <icon id=\"Triangle\"/> can go to comply with the clue.\n"
							"Tap the middle cell containing the <icon id=\"Triangle\"/>.")
						: NSLOCTEXT("Tutorial", "NextToCellsMouse",
							"There is only one place that <icon id=\"Triangle\"/> can go to comply with the clue.\n"
							"Left click the <icon id=\"Triangle\"/> in the middle cell to set it here."),
					NSLOCTEXT("Tutorial", "SelectDialogTriangle", "Tap on the <icon id=\"Triangle\"/> icon to select it."),
					NSLOCTEXT("Tutorial", "ConfirmDialogTriangle",
						"Tap the Confirm button to set the <icon id=\"Triangle\"/> in this cell."),
					NSLOCTEXT("Tutorial", "CommitDialog", "Tap the Commit button to apply this change to the puzzle."),
					NSLOCTEXT("Tutorial", "OnlyOption",
						"Notice the <icon id=\"Heart\"/> is now set here as the only option left for this cell."),
					NSLOCTEXT("Tutorial", "AlsoNextToClue",
						"This clue also says the <icon id=\"Phoenix\"/> is in a column next to the <icon id=\"Triangle\"/>"),
					IsTutorialTouch()
						? NSLOCTEXT("Tutorial", "FarLeftCells",
							"The <icon id=\"Star\"/> is in the right column. The <icon id=\"Triangle\"/> is in the middle column. "
							"The clue says the next column should have the <icon id=\"Phoenix\"/>, so the <icon id=\"Phoenix\"/> "
							"belongs in the left column.\n"
							"Tap the far left cell containing the <icon id=\"Phoenix\"/>")
						: NSLOCTEXT("Tutorial", "FarLeftCellsMouse",
							"The <icon id=\"Star\"/> is in the right column. The <icon id=\"Triangle\"/> is in the middle column. "
							"The clue says the next column should have the <icon id=\"Phoenix\"/>, so the <icon id=\"Phoenix\"/> "
							"belongs in the left column.\n"
							"Left click the <icon id=\"Phoenix\"/> to set it here."),
					NSLOCTEXT("Tutorial", "SelectDialogPhoenix", "Tap on the <icon id=\"Phoenix\"/> icon to select it."),
					NSLOCTEXT("Tutorial", "ConfirmDialogPhoenix", "Tap the Confirm button to set the <icon id=\"Phoenix\"/> in this cell."),
					NSLOCTEXT("Tutorial", "CommitDialog", "Tap the Commit button to apply this change to the puzzle."),
					NSLOCTEXT("Tutorial", "HintButton",
						"If you don't know what to do next, press the Hint button. Hints wont hurt you, they can only help you to "
						"improve. Press the Hint button now."),
					NSLOCTEXT("Tutorial", "HintShown",
						"This clue can help you right now. The highlighted icon is the one it's talking about, and the description tells you "
						"what to do with it."),
					NSLOCTEXT("Tutorial", "FollowHint",
						"Follow the hint and set the <icon id=\"Bee\"/> in the middle column with the "
						"<icon id=\"Dragon\"/>"),
					NSLOCTEXT("Tutorial", "SelectDialogBee", "Tap on the <icon id=\"Bee\"/> icon to select it."),
					NSLOCTEXT("Tutorial", "ConfirmDialogBee", "Tap the Confirm button to set the <icon id=\"Bee\"/> in this cell."),
					NSLOCTEXT("Tutorial", "CommitDialog", "Tap the Commit button to apply this change to the puzzle."),
					IsTutorialTouch()
						? NSLOCTEXT("Tutorial", "NotSameColumnCells",
							"This clue says the <icon id=\"Ladybug\"/> is not in the same column as the <icon id=\"Phoenix\"/>\n"
							"Tap the cell below the <icon id=\"Phoenix\"/> to eliminate the <icon id=\"Ladybug\"/> from it.")
						: NSLOCTEXT("Tutorial", "NotSameColumnCellsMouse",
							"This clue says the <icon id=\"Ladybug\"/> is not in the same column as the <icon id=\"Phoenix\"/>.\n"
							"Right click the <icon id=\"Ladybug\"/> below the <icon id=\"Phoenix\"/> to eliminate it from this cell."),
					NSLOCTEXT("Tutorial", "SelectDialogLadybug", "Tap on the <icon id=\"Ladybug\"/> icon to select it."),
					NSLOCTEXT("Tutorial", "EliminateDialogLadybug",
						"Tap the Eliminate button to remove the <icon id=\"Ladybug\"/> from this cell."),
					NSLOCTEXT("Tutorial", "CommitDialog", "Tap the Commit button to apply this change to the puzzle."),
					NSLOCTEXT("Tutorial", "Solved",
						"This is what a fully solved puzzle looks like. All icons are set correctly in their places. Now you are ready "
						"to move on to the Lessons and learn how each clue works. If you want more information, check out the Game "
						"Rules."),
				};
				ShowTutorialPopup(Screen, ScreenCanvas, Messages[TutorialStep]);
			}
			PlaceTutorialPopup(Grid, ScreenCanvas);
		}
		return;
	}
	// Not the tutorial, or a new start of it: the last focus goes
	if (TutorialFocus.IsValid())
	{
		TutorialFocus->SetInputWindow({});
		TutorialFocus->RemoveFromParent();
	}
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialFocus.Reset();
	TutorialPopup.Reset();
	for (const TWeakObjectPtr<UImage>& Box : TutorialRowBoxes)
	{
		if (Box.IsValid())
		{
			Box->RemoveFromParent();
		}
	}
	TutorialRowBoxes.Reset();
	for (const TPair<TWeakObjectPtr<UButton>, FButtonStyle>& Tinted : TutorialRowButtonStyles)
	{
		if (Tinted.Key.IsValid())
		{
			Tinted.Key->SetStyle(Tinted.Value);
		}
	}
	TutorialRowButtonStyles.Reset();
	TutorialRowTime = -1.f;
	bTutorialColorColumns = false;
	TutorialFocusStart = Start;
	TutorialFocusTime = 0.f;
	TutorialStep = 0;
	bTutorialPlacedNext = false;
	if (Start < 0)
	{
		return;
	}

	// Over the whole puzzle screen, once the grid is laid out
	const FVector2D ScreenSize = ScreenCanvas ? ScreenCanvas->GetCachedGeometry().GetLocalSize() : FVector2D::ZeroVector;
	if (!Grid || !ScreenCanvas || ScreenSize.IsNearlyZero() || Grid->GetCachedGeometry().GetLocalSize().IsNearlyZero())
	{
		TutorialFocusStart = -1; // try again next frame
		return;
	}
	UFocusOverlay* Overlay = Screen->WidgetTree->ConstructWidget<UFocusOverlay>(UFocusOverlay::StaticClass());
	UCanvasPanelSlot* OverlaySlot = ScreenCanvas->AddChildToCanvas(Overlay);
	OverlaySlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	OverlaySlot->SetOffsets(FMargin(0.f));
	OverlaySlot->SetZOrder(TutorialFocusZOrder);
	// From beyond every corner of the screen (its diagonal, wherever the grid is) down to the circle round the grid
	Overlay->AddFocusOnWidget(Grid, 0.f, ScreenSize.Size(), TutorialFocusSeconds);
	// The grid step: nothing but the popup's Next button can be used, from the start of the circle's animation
	Overlay->SetBlocksInput(true);
	TutorialFocus = Overlay;
	TutorialGrid = Grid;
}

void UGamePanelWidget::UpdateTutorialRowBoxes(UGridPanel* Grid, float DeltaTime)
{
	UCanvasPanel* Canvas = Cast<UCanvasPanel>(Grid->GetParent());
	const UCanvasPanelSlot* GridSlot = Cast<UCanvasPanelSlot>(Grid->Slot);
	if (TutorialRowTime < 0.f || !Canvas || !GridSlot)
	{
		return;
	}
	TutorialRowTime += DeltaTime;
	// Each row's color (or, from the columns step, each column's), behind its icons: its cells' buttons (WBP_Cell's
	// Button_Cell, whose background is under the cell's icons) take it, and a box of it behind the grid fills the gaps
	// between them. Row (column) 1's shows first, then each next one's TutorialRowDelay later (a short fade in)
	static const FLinearColor RowColors[] = {
		FLinearColor(.75f, .22f, .1f), FLinearColor(.1f, .32f, .8f), FLinearColor(.15f, .6f, .15f),
		FLinearColor(.75f, .6f, .1f), FLinearColor(.5f, .2f, .75f), FLinearColor(.1f, .6f, .6f),
		FLinearColor(.75f, .25f, .5f), FLinearColor(.4f, .4f, .4f) };
	constexpr float TutorialRowDelay = .5f;
	constexpr float FadeSeconds = .2f;
	constexpr float Outset = 3.f;
	const FGeometry& CanvasGeometry = Canvas->GetCachedGeometry();
	TArray<FBox2D> Rows;
	for (UWidget* Cell : Grid->GetAllChildren())
	{
		const UGridSlot* CellSlot = Cell ? Cast<UGridSlot>(Cell->Slot) : nullptr;
		if (!CellSlot)
		{
			continue;
		}
		const int32 Row = bTutorialColorColumns ? CellSlot->GetColumn() : CellSlot->GetRow();
		const FGeometry& CellGeometry = Cell->GetCachedGeometry();
		const FBox2D Bounds(CanvasGeometry.AbsoluteToLocal(CellGeometry.LocalToAbsolute(FVector2D::ZeroVector)),
			CanvasGeometry.AbsoluteToLocal(CellGeometry.LocalToAbsolute(CellGeometry.GetLocalSize())));
		while (Rows.Num() <= Row)
		{
			Rows.Add(FBox2D(ForceInit));
		}
		Rows[Row] += Bounds;
		// The cell's button: its normal, hovered and pressed backgrounds from their own tints to the row's color
		const UUserWidget* CellWidget = Cast<UUserWidget>(Cell);
		UButton* Button = CellWidget ? Cast<UButton>(CellWidget->GetWidgetFromName(TEXT("Button_Cell"))) : nullptr;
		if (!Button)
		{
			continue;
		}
		if (!TutorialRowButtonStyles.Contains(Button))
		{
			TutorialRowButtonStyles.Add(Button, Button->GetStyle());
		}
		const float Alpha = FMath::Clamp((TutorialRowTime - Row * TutorialRowDelay) / FadeSeconds, 0.f, 1.f);
		const FButtonStyle& Original = TutorialRowButtonStyles[Button];
		const FLinearColor& Color = RowColors[Row % UE_ARRAY_COUNT(RowColors)];
		FButtonStyle Style = Original;
		const auto Tint = [Alpha](FSlateBrush& Brush, const FSlateBrush& From, const FLinearColor& To)
		{
			Brush.TintColor = FMath::Lerp(From.TintColor.GetSpecifiedColor(), To, Alpha);
		};
		Tint(Style.Normal, Original.Normal, Color);
		Tint(Style.Hovered, Original.Hovered, Color * 1.25f);
		Tint(Style.Pressed, Original.Pressed, Color * .8f);
		if (Style.Normal.TintColor != Button->GetStyle().Normal.TintColor)
		{
			Button->SetStyle(Style);
		}
	}
	for (int32 Row = 0; Row < Rows.Num(); ++Row)
	{
		if (!Rows[Row].bIsValid)
		{
			continue;
		}
		if (!TutorialRowBoxes.IsValidIndex(Row) || !TutorialRowBoxes[Row].IsValid())
		{
			UImage* Box = NewObject<UImage>(this);
			FSlateBrush Brush;
			Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
			Brush.TintColor = RowColors[Row % UE_ARRAY_COUNT(RowColors)];
			Brush.OutlineSettings = FSlateBrushOutlineSettings(FVector4(6.f, 6.f, 6.f, 6.f),
				FSlateColor(RowColors[Row % UE_ARRAY_COUNT(RowColors)]), 0.f);
			Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			Box->SetBrush(Brush);
			Box->SetVisibility(ESlateVisibility::HitTestInvisible);
			Box->SetRenderOpacity(0.f);
			UCanvasPanelSlot* BoxSlot = Canvas->AddChildToCanvas(Box);
			// Behind the grid (and over the panel's surface, WBP_GamePanel's PanelSurface at Z -10)
			BoxSlot->SetZOrder(GridSlot->GetZOrder() - 1);
			BoxSlot->SetAnchors(FAnchors(0.f, 0.f));
			BoxSlot->SetAlignment(FVector2D::ZeroVector);
			while (TutorialRowBoxes.Num() <= Row)
			{
				TutorialRowBoxes.Add(nullptr);
			}
			TutorialRowBoxes[Row] = Box;
		}
		UImage* Box = TutorialRowBoxes[Row].Get();
		if (UCanvasPanelSlot* BoxSlot = Cast<UCanvasPanelSlot>(Box->Slot))
		{
			// A column's box: out to half the gap between columns (the cells' padding), and a little above and below
			const FVector2D Out = bTutorialColorColumns ? FVector2D(2.f, Outset) : FVector2D(Outset, 0.f);
			const FVector2D Position = Rows[Row].Min - Out;
			const FVector2D Size = Rows[Row].GetSize() + Out * 2.f;
			if (!BoxSlot->GetPosition().Equals(Position, .5f) || !BoxSlot->GetSize().Equals(Size, .5f))
			{
				BoxSlot->SetPosition(Position);
				BoxSlot->SetSize(Size);
			}
		}
		Box->SetRenderOpacity(FMath::Clamp((TutorialRowTime - Row * TutorialRowDelay) / FadeSeconds, 0.f, 1.f));
	}
}

void UGamePanelWidget::HandleTutorialNext()
{
	// Mouse, a cells step's icon placed: its Next moves on as the touch path's Commit does
	if (bTutorialPlacedNext)
	{
		bTutorialPlacedNext = false;
		if (TutorialStep == 6)
		{
			StartTutorialHorizontalStep();
			return;
		}
		if (TutorialStep == 11)
		{
			StartTutorialOnlyOptionStep();
			return;
		}
		if (TutorialStep == 17)
		{
			StartTutorialHintStep();
			return;
		}
		if (TutorialStep == 23)
		{
			StartTutorialEliminateStep();
			return;
		}
		if (TutorialStep == 27)
		{
			StartTutorialSolvedStep();
		}
		return;
	}
	// The last step's Next is Proceed to Lessons
	if (TutorialStep == 31)
	{
		ProceedFromTutorial();
		return;
	}
	// The next step: the popup goes
	TutorialStep++;
	TutorialFocusTime = 0.f;
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialPopup.Reset();
	if (!TutorialFocus.IsValid())
	{
		return;
	}
	if (TutorialStep == 1)
	{
		// The categories: the grid's circle stays (input still blocked but for Next); the rows' boxes show one by one
		TutorialRowTime = 0.f;
	}
	else if (TutorialStep == 2)
	{
		// The columns: the grid's circle stays; the columns' colors show one by one instead of the rows'
		TutorialRowTime = 0.f;
		bTutorialColorColumns = true;
		for (const TWeakObjectPtr<UImage>& Box : TutorialRowBoxes)
		{
			if (Box.IsValid())
			{
				Box->RemoveFromParent();
			}
		}
		TutorialRowBoxes.Reset();
	}
	else if (TutorialStep == 3)
	{
		// The vertical clues: the grid's circle moves to them (input still blocked; their popup follows)
		TutorialFocus->ClearFocus();
		TutorialFocus->AddFocusMove({ TutorialGrid.Get() }, GetShownClues(TEXT("VerticalCluePanel")), 8.f, TutorialFocusSeconds);
	}
	else if (TutorialStep == 4)
	{
		// The horizontal clues: the circle moves on from the vertical ones (input still blocked; their popup follows)
		TutorialFocus->ClearFocus();
		TutorialFocus->AddFocusMove(GetShownClues(TEXT("VerticalCluePanel")), GetShownClues(TEXT("HorizontalCluePanel")), 8.f,
			TutorialFocusSeconds, 8.f);
	}
	else if (TutorialStep == 5)
	{
		// The first vertical clue (the tutorial puzzle's star over the unicorn): the circle moves from the horizontal
		// clues to tight round its two icons
		const TArray<UWidget*> VerticalClues = GetShownClues(TEXT("VerticalCluePanel"), true);
		TutorialFocus->ClearFocus();
		if (VerticalClues.IsValidIndex(0))
		{
			TutorialFocus->AddFocusMove(GetShownClues(TEXT("HorizontalCluePanel")), { VerticalClues[0] }, 0.f,
				TutorialFocusSeconds, 8.f, true);
		}
	}
	else if (TutorialStep == 6)
	{
		// The clue's cells: its circle stays, and a second moves off it to tight round column 3's top two cells (the
		// star's, over the given unicorn). Only the star's takes input (and the cell window, when it opens over everything)
		const TArray<UWidget*> VerticalClues = GetShownClues(TEXT("VerticalCluePanel"), true);
		const TArray<UWidget*> Cells = GetTutorialStepCells();
		if (VerticalClues.IsValidIndex(0))
		{
			TutorialFocus->AddFocusMove({ VerticalClues[0] }, Cells, 0.f, TutorialFocusSeconds, 0.f, true, true);
		}
		TArray<UWidget*> Window = GetGridCells(2, 0, 0);
		const UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
		if (UWidget* CellDialog = Screen && IsTutorialTouch() ? Screen->GetWidgetFromName(TEXT("CellDialog")) : nullptr)
		{
			Window.Add(CellDialog);
		}
		TutorialFocus->SetInputWindow(Window);
	}
	else if (TutorialStep == 11)
	{
		// The triangle's cells: a circle moves from the horizontal clue to tight round row 1's cells in columns 2 and 3
		// (next to the star). Only the middle one takes input (and the cell window, touch)
		// The clue's circle stays (as the cells step's); the second moves off it
		TutorialFocus->AddFocusMove(GetShownClues(TEXT("HorizontalCluePanel")), GetTutorialStepCells(), 0.f, TutorialFocusSeconds, 8.f,
			true);
		TArray<UWidget*> Window = GetGridCells(1, 0, 0);
		if (UWidget* CellDialog = IsTutorialTouch() ? GetCellDialog() : nullptr)
		{
			Window.Add(CellDialog);
		}
		TutorialFocus->SetInputWindow(Window);
	}
	else if (TutorialStep == 16)
	{
		// Back to the horizontal clue: the circle moves from round the heart's cell (input still blocked but for Next)
		TutorialFocus->ClearFocus();
		TutorialFocus->AddFocusMove(GetGridCells(0, 0, 0), GetShownClues(TEXT("HorizontalCluePanel")), 8.f, TutorialFocusSeconds);
	}
	else if (TutorialStep == 17)
	{
		// The phoenix's cells: a circle moves from the horizontal clue to round rows 1-2 of columns 1-2 (through the four
		// cells' outer corners). Only the phoenix's cell (row 2, column 1) takes input (and the cell window, touch)
		// The clue's circle stays (as the cells step's); the second moves off it
		TutorialFocus->AddFocusMove(GetShownClues(TEXT("HorizontalCluePanel")), GetTutorialStepCells(), 0.f, TutorialFocusSeconds, 8.f);
		TArray<UWidget*> Window = GetGridCells(0, 1, 1);
		if (UWidget* CellDialog = IsTutorialTouch() ? GetCellDialog() : nullptr)
		{
			Window.Add(CellDialog);
		}
		TutorialFocus->SetInputWindow(Window);
	}
	else if (TutorialStep == 23)
	{
		// The bee's cell (row 3, column 2): the hint's circles stay; only that cell takes input (and the cell window,
		// touch)
		TArray<UWidget*> Window = GetGridCells(1, 2, 2);
		if (UWidget* CellDialog = IsTutorialTouch() ? GetCellDialog() : nullptr)
		{
			Window.Add(CellDialog);
		}
		TutorialFocus->SetInputWindow(Window);
	}
	else
	{
		// No later step yet: the focus stays, and input goes through again
		TutorialFocus->SetBlocksInput(false);
	}
}

void UGamePanelWidget::ShowTutorialPopup(UUserWidget* Screen, UCanvasPanel* ScreenCanvas, const FText& Message)
{
	UTutorialPopup* Popup = Screen->WidgetTree->ConstructWidget<UTutorialPopup>(UTutorialPopup::StaticClass());
	// The cells step to the cell window's Commit move on by what the player does, not Next
	Popup->bShowNext = TutorialStep < 6 || TutorialStep == 10 || TutorialStep == 15 || TutorialStep == 16 || TutorialStep == 22
		|| bTutorialPlacedNext;
	// Mouse, a cells step: Next comes once the icon is clicked in, so the popup keeps its room from the start (no
	// resize then), and once clicked it's there at once
	Popup->bReserveNext = !IsTutorialTouch()
		&& (TutorialStep == 6 || TutorialStep == 11 || TutorialStep == 17 || TutorialStep == 23 || TutorialStep == 27);
	if (bTutorialPlacedNext)
	{
		Popup->NextDelay = 0.f;
	}
	// The last step: Proceed to Lessons (its Next), Learn More left of it and Restart Tutorial left of that
	if (TutorialStep == 31)
	{
		Popup->bShowNext = true;
		Popup->NextLabel = NSLOCTEXT("Tutorial", "ProceedToLessons", "Proceed to Lessons");
		Popup->SecondLabel = NSLOCTEXT("Tutorial", "LearnMore", "Learn More");
		Popup->OnSecond.AddUniqueDynamic(this, &UGamePanelWidget::HandleTutorialLearnMore);
		Popup->ThirdLabel = NSLOCTEXT("Tutorial", "RestartTutorial", "Restart Tutorial");
		Popup->OnThird.AddUniqueDynamic(this, &UGamePanelWidget::HandleTutorialRestart);
	}
	SetTutorialPopupIcons(Popup);
	Popup->SetMessage(Message);
	UCanvasPanelSlot* PopupSlot = ScreenCanvas->AddChildToCanvas(Popup);
	PopupSlot->SetAutoSize(true);
	// Just above the focus (which goes above the cell window for its step)
	const UCanvasPanelSlot* FocusSlot = TutorialFocus.IsValid() ? Cast<UCanvasPanelSlot>(TutorialFocus->Slot) : nullptr;
	PopupSlot->SetZOrder((FocusSlot ? FocusSlot->GetZOrder() : TutorialFocusZOrder) + 1);
	Popup->OnNext.AddUniqueDynamic(this, &UGamePanelWidget::HandleTutorialNext);
	TutorialPopup = Popup;
}

TArray<UWidget*> UGamePanelWidget::GetGridCells(int32 Column, int32 FirstRow, int32 LastRow) const
{
	TArray<UWidget*> Cells;
	if (const UGridPanel* Grid = TutorialGrid.Get())
	{
		for (UWidget* Cell : Grid->GetAllChildren())
		{
			const UGridSlot* CellSlot = Cell ? Cast<UGridSlot>(Cell->Slot) : nullptr;
			if (CellSlot && CellSlot->GetColumn() == Column && CellSlot->GetRow() >= FirstRow && CellSlot->GetRow() <= LastRow)
			{
				Cells.Add(Cell);
			}
		}
	}
	return Cells;
}

bool UGamePanelWidget::IsTutorialTouch() const
{
	// PC_Happiness.InputMode, a Blueprint enum: NewEnumerator0 touch, NewEnumerator1 mouse (as UGameRulesWidget reads it)
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const FProperty* Property = PC ? PC->GetClass()->FindPropertyByName(TEXT("InputMode")) : nullptr;
	if (Property)
	{
		const void* Value = Property->ContainerPtrToValuePtr<void>(PC);
		if (const FByteProperty* ByteProperty = CastField<FByteProperty>(Property))
		{
			return ByteProperty->GetPropertyValue(Value) == 0;
		}
		if (const FEnumProperty* EnumProperty = CastField<FEnumProperty>(Property))
		{
			return EnumProperty->GetUnderlyingProperty()->GetSignedIntPropertyValue(Value) == 0;
		}
	}
	return PLATFORM_ANDROID || PLATFORM_IOS;
}

UUserWidget* UGamePanelWidget::GetCellDialog() const
{
	const UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	return Screen ? Cast<UUserWidget>(Screen->GetWidgetFromName(TEXT("CellDialog"))) : nullptr;
}

int32 UGamePanelWidget::GetTutorialCellsStep() const
{
	return TutorialStep >= 6 && TutorialStep <= 9 ? 6 : TutorialStep >= 11 && TutorialStep <= 14 ? 11
		: TutorialStep >= 17 && TutorialStep <= 20 ? 17 : TutorialStep >= 23 && TutorialStep <= 26 ? 23
		: TutorialStep >= 27 && TutorialStep <= 30 ? 27 : -1;
}

TArray<UWidget*> UGamePanelWidget::GetTutorialStepCells() const
{
	// The star's: column 3, rows 1 and 2 (over the given unicorn). The triangle's: row 1, columns 2 and 3 (next to the
	// star). The phoenix's: rows 1 and 2, columns 1 and 2. The bee's: column 2, rows 2 and 3 (the hint's, under the
	// dragon). The ladybug's elimination: column 1, rows 2 and 3 (under the phoenix)
	switch (GetTutorialCellsStep())
	{
	case 6:
		return GetGridCells(2, 0, 1);
	case 11:
	{
		TArray<UWidget*> Cells = GetGridCells(1, 0, 0);
		Cells.Append(GetGridCells(2, 0, 0));
		return Cells;
	}
	case 17:
	{
		TArray<UWidget*> Cells = GetGridCells(0, 0, 1);
		Cells.Append(GetGridCells(1, 0, 1));
		return Cells;
	}
	case 23:
		return GetGridCells(1, 1, 2);
	case 27:
		return GetGridCells(0, 1, 2);
	default:
		return {};
	}
}

void UGamePanelWidget::GetTutorialStepCell(int32& Row, int32& Column) const
{
	// The tutorial puzzle's solve (seed 129): the star in row 1, column 3; the triangle in row 1, column 2; the phoenix
	// in row 2, column 1; the bee in row 3, column 2; the ladybug eliminated from row 3, column 1 (the butterfly's)
	switch (GetTutorialCellsStep())
	{
	case 6:		Row = 0; Column = 2; break;
	case 11:		Row = 0; Column = 1; break;
	case 17:	Row = 1; Column = 0; break;
	case 23:	Row = 2; Column = 1; break;
	case 27:	Row = 2; Column = 0; break;
	default:	Row = 0; Column = 0; break;
	}
}

const TCHAR* UGamePanelWidget::GetTutorialStepIcon() const
{
	switch (GetTutorialCellsStep())
	{
	case 6:		return TutorialMessageIcons::Star;
	case 11:		return TutorialMessageIcons::Triangle;
	case 17:	return TutorialMessageIcons::Phoenix;
	case 23:	return TutorialMessageIcons::Bee;
	case 27:	return TutorialMessageIcons::Ladybug;
	default:	return nullptr;
	}
}

bool UGamePanelWidget::IsTutorialEliminateStep() const
{
	return GetTutorialCellsStep() == 27;
}

void UGamePanelWidget::StartTutorialConfirmStep(UWidget* Icon)
{
	++TutorialStep;
	TutorialFocusTime = 0.f;
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialPopup.Reset();
	UUserWidget* Dialog = GetCellDialog();
	UWidget* Confirm = Dialog
		? Dialog->GetWidgetFromName(IsTutorialEliminateStep() ? TEXT("SizeBox_Eliminate") : TEXT("SizeBox_Confirm")) : nullptr;
	if (!TutorialFocus.IsValid() || !Confirm)
	{
		return;
	}
	// From round the icon down to the Confirm (or Eliminate) button (tight: as wide as the button), which alone takes
	// input
	TutorialFocus->ClearFocus();
	TutorialFocus->AddFocusMove({ Icon }, { Confirm }, 8.f, TutorialFocusSeconds, 8.f, true, true);
	TutorialFocus->SetInputWindow({ Confirm });
}

bool UGamePanelWidget::IsTutorialIconRuledOut(int32 Row, int32 Column, int32 Icon) const
{
	// The puzzle screen's puzzle (WBP_Happiness.ThePuzzle): the icon is no longer a candidate in the cell
	const UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	const FObjectPropertyBase* Property = Screen ? FindFProperty<FObjectPropertyBase>(Screen->GetClass(), TEXT("ThePuzzle")) : nullptr;
	UPuzzle* Puzzle = Property ? Cast<UPuzzle>(Property->GetObjectPropertyValue_InContainer(Screen)) : nullptr;
	if (!Puzzle || Row >= Puzzle->m_iSize || Column >= Puzzle->m_iSize)
	{
		return false;
	}
	const FPuzzleCell& Cell = Puzzle->GetCell(Row, Column);
	return Cell.m_bValues.IsValidIndex(Icon) && !Cell.m_bValues[Icon];
}

bool UGamePanelWidget::IsTutorialCellPlaced(int32 Row, int32 Column) const
{
	// The puzzle screen's puzzle (WBP_Happiness.ThePuzzle)
	const UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	const FObjectPropertyBase* Property = Screen ? FindFProperty<FObjectPropertyBase>(Screen->GetClass(), TEXT("ThePuzzle")) : nullptr;
	UPuzzle* Puzzle = Property ? Cast<UPuzzle>(Property->GetObjectPropertyValue_InContainer(Screen)) : nullptr;
	return Puzzle && Row < Puzzle->m_iSize && Column < Puzzle->m_iSize && Puzzle->GetCell(Row, Column).m_iFinalIcon >= 0;
}

void UGamePanelWidget::StartTutorialHorizontalStep()
{
	TutorialStep = 10;
	TutorialFocusTime = 0.f;
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialPopup.Reset();
	if (!TutorialFocus.IsValid())
	{
		return;
	}
	// Back under the screen's dialogs (touch raised it over the cell window), and only the popup's Next takes input
	if (UCanvasPanelSlot* FocusSlot = Cast<UCanvasPanelSlot>(TutorialFocus->Slot))
	{
		FocusSlot->SetZOrder(TutorialFocusZOrder);
	}
	TutorialFocus->SetInputWindow({});
	TutorialFocus->SetBlocksInput(true);
	// From round the star's cell to the horizontal clue (as the horizontal clues step)
	TutorialFocus->ClearFocus();
	TutorialFocus->AddFocusMove(GetGridCells(2, 0, 0), GetShownClues(TEXT("HorizontalCluePanel")), 8.f, TutorialFocusSeconds, 0.f,
		false, true);
}

void UGamePanelWidget::StartTutorialOnlyOptionStep()
{
	const TArray<UWidget*> TriangleCells = GetTutorialStepCells();
	TutorialStep = 15;
	TutorialFocusTime = 0.f;
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialPopup.Reset();
	if (!TutorialFocus.IsValid())
	{
		return;
	}
	// Back under the screen's dialogs (touch raised it over the cell window), and only the popup's Next takes input
	if (UCanvasPanelSlot* FocusSlot = Cast<UCanvasPanelSlot>(TutorialFocus->Slot))
	{
		FocusSlot->SetZOrder(TutorialFocusZOrder);
	}
	TutorialFocus->SetInputWindow({});
	TutorialFocus->SetBlocksInput(true);
	// From round the triangle's cells to round the heart's cell (row 1, column 1)
	TutorialFocus->ClearFocus();
	TutorialFocus->AddFocusMove(TriangleCells, GetGridCells(0, 0, 0), 0.f, TutorialFocusSeconds, 0.f, false, true);
}

UWidget* UGamePanelWidget::GetHintButton() const
{
	const UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	UWidget* Hint = nullptr;
	if (Screen && Screen->WidgetTree)
	{
		Screen->WidgetTree->ForEachWidget([&Hint](UWidget* Widget)
		{
			const UButtonPanelWidget* Panel = Cast<UButtonPanelWidget>(Widget);
			if (!Hint && Panel && Panel->Button_H)
			{
				Hint = Panel->Button_H;
			}
		});
	}
	return Hint;
}

void UGamePanelWidget::StartTutorialHintStep()
{
	// The phoenix's cells (rows 1-2, columns 1-2), where its circle is
	TArray<UWidget*> PhoenixCells = GetGridCells(0, 0, 1);
	PhoenixCells.Append(GetGridCells(1, 0, 1));
	TutorialStep = 21;
	TutorialFocusTime = 0.f;
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialPopup.Reset();
	if (!TutorialFocus.IsValid())
	{
		return;
	}
	// Back under the screen's dialogs (touch raised it over the cell window)
	if (UCanvasPanelSlot* FocusSlot = Cast<UCanvasPanelSlot>(TutorialFocus->Slot))
	{
		FocusSlot->SetZOrder(TutorialFocusZOrder);
	}
	// The horizontal clue's circle goes; one moves from round the phoenix's cells to the Hint button, which alone takes input
	// (and the confirm window it opens, the screen's ConfirmDialog)
	UWidget* Hint = GetHintButton();
	TutorialFocus->ClearFocus();
	TutorialFocus->SetBlocksInput(true);
	TArray<UWidget*> Window;
	if (Hint)
	{
		TutorialFocus->AddFocusMove(PhoenixCells, { Hint }, 8.f, TutorialFocusSeconds);
		Window.Add(Hint);
	}
	const UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	if (UWidget* ConfirmDialog = Screen ? Screen->GetWidgetFromName(TEXT("ConfirmDialog")) : nullptr)
	{
		Window.Add(ConfirmDialog);
	}
	TutorialFocus->SetInputWindow(Window);
}

void UGamePanelWidget::StartTutorialHintShownStep()
{
	TutorialStep = 22;
	TutorialFocusTime = 0.f;
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialPopup.Reset();
	if (!TutorialFocus.IsValid())
	{
		return;
	}
	// Only the popup's Next takes input
	TutorialFocus->SetInputWindow({});
	TutorialFocus->SetBlocksInput(true);
	// Two circles from the Hint button: one to tight round the second vertical clue's icons (the hint's: the dragon over
	// the bee), one to tight round column 2's rows 2 and 3 (centered between them)
	UWidget* Hint = GetHintButton();
	const TArray<UWidget*> HintFrom = Hint ? TArray<UWidget*>{ Hint } : TArray<UWidget*>();
	TutorialFocus->ClearFocus();
	const TArray<UWidget*> VerticalClues = GetShownClues(TEXT("VerticalCluePanel"), true);
	if (VerticalClues.IsValidIndex(1))
	{
		TutorialFocus->AddFocusMove(HintFrom, { VerticalClues[1] }, 0.f, TutorialFocusSeconds, 8.f, true);
	}
	TutorialFocus->AddFocusMove(HintFrom, GetGridCells(1, 1, 2), 0.f, TutorialFocusSeconds, 8.f, true);
}

void UGamePanelWidget::StartTutorialEliminateStep()
{
	TutorialStep = 27;
	TutorialFocusTime = 0.f;
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialPopup.Reset();
	if (!TutorialFocus.IsValid())
	{
		return;
	}
	// Back under the screen's dialogs (touch raised it over the cell window)
	if (UCanvasPanelSlot* FocusSlot = Cast<UCanvasPanelSlot>(TutorialFocus->Slot))
	{
		FocusSlot->SetZOrder(TutorialFocusZOrder);
	}
	// From the hint's circles: the second vertical clue's to tight round the third's icons (Not Same Column: the phoenix
	// and the ladybug), column 2's rows 2-3 to tight round column 1's (the phoenix and the cell under it)
	TutorialFocus->ClearFocus();
	const TArray<UWidget*> VerticalClues = GetShownClues(TEXT("VerticalCluePanel"), true);
	if (VerticalClues.IsValidIndex(2))
	{
		TutorialFocus->AddFocusMove(VerticalClues.IsValidIndex(1) ? TArray<UWidget*>{ VerticalClues[1] } : TArray<UWidget*>(),
			{ VerticalClues[2] }, 0.f, TutorialFocusSeconds, 0.f, true, true);
	}
	TutorialFocus->AddFocusMove(GetGridCells(1, 1, 2), GetGridCells(0, 1, 2), 0.f, TutorialFocusSeconds, 0.f, true, true);
	// Only the ladybug's cell (row 3, column 1) takes input (and the cell window, touch)
	TArray<UWidget*> Window = GetGridCells(0, 2, 2);
	if (UWidget* CellDialog = IsTutorialTouch() ? GetCellDialog() : nullptr)
	{
		Window.Add(CellDialog);
	}
	TutorialFocus->SetBlocksInput(true);
	TutorialFocus->SetInputWindow(Window);
}

void UGamePanelWidget::StartTutorialSolvedStep()
{
	// The tutorial is completed: the mode screen doesn't offer it at start any more (saved)
	if (UCampaignSubsystem* Campaign = UCampaignSubsystem::Get(this))
	{
		Campaign->SetTutorialCompleted();
	}
	TutorialStep = 31;
	TutorialFocusTime = 0.f;
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialPopup.Reset();
	if (!TutorialFocus.IsValid())
	{
		return;
	}
	// Back under the screen's dialogs (touch raised it over the cell window); only the popup's buttons take input
	if (UCanvasPanelSlot* FocusSlot = Cast<UCanvasPanelSlot>(TutorialFocus->Slot))
	{
		FocusSlot->SetZOrder(TutorialFocusZOrder);
	}
	TutorialFocus->SetInputWindow({});
	TutorialFocus->SetBlocksInput(true);
	// The clue's circle goes; column 1's grows to round the whole grid (as the grid step's)
	TutorialFocus->ClearFocus();
	if (UGridPanel* Grid = TutorialGrid.Get())
	{
		TutorialFocus->AddFocusMove(GetGridCells(0, 1, 2), { Grid }, 0.f, TutorialFocusSeconds, 0.f, false, true);
	}
}

void UGamePanelWidget::HandleTutorialLearnMore()
{
	UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	UCanvasPanel* ScreenCanvas = Screen ? Cast<UCanvasPanel>(Screen->GetRootWidget()) : nullptr;
	if (!TutorialRulesWidget)
	{
		const TSoftClassPtr<UUserWidget> RulesClass(FSoftObjectPath(TEXT("/Game/Happiness/UI/WBP_GameRules.WBP_GameRules_C")));
		UClass* Loaded = RulesClass.LoadSynchronous();
		TutorialRulesWidget = Loaded ? CreateWidget<UUserWidget>(this, Loaded) : nullptr;
		if (!TutorialRulesWidget)
		{
			return;
		}
		// Over the whole puzzle screen, above the tutorial's focus and popup; closing it comes back to them
		if (UCanvasPanelSlot* RulesSlot = ScreenCanvas ? ScreenCanvas->AddChildToCanvas(TutorialRulesWidget) : nullptr)
		{
			RulesSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
			RulesSlot->SetOffsets(FMargin(0.f));
			RulesSlot->SetZOrder(300);
		}
		else
		{
			TutorialRulesWidget->AddToViewport(300);
		}
	}
	if (UGameRulesWidget* Rules = Cast<UGameRulesWidget>(TutorialRulesWidget))
	{
		Rules->Show(GetOwningPlayer());
	}
	else
	{
		TutorialRulesWidget->SetVisibility(ESlateVisibility::Visible);
	}
}

void UGamePanelWidget::ProceedFromTutorial()
{
	// Then on from the mode screen to the Lessons tree, Game Basics' popup open (the menu holds both screens)
	if (UCanvasPanel* Menu = CloseTutorialScreen())
	{
		for (UWidget* Child : Menu->GetAllChildren())
		{
			if (UHappinessModeWidget* Mode = Cast<UHappinessModeWidget>(Child))
			{
				Mode->ShowLessonsAt(ECampaignLesson::VerticalTwo);	// Game Basics
				break;
			}
		}
	}
}

void UGamePanelWidget::HandleTutorialRestart()
{
	// Then from the mode screen the tutorial again, as the mode screen's offer at start does: the mode screen hides
	// and the Lessons tree plays it (WBP_GameSelect's OnLessonStageChosen)
	UCanvasPanel* Menu = CloseTutorialScreen();
	if (!Menu)
	{
		return;
	}
	UCampaignTreeWidget* Tree = nullptr;
	for (UWidget* Child : Menu->GetAllChildren())
	{
		if (UHappinessModeWidget* Mode = Cast<UHappinessModeWidget>(Child))
		{
			Mode->Hide();
		}
		Tree = Tree ? Tree : Cast<UCampaignTreeWidget>(Child);
	}
	if (Tree)
	{
		Tree->PlayTutorial();
	}
}

UCanvasPanel* UGamePanelWidget::CloseTutorialScreen()
{
	UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	if (!Screen)
	{
		return nullptr;
	}
	if (TutorialRulesWidget)
	{
		TutorialRulesWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
	// The puzzle screen closes as from its pause menu: WBP_Happiness's Close dispatcher, which WBP_GameSelect answers
	// with CloseHappiness and (not a lesson) the mode screen
	if (const FMulticastDelegateProperty* Close = FindFProperty<FMulticastDelegateProperty>(Screen->GetClass(), TEXT("Close")))
	{
		if (const FMulticastScriptDelegate* Delegate = Close->GetMulticastDelegate(Close->ContainerPtrToValuePtr<void>(Screen)))
		{
			Delegate->ProcessDelegate<UObject>(nullptr);
		}
	}
	return Cast<UCanvasPanel>(Screen->GetParent());
}

void UGamePanelWidget::StartTutorialCommitStep()
{
	++TutorialStep;
	TutorialFocusTime = 0.f;
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialPopup.Reset();
	UUserWidget* Dialog = GetCellDialog();
	// The previous step's button: Confirm, or the elimination's Eliminate
	UWidget* Confirm = Dialog
		? Dialog->GetWidgetFromName(IsTutorialEliminateStep() ? TEXT("SizeBox_Eliminate") : TEXT("SizeBox_Confirm")) : nullptr;
	UWidget* Commit = Dialog ? Dialog->GetWidgetFromName(TEXT("Button_Done")) : nullptr;
	if (!TutorialFocus.IsValid() || !Commit)
	{
		return;
	}
	// From round Confirm (or Eliminate) up to the Commit button (tight round it), which alone takes input
	TutorialFocus->ClearFocus();
	TutorialFocus->AddFocusMove({ Confirm }, { Commit }, 8.f, TutorialFocusSeconds, 8.f, true, true);
	TutorialFocus->SetInputWindow({ Commit });
}

UWidget* UGamePanelWidget::FindCellDialogIcon(const UTexture* Texture) const
{
	UWidget* Dialog = GetCellDialog();
	UWidget* Icon = Texture ? TutorialMessageIcons::FindShownIcon(Dialog, Texture) : nullptr;
	// Once it's laid out (the window's first frame open has no geometry yet)
	return Icon && !Icon->GetCachedGeometry().GetLocalSize().IsNearlyZero() ? Icon : nullptr;
}

void UGamePanelWidget::StartTutorialDialogStep(UWidget* Icon)
{
	const TArray<UWidget*> Cells = GetTutorialStepCells();
	++TutorialStep;
	TutorialFocusTime = 0.f;
	if (TutorialPopup.IsValid())
	{
		TutorialPopup->RemoveFromParent();
	}
	TutorialPopup.Reset();
	if (!TutorialFocus.IsValid())
	{
		return;
	}
	// Above the cell window (it's drawn over the screen's dim otherwise), so its icon is what's in focus
	const UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	const UWidget* Dialog = Screen ? Screen->GetWidgetFromName(TEXT("CellDialog")) : nullptr;
	const UCanvasPanelSlot* DialogSlot = Dialog ? Cast<UCanvasPanelSlot>(Dialog->Slot) : nullptr;
	if (UCanvasPanelSlot* FocusSlot = Cast<UCanvasPanelSlot>(TutorialFocus->Slot); FocusSlot && DialogSlot)
	{
		FocusSlot->SetZOrder(FMath::Max(TutorialFocusZOrder, DialogSlot->GetZOrder() + 1));
	}
	// One circle: from round the cells to round the window's icon, which alone takes input
	TutorialFocus->ClearFocus();
	TutorialFocus->AddFocusMove(Cells, { Icon }, 8.f, TutorialFocusSeconds, 0.f, true, true);
	TutorialFocus->SetInputWindow({ Icon });
}

TArray<UWidget*> UGamePanelWidget::GetShownClues(FName PanelName, bool bIconBoxes) const
{
	TArray<UWidget*> Clues;
	const UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	const UUserWidget* Panel = Screen ? Cast<UUserWidget>(Screen->GetWidgetFromName(PanelName)) : nullptr;
	if (Panel && Panel->WidgetTree)
	{
		// The clues the panel made for the puzzle (hidden ones are taken off it), or each one's icon box
		Panel->WidgetTree->ForEachWidget([&Clues, bIconBoxes](UWidget* Widget)
		{
			UClueWidget* Clue = Cast<UClueWidget>(Widget);
			if (Clue && Clue->IsVisible())
			{
				UWidget* Icons = bIconBoxes ? Clue->GetWidgetFromName(TEXT("HorizontalBox")) : nullptr;
				Icons = Icons || !bIconBoxes ? Icons : Clue->GetWidgetFromName(TEXT("VerticalBox"));
				Clues.Add(Icons ? Icons : Clue);
			}
		});
	}
	return Clues;
}

void UGamePanelWidget::PlaceTutorialPopup(UGridPanel* Grid, UCanvasPanel* ScreenCanvas)
{
	// The main tutorial's steps' places (PlaceTutorialPopupAt has them)
	ETutorialPopupPlace Place = ETutorialPopupPlace::Screen;
	if (TutorialStep <= 2)
	{
		Place = ETutorialPopupPlace::RightOfGrid;
	}
	else if (TutorialStep == 31)
	{
		Place = ETutorialPopupPlace::Bottom;
	}
	else if (TutorialStep == 5 || TutorialStep == 6)
	{
		Place = ETutorialPopupPlace::ClueCloseUp;
	}
	else if (TutorialStep == 27)
	{
		Place = ETutorialPopupPlace::BelowGridRightOfClues;
	}
	else if (TutorialStep == 10 || TutorialStep == 11 || TutorialStep == 15 || TutorialStep == 16 || TutorialStep == 17
		|| TutorialStep == 21)
	{
		Place = ETutorialPopupPlace::BelowRow2;
	}
	else if (TutorialStep == 22 || TutorialStep == 23)
	{
		Place = ETutorialPopupPlace::AboveRow2;
	}
	else if ((TutorialStep >= 7 && TutorialStep <= 9) || (TutorialStep >= 12 && TutorialStep <= 14)
		|| (TutorialStep >= 18 && TutorialStep <= 20) || (TutorialStep >= 24 && TutorialStep <= 26)
		|| (TutorialStep >= 28 && TutorialStep <= 30))
	{
		Place = TutorialStep == 29 ? ETutorialPopupPlace::CellWindowEliminate : ETutorialPopupPlace::CellWindow;
	}
	PlaceTutorialPopupAt(TutorialPopup.Get(), Grid, ScreenCanvas, Place);
}

void UGamePanelWidget::PlaceTutorialPopupAt(UTutorialPopup* Popup, UGridPanel* Grid, UCanvasPanel* ScreenCanvas, ETutorialPopupPlace Place,
	float RaiseRows)
{
	UCanvasPanelSlot* PopupSlot = Popup ? Cast<UCanvasPanelSlot>(Popup->Slot) : nullptr;
	if (!PopupSlot)
	{
		return;
	}
	// Each popup goes in an area of the screen (in the screen canvas' units), centered across it as wide as fits (up to
	// a place's limit), at a height it prefers:
	// - RightOfGrid: right of the grid (up to 620), level with the grid's middle, so the grid stays in view
	// - Screen: the whole screen (up to 1180), over the grid, a little above the middle, clear of the clue panels'
	//   corners
	// - ClueCloseUp: right of the vertical clues and below the grid's second row, in its middle
	const FGeometry& CanvasGeometry = ScreenCanvas->GetCachedGeometry();
	const FGeometry& GridGeometry = Grid->GetCachedGeometry();
	const FVector2D CanvasSize = CanvasGeometry.GetLocalSize();
	const FVector2D GridSize = GridGeometry.GetLocalSize();
	const FVector2D GridTopLeft = CanvasGeometry.AbsoluteToLocal(GridGeometry.LocalToAbsolute(FVector2D::ZeroVector));
	const FVector2D GridBottomRight = CanvasGeometry.AbsoluteToLocal(GridGeometry.LocalToAbsolute(GridSize));
	int32 Rows = 0;
	for (UWidget* Cell : Grid->GetAllChildren())
	{
		if (const UGridSlot* CellSlot = Cast<UGridSlot>(Cell->Slot))
		{
			Rows = FMath::Max(Rows, CellSlot->GetRow() + 1);
		}
	}
	constexpr float Margin = 30.f;
	FBox2D Area(FVector2D::ZeroVector, CanvasSize);
	float MaxWidth = 1180.f;
	float PreferredY = CanvasSize.Y * .42f;
	if (Place == ETutorialPopupPlace::RightOfGrid)
	{
		Area.Min.X = GridBottomRight.X;
		MaxWidth = 620.f;
		PreferredY = (GridTopLeft.Y + GridBottomRight.Y) * .5f;
	}
	else if (Place == ETutorialPopupPlace::Bottom)
	{
		// The solved grid: across the screen, at its bottom
		PreferredY = CanvasSize.Y;
	}
	else if (Place == ETutorialPopupPlace::ClueCloseUp || Place == ETutorialPopupPlace::BelowGridRightOfClues
		|| Place == ETutorialPopupPlace::BelowRow2)
	{
		// Right of the vertical clues themselves (their panel is wider than they are); BelowRow2 as wide as the screen
		// allows
		const bool bRightOfClues = Place != ETutorialPopupPlace::BelowRow2;
		for (const UWidget* Clue : bRightOfClues ? GetShownClues(TEXT("VerticalCluePanel"), true) : TArray<UWidget*>())
		{
			const FGeometry& ClueGeometry = Clue->GetCachedGeometry();
			Area.Min.X = FMath::Max(Area.Min.X,
				CanvasGeometry.AbsoluteToLocal(ClueGeometry.LocalToAbsolute(FVector2D(ClueGeometry.GetLocalSize().X, 0.f))).X);
		}
		Area.Min.Y = GridTopLeft.Y + (GridBottomRight.Y - GridTopLeft.Y) * FMath::Min(2, Rows) / FMath::Max(Rows, 1);
		// Below the grid's second row: in the middle of the space there (ClueCloseUp), or just under the row
		PreferredY = Place == ETutorialPopupPlace::ClueCloseUp ? Area.GetCenter().Y : Area.Min.Y;
		// Below the whole grid, just under it (clear of a circle round a whole column)
		if (Place == ETutorialPopupPlace::BelowGridRightOfClues)
		{
			Area.Min.Y = GridBottomRight.Y;
			PreferredY = Area.Min.Y;
		}
	}
	else if (Place == ETutorialPopupPlace::AboveRow2)
	{
		// At the top of the screen, above the grid's second row
		Area.Max.Y = GridTopLeft.Y + (GridBottomRight.Y - GridTopLeft.Y) * FMath::Min(1, Rows) / FMath::Max(Rows, 1);
		PreferredY = Area.Min.Y;
	}
	else if (Place == ETutorialPopupPlace::CellWindow || Place == ETutorialPopupPlace::CellWindowEliminate)
	{
		// The cell window fills most of the screen: over its bottom row of buttons, right of Confirm (Reset All and
		// Eliminate, which take no input in this step), clear of its icons and of Confirm
		const UUserWidget* Dialog = GetCellDialog();
		if (const UWidget* Confirm = Dialog ? Dialog->GetWidgetFromName(TEXT("SizeBox_Confirm")) : nullptr)
		{
			const FGeometry& ConfirmGeometry = Confirm->GetCachedGeometry();
			const FVector2D ConfirmTopLeft = CanvasGeometry.AbsoluteToLocal(ConfirmGeometry.LocalToAbsolute(FVector2D::ZeroVector));
			const FVector2D ConfirmBottomRight =
				CanvasGeometry.AbsoluteToLocal(ConfirmGeometry.LocalToAbsolute(ConfirmGeometry.GetLocalSize()));
			Area = FBox2D(FVector2D(ConfirmBottomRight.X, ConfirmTopLeft.Y), FVector2D(CanvasSize.X, ConfirmBottomRight.Y));
			if (const UWidget* Eliminate = Dialog->GetWidgetFromName(TEXT("SizeBox_Eliminate")))
			{
				const FGeometry& EliminateGeometry = Eliminate->GetCachedGeometry();
				Area.Max.X = CanvasGeometry.AbsoluteToLocal(EliminateGeometry.LocalToAbsolute(EliminateGeometry.GetLocalSize())).X;
				// An elimination's Eliminate step: over Confirm and Reset All instead, left of Eliminate (which takes input)
				if (Place == ETutorialPopupPlace::CellWindowEliminate)
				{
					Area.Min.X = ConfirmTopLeft.X;
					Area.Max.X = CanvasGeometry.AbsoluteToLocal(EliminateGeometry.LocalToAbsolute(FVector2D::ZeroVector)).X;
				}
			}
		}
		PreferredY = Area.GetCenter().Y;
	}
	const FVector2D AreaSize = Area.GetSize();
	Popup->SetWidth(FMath::Clamp((float)AreaSize.X - Margin * 2.f, 200.f, MaxWidth));
	// Kept inside the area top to bottom: a tall popup moves off its preferred height rather than past the area's edge
	const float HalfHeight = Popup->GetDesiredSize().Y * .5f;
	const float MiddleY = HalfHeight * 2.f + Margin * 2.f >= AreaSize.Y ? (float)Area.GetCenter().Y
		: FMath::Clamp(PreferredY, (float)Area.Min.Y + HalfHeight + Margin, (float)Area.Max.Y - HalfHeight - Margin);
	// Raised by part of a row (a lesson step's RaiseRows), not past the top of the screen
	const float RowHeight = (GridBottomRight.Y - GridTopLeft.Y) / FMath::Max(Rows, 1);
	const float RaisedY = FMath::Max(MiddleY - RaiseRows * RowHeight, HalfHeight + Margin);
	const FVector2D Position(Area.GetCenter().X, RaiseRows > 0.f ? RaisedY : MiddleY);
	PopupSlot->SetAnchors(FAnchors(0.f, 0.f));
	PopupSlot->SetAlignment(FVector2D(.5f, .5f));
	if (!PopupSlot->GetPosition().Equals(Position, .5f))
	{
		PopupSlot->SetPosition(Position);
	}
}

namespace
{
	/** The tutorial puzzles' icon names (<icon id="Heart"/>) by row and icon (UCampaignSubsystem's TutorialIcons) */
	const TCHAR* const TutorialIconNames[4][4] = {
		{ TEXT("Heart"), TEXT("Triangle"), TEXT("Star"), TEXT("Crescent") },
		{ TEXT("Dragon"), TEXT("Unicorn"), TEXT("Phoenix"), TEXT("Griffin") },
		{ TEXT("Butterfly"), TEXT("Bee"), TEXT("Ladybug"), TEXT("Snail") },
		{ TEXT("Apple"), TEXT("Orange"), TEXT("Pear"), TEXT("Peach") },
	};

	const TCHAR* GetTutorialIconName(int32 Row, int32 Icon)
	{
		return Row >= 0 && Row < 4 && Icon >= 0 && Icon < 4 ? TutorialIconNames[Row][Icon] : nullptr;
	}

	/** A lesson tutorial's first step: "This is a '<name>' clue. <description>" ("an" before a vowel) */
	FText MakeLessonClueIntro(ECampaignLesson Lesson)
	{
		const FText Name = UCampaignTree::GetLessonDisplayName(Lesson);
		const FString NameString = Name.ToString();
		const bool bVowel = NameString.Len() > 0 && FCString::Strchr(TEXT("AEIOUaeiou"), NameString[0]) != nullptr;
		return FText::Format(bVowel
			? NSLOCTEXT("LessonTutorial", "AutoClueAn", "This is an '{0}' clue. {1}")
			: NSLOCTEXT("LessonTutorial", "AutoClue", "This is a '{0}' clue. {1}"),
			Name, UCampaignTree::GetClueTypeDescription(Lesson));
	}

	/** A clue's or hint's help as a tutorial popup's rich text: its icons inline (<icon id="Heart"/>), its pieces with
	 *  spaces between them (none before punctuation) */
	FString ClueHelpToRichText(const FClueHelp& Help)
	{
		FString Text;
		for (const FClueHelpSegment& Segment : Help.Segments)
		{
			FString Piece;
			if (Segment.Type == EClueHelpSegementType::Icon)
			{
				const TCHAR* Name = GetTutorialIconName(Segment.IconRow, Segment.IconColumn);
				Piece = Name ? FString::Printf(TEXT("<icon id=\"%s\"/>"), Name) : FString(TEXT("?"));
			}
			else
			{
				Piece = Segment.Text.TrimStartAndEnd();
			}
			if (Piece.IsEmpty())
			{
				continue;
			}
			const bool bPunctuation = Segment.Type == EClueHelpSegementType::Text && FString(TEXT(".,;:!?)")).Contains(Piece.Left(1));
			if (!Text.IsEmpty() && !bPunctuation)
			{
				Text += TEXT(" ");
			}
			Text += Piece;
		}
		return Text;
	}

	/**
	 * A lesson tutorial's hand-written steps, for its puzzle (UCampaignSubsystem::GetLessonTutorialSeed); none: its steps
	 * come from the hints (UGamePanelWidget::MakeLessonTutorialStep). Game Basics (seed 10), columns and rows from 1: row
	 * 1 Star, Triangle, Heart; row 2 Unicorn, Dragon, Phoenix; row 3 Butterfly, Bee, Ladybug (the solution); the ladybug
	 * is given, and the dragon is ruled out of column 1. Its first vertical clue says the star and the unicorn share a
	 * column, its second the heart and the ladybug, its third the dragon and the bee.
	 */
	TArray<FLessonTutorialStep> GetLessonTutorialSteps(ECampaignLesson Lesson)
	{
		TArray<FLessonTutorialStep> Steps;
		if (Lesson == ECampaignLesson::VerticalTwo)
		{
			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { FLessonTutorialFocus{ 1 } };
			Clue.Message = NSLOCTEXT("LessonTutorial", "SameColumnClue",
				"This is a 'Same Column' clue. It describes two icons that are both in the same column.");

			FLessonTutorialStep& Heart = Steps.AddDefaulted_GetRef();
			Heart.Focus = { FLessonTutorialFocus{ 1 }, FLessonTutorialFocus{ INDEX_NONE, 2, 0, 2 } };
			Heart.Message = NSLOCTEXT("LessonTutorial", "SameColumnHeart",
				"We know the location of the <icon id=\"Ladybug\"/>, the <icon id=\"Heart\"/> is in the same column. Set the "
				"<icon id=\"Heart\"/> in the same column as the <icon id=\"Ladybug\"/>");
			Heart.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Heart.Row = 0;
			Heart.Column = 2;
			Heart.Icon = TEXT("Heart");

			FLessonTutorialStep& Bee = Steps.AddDefaulted_GetRef();
			Bee.Focus = { FLessonTutorialFocus{ 2 }, FLessonTutorialFocus{ INDEX_NONE, 0, 1, 2 } };
			Bee.Message = NSLOCTEXT("LessonTutorial", "SameColumnBee",
				"The <icon id=\"Dragon\"/> is in the same column as the <icon id=\"Bee\"/>\nThere is no <icon id=\"Dragon\"/> "
				"here, so the <icon id=\"Bee\"/> can't be in this column either. Eliminate the <icon id=\"Bee\"/> from this column.");
			Bee.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Bee.Row = 2;
			Bee.Column = 0;
			Bee.Icon = TEXT("Bee");
			Bee.bEliminate = true;
			Bee.IconIndex = 1;

			FLessonTutorialStep& Dragon = Steps.AddDefaulted_GetRef();
			Dragon.Focus = { FLessonTutorialFocus{ 2 }, FLessonTutorialFocus{ INDEX_NONE, 1, 0, 2 } };
			Dragon.Message = NSLOCTEXT("LessonTutorial", "SameColumnDragon",
				"Now we know the <icon id=\"Bee\"/> is in the center column. Set the <icon id=\"Dragon\"/> here too.");
			Dragon.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Dragon.Row = 1;
			Dragon.Column = 1;
			Dragon.Icon = TEXT("Dragon");

			FLessonTutorialStep& Unicorn = Steps.AddDefaulted_GetRef();
			Unicorn.Focus = { FLessonTutorialFocus{ 0 }, FLessonTutorialFocus{ INDEX_NONE, 2, 0, 1 } };
			Unicorn.Message = NSLOCTEXT("LessonTutorial", "SameColumnUnicorn",
				"The <icon id=\"Unicorn\"/> is in the column with the <icon id=\"Star\"/>\nThe <icon id=\"Star\"/> can't be in this "
				"column because the <icon id=\"Heart\"/> already is. Eliminate the <icon id=\"Unicorn\"/> from this column.");
			Unicorn.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Unicorn.Row = 1;
			Unicorn.Column = 2;
			Unicorn.Icon = TEXT("Unicorn");
			Unicorn.bEliminate = true;
			Unicorn.IconIndex = 1;

			FLessonTutorialStep& Star = Steps.AddDefaulted_GetRef();
			Star.Focus = { FLessonTutorialFocus{ 0 }, FLessonTutorialFocus{ INDEX_NONE, 0, 0, 1 } };
			Star.Message = NSLOCTEXT("LessonTutorial", "SameColumnStar",
				"Now we know where the <icon id=\"Unicorn\"/> is, set the <icon id=\"Star\"/> in the same column.");
			Star.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Star.Row = 0;
			Star.Column = 0;
			Star.Icon = TEXT("Star");

			// That solves the puzzle
			FLessonTutorialStep& Solved = Steps.AddDefaulted_GetRef();
			Solved.Focus = { FLessonTutorialFocus{} };
			Solved.Message = NSLOCTEXT("LessonTutorial", "SameColumnSolved",
				"You now understand the basics of how to use the 'Same Column' clue.");
			Solved.Place = ETutorialPopupPlace::Bottom;
			Solved.bFinal = true;
		}
		else if (Lesson == ECampaignLesson::VerticalThree)
		{
			// Three in a Column (seed 27), columns and rows from 1: row 1 Triangle, Star, Heart; row 2 Unicorn, Dragon,
			// Phoenix; row 3 Butterfly, Bee, Ladybug (the solution). The dragon is given; the ladybug and the star are ruled
			// out of column 1. Its Three in a Column clue: the heart, the phoenix and the ladybug share a column
			FLessonTutorialFocus LessonClue;
			LessonClue.LessonClueIndex = 0;
			const FLessonTutorialFocus Column1{ INDEX_NONE, 0, 0, 2 };
			const FLessonTutorialFocus Column3{ INDEX_NONE, 2, 0, 2 };

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { LessonClue };
			Clue.Message = NSLOCTEXT("LessonTutorial", "ThreeColumnClue",
				"This is a 'Three in a Column' clue. It describes three icons that are all in the same column.");

			FLessonTutorialStep& Heart = Steps.AddDefaulted_GetRef();
			Heart.Focus = { LessonClue, Column1 };
			Heart.Message = NSLOCTEXT("LessonTutorial", "ThreeColumnHeart",
				"The <icon id=\"Heart\"/> is in the same column as the <icon id=\"Ladybug\"/>\nThe <icon id=\"Ladybug\"/> "
				"can't be in this column, so the <icon id=\"Heart\"/> can't be either. Eliminate the <icon id=\"Heart\"/> from this column.");
			Heart.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Heart.Row = 0;
			Heart.Column = 0;
			Heart.Icon = TEXT("Heart");
			Heart.bEliminate = true;
			Heart.IconIndex = 0;

			FLessonTutorialStep& Phoenix = Steps.AddDefaulted_GetRef();
			Phoenix.Focus = { LessonClue, Column1 };
			Phoenix.Message = NSLOCTEXT("LessonTutorial", "ThreeColumnPhoenix",
				"The <icon id=\"Phoenix\"/> is in the same column as the <icon id=\"Heart\"/> and the <icon id=\"Ladybug\"/>\n"
				"Neither of them can be in this column, so the <icon id=\"Phoenix\"/> can't be either. Eliminate the "
				"<icon id=\"Phoenix\"/> from this column.");
			Phoenix.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Phoenix.Row = 1;
			Phoenix.Column = 0;
			Phoenix.Icon = TEXT("Phoenix");
			Phoenix.bEliminate = true;
			Phoenix.IconIndex = 2;

			// That leaves the phoenix only column 3: the heart, then the ladybug (only the step's cell takes input, so the
			// message says which first)
			FLessonTutorialStep& SetHeart = Steps.AddDefaulted_GetRef();
			SetHeart.Focus = { LessonClue, Column3 };
			SetHeart.Message = NSLOCTEXT("LessonTutorial", "ThreeColumnSetHeart",
				"Now we know the <icon id=\"Phoenix\"/> is in this column, so the <icon id=\"Heart\"/> and the "
				"<icon id=\"Ladybug\"/> are too. Set the <icon id=\"Heart\"/> first.");
			SetHeart.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			SetHeart.Row = 0;
			SetHeart.Column = 2;
			SetHeart.Icon = TEXT("Heart");

			FLessonTutorialStep& SetLadybug = Steps.AddDefaulted_GetRef();
			SetLadybug.Focus = { LessonClue, Column3 };
			SetLadybug.Message = NSLOCTEXT("LessonTutorial", "ThreeColumnSetLadybug",
				"Now set the <icon id=\"Ladybug\"/> in this column too.");
			SetLadybug.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			SetLadybug.Row = 2;
			SetLadybug.Column = 2;
			SetLadybug.Icon = TEXT("Ladybug");

			// That solves the puzzle (the rest of rows 1 and 3 follow on their own)
			FLessonTutorialStep& Solved = Steps.AddDefaulted_GetRef();
			Solved.Focus = { FLessonTutorialFocus{} };
			Solved.Message = NSLOCTEXT("LessonTutorial", "ThreeColumnSolved",
				"You now understand the basics of how to use the 'Three in a Column' clue.");
			Solved.Place = ETutorialPopupPlace::Bottom;
			Solved.bFinal = true;
		}
		else if (Lesson == ECampaignLesson::NextTo)
		{
			// Next To (seed 1041), columns and rows from 1: row 1 Star, Heart, Triangle; row 2 Unicorn, Dragon, Phoenix; row
			// 3 Bee, Ladybug, Butterfly (the solution). The butterfly is given. Its Next To clues in the puzzle's order:
			// dragon and ladybug, dragon and heart, unicorn and heart, butterfly and ladybug
			FLessonTutorialFocus ButterflyClue;
			ButterflyClue.LessonClueIndex = 3;
			FLessonTutorialFocus DragonClue;
			DragonClue.LessonClueIndex = 0;

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ButterflyClue };
			Clue.Message = MakeLessonClueIntro(Lesson);

			FLessonTutorialStep& Ladybug = Steps.AddDefaulted_GetRef();
			FLessonTutorialFocus Row3Right{ INDEX_NONE, 1, 2, 2 };
			Row3Right.LastColumn = 2;
			Ladybug.Focus = { ButterflyClue, Row3Right };
			Ladybug.Message = NSLOCTEXT("LessonTutorial", "NextToLadybug",
				"<icon id=\"Ladybug\"/> is next to the <icon id=\"Butterfly\"/>\nWe know where the <icon id=\"Butterfly\"/> is, "
				"set the <icon id=\"Ladybug\"/> next to it.");
			Ladybug.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Ladybug.Row = 2;
			Ladybug.Column = 1;
			Ladybug.Icon = TEXT("Ladybug");

			// The center cell, then off it to row 3's outer cells (no ladybug either side)
			FLessonTutorialStep& Dragon = Steps.AddDefaulted_GetRef();
			FLessonTutorialFocus Row3Left{ INDEX_NONE, 0, 2, 2 };
			Row3Left.After = 1;
			FLessonTutorialFocus Row3Last{ INDEX_NONE, 2, 2, 2 };
			Row3Last.After = 1;
			Dragon.Focus = { DragonClue, FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 }, Row3Left, Row3Last };
			Dragon.Message = NSLOCTEXT("LessonTutorial", "NextToDragon",
				"<icon id=\"Dragon\"/> is next to the <icon id=\"Ladybug\"/>\nThere is no <icon id=\"Ladybug\"/> left or right "
				"of the center column so the <icon id=\"Dragon\"/> can't be here. Eliminate the <icon id=\"Dragon\"/> from the "
				"center column.");
			Dragon.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Dragon.Row = 1;
			Dragon.Column = 1;
			Dragon.Icon = TEXT("Dragon");
			Dragon.bEliminate = true;
			Dragon.IconIndex = 0;

			// The dragon / heart clue: no dragon in the center column, so no heart in column 1, nor in column 3
			FLessonTutorialFocus HeartClue;
			HeartClue.LessonClueIndex = 1;
			FLessonTutorialStep& Heart = Steps.AddDefaulted_GetRef();
			Heart.Focus = { HeartClue, FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 } };
			Heart.Message = NSLOCTEXT("LessonTutorial", "NextToHeart",
				"There's no <icon id=\"Dragon\"/> next to this column, so the <icon id=\"Heart\"/> can't be here\nEliminate the "
				"<icon id=\"Heart\"/> from this cell.");
			Heart.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Heart.Row = 0;
			Heart.Column = 0;
			Heart.Icon = TEXT("Heart");
			Heart.bEliminate = true;
			Heart.IconIndex = 0;

			FLessonTutorialStep LastHeart = Heart;
			LastHeart.Focus = { HeartClue, FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 } };
			LastHeart.Column = 2;
			Steps.Add(LastHeart);

			// The unicorn / heart clue and the center cell, then off it to row 1's outer cells (no heart either side), as the
			// dragon's step
			FLessonTutorialFocus UnicornClue;
			UnicornClue.LessonClueIndex = 2;
			FLessonTutorialFocus Row1Left{ INDEX_NONE, 0, 0, 0 };
			Row1Left.After = 1;
			FLessonTutorialFocus Row1Last{ INDEX_NONE, 2, 0, 0 };
			Row1Last.After = 1;
			FLessonTutorialStep& Unicorn = Steps.AddDefaulted_GetRef();
			Unicorn.Focus = { UnicornClue, FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 }, Row1Left, Row1Last };
			Unicorn.Message = NSLOCTEXT("LessonTutorial", "NextToUnicorn",
				"<icon id=\"Unicorn\"/> is next to the <icon id=\"Heart\"/>\nThere is no <icon id=\"Heart\"/> left or right "
				"of the center column so the <icon id=\"Unicorn\"/> can't be here. Eliminate the <icon id=\"Unicorn\"/> from the "
				"center column.");
			Unicorn.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Unicorn.Row = 1;
			Unicorn.Column = 1;
			Unicorn.Icon = TEXT("Unicorn");
			Unicorn.bEliminate = true;
			Unicorn.IconIndex = 1;

			// The ending, before the puzzle is solved (the rest comes from its vertical clue, not the lesson's)
			FLessonTutorialStep& Done = Steps.AddDefaulted_GetRef();
			Done.Focus = { FLessonTutorialFocus{} };
			Done.Message = FText::Format(NSLOCTEXT("LessonTutorial", "AutoSolved", "You now understand the basics of how to use the '{0}' clue."),
				UCampaignTree::GetLessonDisplayName(Lesson));
			Done.Place = ETutorialPopupPlace::Bottom;
			Done.bFinal = true;
		}
		else if (Lesson == ECampaignLesson::DirectlyLeftOf)
		{
			// Directly Left Of (seed 14), columns and rows from 1: row 1 Star, Triangle, Heart; row 2 Dragon, Unicorn,
			// Phoenix; row 3 Bee, Ladybug, Butterfly (the solution). The unicorn is given. Its clues in the puzzle's order: the
			// bee directly left of the triangle, the star of the ladybug, the triangle of the heart, the ladybug of the phoenix
			const auto ClueOf = [](int32 Index)
			{
				FLessonTutorialFocus Focus;
				Focus.LessonClueIndex = Index;
				return Focus;
			};
			// A step on the clue and a cell, setting or eliminating Icon (its index in the row: IconIndex) there
			const auto CellStep = [&Steps, &ClueOf](int32 ClueIndex, int32 Row, int32 Column, const TCHAR* Icon, int32 IconIndex,
				bool bEliminate, const FText& Message)
			{
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { ClueOf(ClueIndex), FLessonTutorialFocus{ INDEX_NONE, Column, Row, Row } };
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = Row;
				Step.Column = Column;
				Step.Icon = Icon;
				Step.bEliminate = bEliminate;
				Step.IconIndex = IconIndex;
			};

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ClueOf(0) };
			Clue.Message = MakeLessonClueIntro(Lesson);

			CellStep(0, 0, 0, TEXT("Triangle"), 1, true, NSLOCTEXT("LessonTutorial", "LeftOfTriangle",
				"There is no column left of this one. <icon id=\"Bee\"/> can't be left of here, so <icon id=\"Triangle\"/> "
				"can't be here. Eliminate <icon id=\"Triangle\"/> from this cell."));
			CellStep(0, 2, 2, TEXT("Bee"), 1, true, NSLOCTEXT("LessonTutorial", "LeftOfBee",
				"There is no column right of this one. <icon id=\"Triangle\"/> can't be right of here, so <icon id=\"Bee\"/> "
				"can't be here. Eliminate <icon id=\"Bee\"/> from this cell."));
			CellStep(1, 2, 0, TEXT("Ladybug"), 2, true, NSLOCTEXT("LessonTutorial", "LeftOfLadybug",
				"There is no column left of this one. <icon id=\"Star\"/> can't be left of here, so <icon id=\"Ladybug\"/> "
				"can't be here. Eliminate <icon id=\"Ladybug\"/> from this cell."));
			CellStep(1, 0, 2, TEXT("Star"), 2, true, NSLOCTEXT("LessonTutorial", "LeftOfStar",
				"There is no column right of this one. <icon id=\"Ladybug\"/> can't be right of here, so <icon id=\"Star\"/> "
				"can't be here. Eliminate <icon id=\"Star\"/> from this cell."));
			// The triangle out of column 3 too (the heart can't be right of it): that places it in the middle
			CellStep(2, 0, 2, TEXT("Triangle"), 1, true, NSLOCTEXT("LessonTutorial", "LeftOfTriangleLast",
				"There is no column right of this one. <icon id=\"Heart\"/> can't be right of here, so <icon id=\"Triangle\"/> "
				"can't be here. Eliminate <icon id=\"Triangle\"/> from this cell."));
			CellStep(0, 2, 0, TEXT("Bee"), 1, false, NSLOCTEXT("LessonTutorial", "LeftOfBeeSet",
				"<icon id=\"Triangle\"/> is in the center column. <icon id=\"Bee\"/> is directly left of it, so "
				"<icon id=\"Bee\"/> goes here. Set <icon id=\"Bee\"/> in this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 });	// and the triangle
			CellStep(1, 2, 1, TEXT("Ladybug"), 2, false, NSLOCTEXT("LessonTutorial", "LeftOfLadybugSet",
				"<icon id=\"Star\"/> is in the first column. <icon id=\"Ladybug\"/> is directly right of it, so "
				"<icon id=\"Ladybug\"/> goes here. Set <icon id=\"Ladybug\"/> in this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 });	// and the star
			CellStep(3, 1, 2, TEXT("Phoenix"), 2, false, NSLOCTEXT("LessonTutorial", "LeftOfPhoenixSet",
				"<icon id=\"Ladybug\"/> is in the center column. <icon id=\"Phoenix\"/> is directly right of it, so "
				"<icon id=\"Phoenix\"/> goes here. Set <icon id=\"Phoenix\"/> in this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 });	// and the ladybug

			// That solves the puzzle
			FLessonTutorialStep& Solved = Steps.AddDefaulted_GetRef();
			Solved.Focus = { FLessonTutorialFocus{} };
			Solved.Message = FText::Format(NSLOCTEXT("LessonTutorial", "AutoSolved", "You now understand the basics of how to use the '{0}' clue."),
				UCampaignTree::GetLessonDisplayName(Lesson));
			Solved.Place = ETutorialPopupPlace::Bottom;
			Solved.bFinal = true;
		}
		else if (Lesson == ECampaignLesson::Span)
		{
			// Span (seed 8), columns and rows from 1: row 1 Triangle, Heart, Star; row 2 Phoenix, Dragon, Unicorn; row 3
			// Ladybug, Bee, Butterfly (the solution). The triangle is given. Its clues in the puzzle's order: the bee between
			// the star and the phoenix, the dragon between the unicorn and the triangle, the dragon between the ladybug and the
			// unicorn. These steps solve it; the generated one after them is the ending (no final step here)
			const auto ClueOf = [](int32 Index)
			{
				FLessonTutorialFocus Focus;
				Focus.LessonClueIndex = Index;
				return Focus;
			};
			// A step on the clue and a cell, setting or eliminating Icon (its index in the row: IconIndex) there
			const auto CellStep = [&Steps, &ClueOf](int32 ClueIndex, int32 Row, int32 Column, const TCHAR* Icon, int32 IconIndex,
				bool bEliminate, const FText& Message)
			{
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { ClueOf(ClueIndex), FLessonTutorialFocus{ INDEX_NONE, Column, Row, Row } };
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = Row;
				Step.Column = Column;
				Step.Icon = Icon;
				Step.bEliminate = bEliminate;
				Step.IconIndex = IconIndex;
			};

			// The second clue first: the dragon between the unicorn and the triangle
			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ClueOf(1) };
			Clue.Message = MakeLessonClueIntro(Lesson);

			CellStep(1, 1, 1, TEXT("Dragon"), 0, false, NSLOCTEXT("LessonTutorial", "SpanDragonSet",
				"<icon id=\"Dragon\"/> has <icon id=\"Unicorn\"/> and <icon id=\"Triangle\"/> on either side of it. "
				"<icon id=\"Triangle\"/> is in the first column, so <icon id=\"Dragon\"/> goes in the center column. "
				"Set <icon id=\"Dragon\"/> in this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 });	// and the triangle
			CellStep(1, 1, 2, TEXT("Unicorn"), 1, false, NSLOCTEXT("LessonTutorial", "SpanUnicornSet",
				"<icon id=\"Triangle\"/> is on the left of <icon id=\"Dragon\"/>, so <icon id=\"Unicorn\"/> is on its right. "
				"Set <icon id=\"Unicorn\"/> in this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 });	// and the triangle
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 });	// and the dragon
			CellStep(0, 2, 0, TEXT("Bee"), 1, true, NSLOCTEXT("LessonTutorial", "SpanBeeLeft",
				"There is no column left of this one. <icon id=\"Bee\"/> needs <icon id=\"Star\"/> and "
				"<icon id=\"Phoenix\"/> on either side of it, so <icon id=\"Bee\"/> can't be here. "
				"Eliminate <icon id=\"Bee\"/> from this cell."));
			CellStep(0, 2, 2, TEXT("Bee"), 1, true, NSLOCTEXT("LessonTutorial", "SpanBeeRight",
				"There is no column right of this one. <icon id=\"Bee\"/> needs <icon id=\"Star\"/> and "
				"<icon id=\"Phoenix\"/> on either side of it, so <icon id=\"Bee\"/> can't be here. "
				"Eliminate <icon id=\"Bee\"/> from this cell."));
			// That sets the bee in the middle (the phoenix is in column 1 already): the star goes on its right
			CellStep(0, 0, 2, TEXT("Star"), 2, false, NSLOCTEXT("LessonTutorial", "SpanStarSet",
				"<icon id=\"Phoenix\"/> is in the first column and <icon id=\"Bee\"/> is in the center column, so "
				"<icon id=\"Star\"/> goes on the other side of <icon id=\"Bee\"/>\n"
				"Set <icon id=\"Star\"/> in this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 });	// and the phoenix
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 });	// and the bee
			// The third clue: the ladybug on the dragon's other side from the unicorn
			CellStep(2, 2, 0, TEXT("Ladybug"), 2, false, NSLOCTEXT("LessonTutorial", "SpanLadybugSet",
				"<icon id=\"Ladybug\"/> and <icon id=\"Unicorn\"/> are on either side of <icon id=\"Dragon\"/>\n"
				"<icon id=\"Unicorn\"/> is in the last column, so <icon id=\"Ladybug\"/> goes in the first column. "
				"Set <icon id=\"Ladybug\"/> in this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 });	// and the unicorn
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 });	// and the dragon
		}
		else if (Lesson == ECampaignLesson::Edge)
		{
			// Edges (seed 32), columns and rows from 1: row 1 Star, Heart, Triangle; row 2 Phoenix, Dragon, Unicorn; row 3
			// Ladybug, Butterfly, Bee (the solution). Its clues in the puzzle's order: the butterfly not on the edge, the
			// dragon not on the edge, the triangle on the edge, the heart not on the edge. These first steps, then the generated ones (no final step here)
			FLessonTutorialFocus ButterflyClue;
			ButterflyClue.LessonClueIndex = 0;

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ButterflyClue };
			Clue.Message = MakeLessonClueIntro(Lesson);

			// Each of these out of both end columns: the butterfly (row 3), then the dragon (row 2), both icon 0 of their row
			const TCHAR* const NotEdgeIcons[] = { TEXT("Butterfly"), TEXT("Dragon") };
			for (int32 Which = 0; Which < 2; Which++)
			{
				const TCHAR* Icon = NotEdgeIcons[Which];
				FLessonTutorialFocus IconClue;
				IconClue.LessonClueIndex = Which;
				for (const int32 Column : { 0, 2 })
				{
					FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
					Step.Focus = { IconClue, FLessonTutorialFocus{ INDEX_NONE, Column, 2 - Which, 2 - Which } };
					Step.Message = FText::Format(Column == 0
						? NSLOCTEXT("LessonTutorial", "EdgeNotFirst",
							"<icon id=\"{0}\"/> is not on the edge, so it can't be in the first column\n"
							"Eliminate <icon id=\"{0}\"/> from this cell.")
						: NSLOCTEXT("LessonTutorial", "EdgeNotLast",
							"<icon id=\"{0}\"/> is not on the edge, so it can't be in the last column either\n"
							"Eliminate <icon id=\"{0}\"/> from this cell."), FText::FromString(Icon));
					Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
					Step.Row = 2 - Which;
					Step.Column = Column;
					Step.Icon = Icon;
					Step.bEliminate = true;
					Step.IconIndex = 0;
				}
			}

			// The triangle (row 1, icon 1) on the edge: not in the middle
			FLessonTutorialFocus TriangleClue;
			TriangleClue.LessonClueIndex = 2;
			FLessonTutorialStep& Triangle = Steps.AddDefaulted_GetRef();
			Triangle.Focus = { TriangleClue, FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 } };
			Triangle.Message = NSLOCTEXT("LessonTutorial", "EdgeTriangleMiddle",
				"<icon id=\"Triangle\"/> is on the edge, so it can't be in the center column\n"
				"Eliminate <icon id=\"Triangle\"/> from this cell.");
			Triangle.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Triangle.Row = 0;
			Triangle.Column = 1;
			Triangle.Icon = TEXT("Triangle");
			Triangle.bEliminate = true;
			Triangle.IconIndex = 1;
		}
		else if (Lesson == ECampaignLesson::ThreeNot)
		{
			// Not in Stack (seed 10), columns and rows from 1: row 1 Star, Heart, Triangle; row 2 Dragon, Phoenix, Unicorn;
			// row 3 Butterfly, Bee, Ladybug (the solution). The ladybug is given. Its first clue: the triangle over the
			// ladybug, with no phoenix between them. These first steps, then the generated ones (no final step here)
			FLessonTutorialFocus StackClue;
			StackClue.LessonClueIndex = 0;

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { StackClue };
			Clue.Message = MakeLessonClueIntro(Lesson);

			FLessonTutorialStep& Triangle = Steps.AddDefaulted_GetRef();
			Triangle.Focus = { StackClue, FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 }, FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 } };
			Triangle.Message = NSLOCTEXT("LessonTutorial", "StackTriangleSet",
				"<icon id=\"Triangle\"/> is in the same column as <icon id=\"Ladybug\"/>\n"
				"Set <icon id=\"Triangle\"/> in this cell.");
			Triangle.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Triangle.Row = 0;
			Triangle.Column = 2;
			Triangle.Icon = TEXT("Triangle");
			Triangle.bEliminate = false;
			Triangle.IconIndex = 1;

			FLessonTutorialStep& Phoenix = Steps.AddDefaulted_GetRef();
			Phoenix.Focus = { StackClue, FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 },
				FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 } };
			Phoenix.Message = NSLOCTEXT("LessonTutorial", "StackPhoenix",
				"<icon id=\"Phoenix\"/> is not in the column with <icon id=\"Triangle\"/> and <icon id=\"Ladybug\"/>\n"
				"Eliminate <icon id=\"Phoenix\"/> from this cell.");
			Phoenix.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Phoenix.Row = 1;
			Phoenix.Column = 2;
			Phoenix.Icon = TEXT("Phoenix");
			Phoenix.bEliminate = true;
			Phoenix.IconIndex = 2;

			// Its second clue: the unicorn over the ladybug, with no heart above them
			FLessonTutorialFocus UnicornClue;
			UnicornClue.LessonClueIndex = 1;
			FLessonTutorialStep& Unicorn = Steps.AddDefaulted_GetRef();
			Unicorn.Focus = { UnicornClue, FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 } };
			Unicorn.Message = NSLOCTEXT("LessonTutorial", "StackUnicornSet",
				"<icon id=\"Unicorn\"/> is in the same column as <icon id=\"Ladybug\"/>\n"
				"Set <icon id=\"Unicorn\"/> in this cell.");
			Unicorn.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Unicorn.Row = 1;
			Unicorn.Column = 2;
			Unicorn.Icon = TEXT("Unicorn");
			Unicorn.bEliminate = false;
			Unicorn.IconIndex = 1;

			// Its third clue: the heart over the phoenix, with no butterfly below them. The butterfly is in column 1 (row 3
			// had only it left there), so neither is: the phoenix (as the generated step), then the heart
			FLessonTutorialFocus ButterflyClue;
			ButterflyClue.LessonClueIndex = 2;
			FLessonTutorialStep& Phoenix2 = Steps.AddDefaulted_GetRef();
			Phoenix2.Focus = { ButterflyClue, FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 0, 2, 2 } };
			Phoenix2.Message = NSLOCTEXT("LessonTutorial", "StackPhoenixButterfly",
				"<icon id=\"Butterfly\"/> is in this column, so <icon id=\"Phoenix\"/> can't be here\n"
				"Eliminate the <icon id=\"Phoenix\"/> from this cell.");
			Phoenix2.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Phoenix2.Row = 1;
			Phoenix2.Column = 0;
			Phoenix2.Icon = TEXT("Phoenix");
			Phoenix2.bEliminate = true;
			Phoenix2.IconIndex = 2;

			FLessonTutorialStep& Heart = Steps.AddDefaulted_GetRef();
			Heart.Focus = { ButterflyClue, FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 }, FLessonTutorialFocus{ INDEX_NONE, 0, 2, 2 } };
			Heart.Message = NSLOCTEXT("LessonTutorial", "StackHeartButterfly",
				"<icon id=\"Butterfly\"/> is in this column, so <icon id=\"Heart\"/> can't be here\n"
				"Eliminate the <icon id=\"Heart\"/> from this cell.");
			Heart.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Heart.Row = 0;
			Heart.Column = 0;
			Heart.Icon = TEXT("Heart");
			Heart.bEliminate = true;
			Heart.IconIndex = 0;
		}
		else if (Lesson == ECampaignLesson::NotNextTo)
		{
			// Not Next To (seed 13), columns and rows from 1: row 1 Star, Triangle, Heart; row 2 Unicorn, Dragon, Phoenix;
			// row 3 Ladybug, Butterfly, Bee (the solution). The heart is given. Its Not Next To clues in the puzzle's order:
			// the butterfly and the triangle, the dragon and the butterfly, the phoenix and the heart, the heart and the
			// star. The generated steps, each also circling the icon it follows from, up to the dragon placed; then the
			// ending (the rest needs its vertical clue)
			const auto ClueOf = [](int32 Index)
			{
				FLessonTutorialFocus Focus;
				Focus.LessonClueIndex = Index;
				return Focus;
			};
			// Eliminating Icon (its index in the row: IconIndex) from a cell, from the clue, circling the cell of the icon
			// (ByRow, ByColumn) it follows from too
			const auto Eliminate = [&Steps, &ClueOf](int32 ClueIndex, int32 Row, int32 Column, const TCHAR* Icon, int32 IconIndex,
				int32 ByRow, int32 ByColumn, const FText& Message)
			{
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { ClueOf(ClueIndex), FLessonTutorialFocus{ INDEX_NONE, Column, Row, Row },
					FLessonTutorialFocus{ INDEX_NONE, ByColumn, ByRow, ByRow } };
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = Row;
				Step.Column = Column;
				Step.Icon = Icon;
				Step.bEliminate = true;
				Step.IconIndex = IconIndex;
			};

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ClueOf(2) };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			Eliminate(2, 1, 1, TEXT("Phoenix"), 2, 0, 2, NSLOCTEXT("LessonTutorial", "NotNextPhoenix",
				"<icon id=\"Heart\"/> is in column 3, so <icon id=\"Phoenix\"/> can't be here\n"
				"Eliminate the <icon id=\"Phoenix\"/> from this cell."));
			Eliminate(3, 0, 1, TEXT("Star"), 2, 0, 2, NSLOCTEXT("LessonTutorial", "NotNextStar",
				"Since <icon id=\"Heart\"/> is not next to <icon id=\"Star\"/>, <icon id=\"Star\"/> can't be in this column\n"
				"Eliminate the <icon id=\"Star\"/> from this cell."));
			// That leaves the triangle in column 2
			for (const int32 Column : { 0, 2 })
			{
				Eliminate(0, 2, Column, TEXT("Butterfly"), 0, 0, 1, NSLOCTEXT("LessonTutorial", "NotNextButterfly",
					"<icon id=\"Triangle\"/> is in column 2, so <icon id=\"Butterfly\"/> can't be here\n"
					"Eliminate the <icon id=\"Butterfly\"/> from this cell."));
			}
			// That leaves the butterfly in column 2
			for (const int32 Column : { 0, 2 })
			{
				Eliminate(1, 1, Column, TEXT("Dragon"), 0, 2, 1, NSLOCTEXT("LessonTutorial", "NotNextDragon",
					"<icon id=\"Butterfly\"/> is in column 2, so <icon id=\"Dragon\"/> can't be here\n"
					"Eliminate the <icon id=\"Dragon\"/> from this cell."));
			}

			// The ending, before the puzzle is solved
			FLessonTutorialStep& Done = Steps.AddDefaulted_GetRef();
			Done.Focus = { FLessonTutorialFocus{} };
			Done.Message = FText::Format(NSLOCTEXT("LessonTutorial", "AutoSolved", "You now understand the basics of how to use the '{0}' clue."),
				UCampaignTree::GetLessonDisplayName(Lesson));
			Done.Place = ETutorialPopupPlace::Bottom;
			Done.bFinal = true;
		}
		else if (Lesson == ECampaignLesson::SpanNotSide)
		{
			// Span With a Not (seed 6), columns and rows from 1: row 1 Triangle, Star, Heart; row 2 Phoenix, Dragon, Unicorn;
			// row 3 Butterfly, Bee, Ladybug (the solution). The butterfly is given. Its first clue: the bee with the butterfly
			// on one side and no phoenix on the other. This first step, then the generated ones (no final step here)
			FLessonTutorialFocus BeeClue;
			BeeClue.LessonClueIndex = 0;

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { BeeClue };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			FLessonTutorialStep& Bee = Steps.AddDefaulted_GetRef();
			Bee.Focus = { BeeClue, FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 }, FLessonTutorialFocus{ INDEX_NONE, 0, 2, 2 } };
			Bee.Message = NSLOCTEXT("LessonTutorial", "SpanNotBeeSet",
				"<icon id=\"Bee\"/> has <icon id=\"Butterfly\"/> on one side, and <icon id=\"Butterfly\"/> is in the first column\n"
				"Set <icon id=\"Bee\"/> in the center column.");
			Bee.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Bee.Row = 2;
			Bee.Column = 1;
			Bee.Icon = TEXT("Bee");
			Bee.bEliminate = false;
			Bee.IconIndex = 1;

			// The other side of the bee isn't the phoenix
			FLessonTutorialStep& Phoenix = Steps.AddDefaulted_GetRef();
			Phoenix.Focus = { BeeClue, FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 0, 2, 2 },
				FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 } };
			Phoenix.Message = NSLOCTEXT("LessonTutorial", "SpanNotPhoenix",
				"<icon id=\"Butterfly\"/> is in column 1, so <icon id=\"Phoenix\"/> can't be here\n"
				"Eliminate the <icon id=\"Phoenix\"/> from this cell.");
			Phoenix.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Phoenix.Row = 1;
			Phoenix.Column = 2;
			Phoenix.Icon = TEXT("Phoenix");
			Phoenix.bEliminate = true;
			Phoenix.IconIndex = 2;

			// Its second clue: the star with the ladybug (now in column 3) on one side and no heart on the other
			FLessonTutorialFocus StarClue;
			StarClue.LessonClueIndex = 1;
			FLessonTutorialStep& Star = Steps.AddDefaulted_GetRef();
			Star.Focus = { StarClue, FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 }, FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 } };
			Star.Message = NSLOCTEXT("LessonTutorial", "SpanNotStarSet",
				"<icon id=\"Star\"/> has <icon id=\"Ladybug\"/> on one side, and <icon id=\"Ladybug\"/> is in the last column\n"
				"Set <icon id=\"Star\"/> in the center column.");
			Star.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Star.Row = 0;
			Star.Column = 1;
			Star.Icon = TEXT("Star");
			Star.bEliminate = false;
			Star.IconIndex = 2;

			// The star's other side isn't the heart
			FLessonTutorialStep& Heart = Steps.AddDefaulted_GetRef();
			Heart.Focus = { StarClue, FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 }, FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 },
				FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 } };
			Heart.Message = NSLOCTEXT("LessonTutorial", "SpanNotHeart",
				"<icon id=\"Ladybug\"/> is in column 3, <icon id=\"Star\"/> is in column 2. The clue says that "
				"<icon id=\"Heart\"/> can't be in column 1. Eliminate <icon id=\"Heart\"/> here.");
			Heart.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Heart.Row = 0;
			Heart.Column = 0;
			Heart.Icon = TEXT("Heart");
			Heart.bEliminate = true;
			Heart.IconIndex = 0;

			// Its third clue: the star with the heart (now in column 3) on one side and no unicorn on the other
			FLessonTutorialFocus UnicornClue;
			UnicornClue.LessonClueIndex = 2;
			FLessonTutorialStep& Unicorn = Steps.AddDefaulted_GetRef();
			Unicorn.Focus = { UnicornClue, FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 },
				FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 } };
			Unicorn.Message = NSLOCTEXT("LessonTutorial", "SpanNotUnicorn",
				"<icon id=\"Heart\"/> is in column 3, <icon id=\"Star\"/> is in column 2. The clue says that "
				"<icon id=\"Unicorn\"/> can't be in column 1. Eliminate <icon id=\"Unicorn\"/> here.");
			Unicorn.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Unicorn.Row = 1;
			Unicorn.Column = 0;
			Unicorn.Icon = TEXT("Unicorn");
			Unicorn.bEliminate = true;
			Unicorn.IconIndex = 1;

			// Its fourth clue: the dragon with the phoenix on one side and no triangle on the other, so a column each side
			FLessonTutorialFocus DragonClue;
			DragonClue.LessonClueIndex = 3;
			FLessonTutorialStep& Dragon = Steps.AddDefaulted_GetRef();
			Dragon.Focus = { DragonClue, FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 } };
			Dragon.Message = NSLOCTEXT("LessonTutorial", "SpanNotDragon",
				"Column 1 has no column to its left. The clue says that <icon id=\"Dragon\"/> has a column on each side, "
				"so <icon id=\"Dragon\"/> can't be in column 1. Eliminate <icon id=\"Dragon\"/> here.");
			Dragon.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Dragon.Row = 1;
			Dragon.Column = 0;
			Dragon.Icon = TEXT("Dragon");
			Dragon.bEliminate = true;
			Dragon.IconIndex = 0;
		}
		else if (Lesson == ECampaignLesson::Gap)
		{
			// Gap (seed 11), columns and rows from 1: row 1 Star, Triangle, Heart; row 2 Dragon, Unicorn, Phoenix; row 3
			// Butterfly, Bee, Ladybug (the solution). The phoenix is given. Its clues in the puzzle's order: the phoenix and
			// the dragon, the butterfly and the heart, the dragon and the ladybug, the phoenix and the star. The generated
			// steps, each placement also circling the icon it follows from; they solve it
			const auto ClueOf = [](int32 Index)
			{
				FLessonTutorialFocus Focus;
				Focus.LessonClueIndex = Index;
				return Focus;
			};
			// Setting or eliminating Icon (its index in the row: IconIndex) in a cell, from the clue; ByRow: the row of an
			// icon to circle too (in ByColumn), or INDEX_NONE
			const auto CellStep = [&Steps, &ClueOf](int32 ClueIndex, int32 Row, int32 Column, const TCHAR* Icon, int32 IconIndex,
				bool bEliminate, int32 ByRow, int32 ByColumn, const FText& Message)
			{
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { ClueOf(ClueIndex), FLessonTutorialFocus{ INDEX_NONE, Column, Row, Row } };
				if (ByRow != INDEX_NONE)
				{
					Step.Focus.Add(FLessonTutorialFocus{ INDEX_NONE, ByColumn, ByRow, ByRow });
				}
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = Row;
				Step.Column = Column;
				Step.Icon = Icon;
				Step.bEliminate = bEliminate;
				Step.IconIndex = IconIndex;
			};

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ClueOf(0) };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			CellStep(0, 1, 0, TEXT("Dragon"), 0, false, 1, 2, NSLOCTEXT("LessonTutorial", "GapDragonSet",
				"<icon id=\"Phoenix\"/> is in column 3, so <icon id=\"Dragon\"/> goes here\n"
				"Set the <icon id=\"Dragon\"/> in this cell."));
			CellStep(1, 2, 1, TEXT("Butterfly"), 0, true, INDEX_NONE, INDEX_NONE, NSLOCTEXT("LessonTutorial", "GapButterflyMiddle",
				"Since <icon id=\"Butterfly\"/> and <icon id=\"Heart\"/> have exactly one column between them, "
				"<icon id=\"Butterfly\"/> can't be in this column\n"
				"Eliminate the <icon id=\"Butterfly\"/> from this cell."));
			CellStep(1, 0, 1, TEXT("Heart"), 0, true, INDEX_NONE, INDEX_NONE, NSLOCTEXT("LessonTutorial", "GapHeartMiddle",
				"Since <icon id=\"Butterfly\"/> and <icon id=\"Heart\"/> have exactly one column between them, "
				"<icon id=\"Heart\"/> can't be in this column\n"
				"Eliminate the <icon id=\"Heart\"/> from this cell."));
			CellStep(2, 2, 2, TEXT("Ladybug"), 2, false, 1, 0, NSLOCTEXT("LessonTutorial", "GapLadybugSet",
				"<icon id=\"Dragon\"/> is in column 1, so <icon id=\"Ladybug\"/> goes here\n"
				"Set the <icon id=\"Ladybug\"/> in this cell."));
			CellStep(1, 0, 2, TEXT("Heart"), 0, false, 2, 0, NSLOCTEXT("LessonTutorial", "GapHeartSet",
				"<icon id=\"Butterfly\"/> is in column 1, so <icon id=\"Heart\"/> goes here\n"
				"Set the <icon id=\"Heart\"/> in this cell."));
			CellStep(3, 0, 0, TEXT("Star"), 2, false, 1, 2, NSLOCTEXT("LessonTutorial", "GapStarSet",
				"<icon id=\"Phoenix\"/> is in column 3, so <icon id=\"Star\"/> goes here\n"
				"Set the <icon id=\"Star\"/> in this cell."));

			// That solves the puzzle
			FLessonTutorialStep& Solved = Steps.AddDefaulted_GetRef();
			Solved.Focus = { FLessonTutorialFocus{} };
			Solved.Message = FText::Format(NSLOCTEXT("LessonTutorial", "AutoSolved", "You now understand the basics of how to use the '{0}' clue."),
				UCampaignTree::GetLessonDisplayName(Lesson));
			Solved.Place = ETutorialPopupPlace::Bottom;
			Solved.bFinal = true;
		}
		else if (Lesson == ECampaignLesson::SpanNotMid)
		{
			// Gap Without (seed 9), columns and rows from 1: row 1 Triangle, Star, Heart; row 2 Dragon, Phoenix, Unicorn;
			// row 3 Ladybug, Butterfly, Bee (the solution). The heart is given. Its first clue: the heart and the dragon, no
			// unicorn between them. This first step, then the generated ones (no final step here)
			FLessonTutorialFocus DragonClue;
			DragonClue.LessonClueIndex = 0;

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { DragonClue };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			FLessonTutorialStep& Dragon = Steps.AddDefaulted_GetRef();
			Dragon.Focus = { DragonClue, FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 } };
			Dragon.Message = NSLOCTEXT("LessonTutorial", "GapWithoutDragonSet",
				"<icon id=\"Heart\"/> is in column 3, so <icon id=\"Dragon\"/> goes here\n"
				"Set the <icon id=\"Dragon\"/> in this cell.");
			Dragon.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Dragon.Row = 1;
			Dragon.Column = 0;
			Dragon.Icon = TEXT("Dragon");
			Dragon.bEliminate = false;
			Dragon.IconIndex = 0;

			// Not the unicorn between them
			FLessonTutorialStep& Unicorn = Steps.AddDefaulted_GetRef();
			Unicorn.Focus = { DragonClue, FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 },
				FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 } };
			Unicorn.Message = NSLOCTEXT("LessonTutorial", "GapWithoutUnicorn",
				"The <icon id=\"Unicorn\"/> can't be in between the <icon id=\"Heart\"/> and the <icon id=\"Dragon\"/>\n"
				"Eliminate the <icon id=\"Unicorn\"/> here.");
			Unicorn.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Unicorn.Row = 1;
			Unicorn.Column = 1;
			Unicorn.Icon = TEXT("Unicorn");
			Unicorn.bEliminate = true;
			Unicorn.IconIndex = 1;

			// That leaves the unicorn in column 3. Its second clue: the triangle and the unicorn, no heart between them
			FLessonTutorialFocus TriangleClue;
			TriangleClue.LessonClueIndex = 1;
			FLessonTutorialStep& Triangle = Steps.AddDefaulted_GetRef();
			Triangle.Focus = { TriangleClue, FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 }, FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 } };
			Triangle.Message = NSLOCTEXT("LessonTutorial", "GapWithoutTriangleSet",
				"<icon id=\"Unicorn\"/> is in column 3 so <icon id=\"Triangle\"/> has to be here. "
				"Set the <icon id=\"Triangle\"/> in this cell.");
			Triangle.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Triangle.Row = 0;
			Triangle.Column = 0;
			Triangle.Icon = TEXT("Triangle");
			Triangle.bEliminate = false;
			Triangle.IconIndex = 1;

			// Its third clue: the triangle and the bee, no heart between them
			FLessonTutorialFocus BeeClue;
			BeeClue.LessonClueIndex = 2;
			FLessonTutorialStep& Bee = Steps.AddDefaulted_GetRef();
			Bee.Focus = { BeeClue, FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 }, FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 } };
			Bee.Message = NSLOCTEXT("LessonTutorial", "GapWithoutBeeSet",
				"<icon id=\"Triangle\"/> is in column 1 so <icon id=\"Bee\"/> has to be here. "
				"Set the <icon id=\"Bee\"/> in this cell.");
			Bee.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Bee.Row = 2;
			Bee.Column = 2;
			Bee.Icon = TEXT("Bee");
			Bee.bEliminate = false;
			Bee.IconIndex = 1;

			// Its fourth clue: the dragon and the unicorn, no ladybug between them. That solves it (the generated ending)
			FLessonTutorialFocus LadybugClue;
			LadybugClue.LessonClueIndex = 3;
			FLessonTutorialStep& Ladybug = Steps.AddDefaulted_GetRef();
			Ladybug.Focus = { LadybugClue, FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 }, FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 },
				FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 } };
			Ladybug.Message = NSLOCTEXT("LessonTutorial", "GapWithoutLadybug",
				"<icon id=\"Dragon\"/> is left of here, <icon id=\"Unicorn\"/> is right of here, so <icon id=\"Ladybug\"/> "
				"can't be here. Eliminate the <icon id=\"Ladybug\"/> from this cell.");
			Ladybug.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Ladybug.Row = 2;
			Ladybug.Column = 1;
			Ladybug.Icon = TEXT("Ladybug");
			Ladybug.bEliminate = true;
			Ladybug.IconIndex = 2;
		}
		else if (Lesson == ECampaignLesson::LeftOf)
		{
			// Left Of (seed 8), columns and rows from 1: row 1 Triangle, Heart, Star; row 2 Phoenix, Dragon, Unicorn; row 3
			// Ladybug, Bee, Butterfly (the solution). The triangle is given. Its Left Of clues in the puzzle's order: the
			// phoenix left of the unicorn, the bee left of the butterfly, the phoenix left of the bee. The generated first
			// steps, then the bee out of column 1 too (it's right of the phoenix), the phoenix placed; then the ending
			const auto ClueOf = [](int32 Index)
			{
				FLessonTutorialFocus Focus;
				Focus.LessonClueIndex = Index;
				return Focus;
			};
			// Eliminating Icon (its index in the row: IconIndex) from a cell, from the clue
			const auto Eliminate = [&Steps, &ClueOf](int32 ClueIndex, int32 Row, int32 Column, const TCHAR* Icon, int32 IconIndex,
				const FText& Message)
			{
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { ClueOf(ClueIndex), FLessonTutorialFocus{ INDEX_NONE, Column, Row, Row } };
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = Row;
				Step.Column = Column;
				Step.Icon = Icon;
				Step.bEliminate = true;
				Step.IconIndex = IconIndex;
			};

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ClueOf(0) };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			Eliminate(0, 1, 0, TEXT("Unicorn"), 1, NSLOCTEXT("LessonTutorial", "LeftOfUnicornFirst",
				"Since <icon id=\"Unicorn\"/> is somewhere right of <icon id=\"Phoenix\"/>, it can't be in the first column\n"
				"Eliminate the <icon id=\"Unicorn\"/> from this cell."));
			Eliminate(1, 2, 0, TEXT("Butterfly"), 0, NSLOCTEXT("LessonTutorial", "LeftOfButterflyFirst",
				"Since <icon id=\"Butterfly\"/> is somewhere right of <icon id=\"Bee\"/>, it can't be in the first column\n"
				"Eliminate the <icon id=\"Butterfly\"/> from this cell."));
			Eliminate(1, 2, 2, TEXT("Bee"), 1, NSLOCTEXT("LessonTutorial", "LeftOfBeeLast",
				"Since <icon id=\"Bee\"/> is somewhere left of <icon id=\"Butterfly\"/>, it can't be in the last column\n"
				"Eliminate the <icon id=\"Bee\"/> from this cell."));
			Eliminate(2, 2, 0, TEXT("Bee"), 1, NSLOCTEXT("LessonTutorial", "LeftOfBeeFirst",
				"Since <icon id=\"Bee\"/> is somewhere right of <icon id=\"Phoenix\"/>, it can't be in the first column\n"
				"Eliminate the <icon id=\"Bee\"/> from this cell."));

			// That leaves the bee in the middle: the phoenix left of it
			FLessonTutorialStep& Phoenix = Steps.AddDefaulted_GetRef();
			Phoenix.Focus = { ClueOf(2), FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 } };
			Phoenix.Message = NSLOCTEXT("LessonTutorial", "LeftOfPhoenixSet",
				"<icon id=\"Phoenix\"/> is left of <icon id=\"Bee\"/>, this is the only spot left of the <icon id=\"Bee\"/> "
				"so the <icon id=\"Phoenix\"/> goes here\nSet the <icon id=\"Phoenix\"/> in this cell.");
			Phoenix.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Phoenix.Row = 1;
			Phoenix.Column = 0;
			Phoenix.Icon = TEXT("Phoenix");
			Phoenix.bEliminate = false;
			Phoenix.IconIndex = 2;

			// The ending, before the puzzle is solved
			FLessonTutorialStep& Done = Steps.AddDefaulted_GetRef();
			Done.Focus = { FLessonTutorialFocus{} };
			Done.Message = FText::Format(NSLOCTEXT("LessonTutorial", "AutoSolved", "You now understand the basics of how to use the '{0}' clue."),
				UCampaignTree::GetLessonDisplayName(Lesson));
			Done.Place = ETutorialPopupPlace::Bottom;
			Done.bFinal = true;
		}
		else if (Lesson == ECampaignLesson::NotLeftOf)
		{
			// Not Left Of (seed 30), columns and rows from 1: row 1 Triangle, Star, Heart; row 2 Phoenix, Dragon, Unicorn;
			// row 3 Bee, Butterfly, Ladybug (the solution). Its first clue: the star not left of the triangle
			FLessonTutorialFocus StarClue;
			StarClue.LessonClueIndex = 0;

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { StarClue };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			FLessonTutorialStep& Star = Steps.AddDefaulted_GetRef();
			Star.Focus = { StarClue, FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 } };
			Star.Message = NSLOCTEXT("LessonTutorial", "NotLeftOfStar",
				"Since <icon id=\"Star\"/> and <icon id=\"Triangle\"/> are in the same row, the <icon id=\"Star\"/> can't be "
				"here because it would then be left of wherever the <icon id=\"Triangle\"/> is.\n"
				"Eliminate the <icon id=\"Star\"/> from this cell.");
			Star.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Star.Row = 0;
			Star.Column = 0;
			Star.Icon = TEXT("Star");
			Star.bEliminate = true;
			Star.IconIndex = 2;

			FLessonTutorialStep& Triangle = Steps.AddDefaulted_GetRef();
			Triangle.Focus = { StarClue, FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 } };
			Triangle.Message = NSLOCTEXT("LessonTutorial", "NotLeftOfTriangle",
				"Since <icon id=\"Star\"/> and <icon id=\"Triangle\"/> are in the same row, the <icon id=\"Triangle\"/> can't be "
				"here because it would then be right of wherever the <icon id=\"Star\"/> is.\n"
				"Eliminate the <icon id=\"Triangle\"/> from this cell.");
			Triangle.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Triangle.Row = 0;
			Triangle.Column = 2;
			Triangle.Icon = TEXT("Triangle");
			Triangle.bEliminate = true;
			Triangle.IconIndex = 1;

			// Its fourth clue: the heart not left of the star
			FLessonTutorialFocus HeartClue;
			HeartClue.LessonClueIndex = 3;
			FLessonTutorialStep& Heart = Steps.AddDefaulted_GetRef();
			Heart.Focus = { HeartClue, FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 } };
			Heart.Message = NSLOCTEXT("LessonTutorial", "NotLeftOfHeart",
				"Since <icon id=\"Heart\"/> and <icon id=\"Star\"/> are in the same row, the <icon id=\"Heart\"/> can't be "
				"here because it would then be left of wherever the <icon id=\"Star\"/> is.\n"
				"Eliminate the <icon id=\"Heart\"/> from this cell.");
			Heart.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Heart.Row = 0;
			Heart.Column = 0;
			Heart.Icon = TEXT("Heart");
			Heart.bEliminate = true;
			Heart.IconIndex = 0;

			FLessonTutorialStep& Star2 = Steps.AddDefaulted_GetRef();
			Star2.Focus = { HeartClue, FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 } };
			Star2.Message = NSLOCTEXT("LessonTutorial", "NotLeftOfStarLast",
				"Since <icon id=\"Heart\"/> and <icon id=\"Star\"/> are in the same row, the <icon id=\"Star\"/> can't be "
				"here because it would then be right of wherever the <icon id=\"Heart\"/> is.\n"
				"Eliminate the <icon id=\"Star\"/> from this cell.");
			Star2.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Star2.Row = 0;
			Star2.Column = 2;
			Star2.Icon = TEXT("Star");
			Star2.bEliminate = true;
			Star2.IconIndex = 2;

			// Then the generated ones, with the icons they follow from circled too, up to the phoenix out of column 3
			// Its second clue: the unicorn not left of the star (now in column 2)
			FLessonTutorialFocus UnicornClue;
			UnicornClue.LessonClueIndex = 1;
			FLessonTutorialStep& Unicorn = Steps.AddDefaulted_GetRef();
			Unicorn.Focus = { UnicornClue, FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 } };
			Unicorn.Message = NSLOCTEXT("LessonTutorial", "NotLeftOfUnicorn",
				"<icon id=\"Star\"/> is in column 2, so <icon id=\"Unicorn\"/> can't be here\n"
				"Eliminate the <icon id=\"Unicorn\"/> from this cell.");
			Unicorn.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Unicorn.Row = 1;
			Unicorn.Column = 0;
			Unicorn.Icon = TEXT("Unicorn");
			Unicorn.bEliminate = true;
			Unicorn.IconIndex = 1;

			// Its vertical clue (the only one shown): the heart over the ladybug
			FLessonTutorialFocus VerticalClue;
			VerticalClue.VerticalClue = 0;
			FLessonTutorialStep& Ladybug = Steps.AddDefaulted_GetRef();
			Ladybug.Focus = { VerticalClue, FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 } };
			Ladybug.Message = NSLOCTEXT("LessonTutorial", "NotLeftOfLadybug",
				"<icon id=\"Heart\"/> is in column 3, so <icon id=\"Ladybug\"/> can't be here\n"
				"Eliminate the <icon id=\"Ladybug\"/> from this cell.");
			Ladybug.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Ladybug.Row = 2;
			Ladybug.Column = 1;
			Ladybug.Icon = TEXT("Ladybug");
			Ladybug.bEliminate = true;
			Ladybug.IconIndex = 2;

			// Its third clue: the butterfly (now in column 2) not left of the phoenix
			FLessonTutorialFocus PhoenixClue;
			PhoenixClue.LessonClueIndex = 2;
			FLessonTutorialStep& Phoenix = Steps.AddDefaulted_GetRef();
			Phoenix.Focus = { PhoenixClue, FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 } };
			Phoenix.Message = NSLOCTEXT("LessonTutorial", "NotLeftOfPhoenix",
				"<icon id=\"Butterfly\"/> is in column 2, so <icon id=\"Phoenix\"/> can't be here\n"
				"Eliminate the <icon id=\"Phoenix\"/> from this cell.");
			Phoenix.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Phoenix.Row = 1;
			Phoenix.Column = 2;
			Phoenix.Icon = TEXT("Phoenix");
			Phoenix.bEliminate = true;
			Phoenix.IconIndex = 2;

			// The ending, before the puzzle is solved
			FLessonTutorialStep& Done = Steps.AddDefaulted_GetRef();
			Done.Focus = { FLessonTutorialFocus{} };
			Done.Message = FText::Format(NSLOCTEXT("LessonTutorial", "AutoSolved", "You now understand the basics of how to use the '{0}' clue."),
				UCampaignTree::GetLessonDisplayName(Lesson));
			Done.Place = ETutorialPopupPlace::Bottom;
			Done.bFinal = true;
		}
		else if (Lesson == ECampaignLesson::Between)
		{
			// Between (seed 88, 4x4), columns and rows from 1: row 1 Heart, Star, Crescent, Triangle; row 2 Phoenix, Dragon,
			// Unicorn, Griffin; row 3 Butterfly, Snail, Ladybug, Bee; row 4 Pear, Apple, Orange, Peach (the solution). The
			// ladybug and the dragon are given. Its first two Between clues: the star between the
			// crescent and the pear, the ladybug between the star and the triangle. These first steps, then the generated ones
			// (no final step here)
			const auto ClueOf = [](int32 Index)
			{
				FLessonTutorialFocus Focus;
				Focus.LessonClueIndex = Index;
				return Focus;
			};
			// Eliminating Icon (its index in the row: IconIndex) from a cell, from the clue
			const auto Eliminate = [&Steps, &ClueOf](int32 ClueIndex, int32 Row, int32 Column, const TCHAR* Icon, int32 IconIndex,
				const FText& Message)
			{
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { ClueOf(ClueIndex), FLessonTutorialFocus{ INDEX_NONE, Column, Row, Row } };
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = Row;
				Step.Column = Column;
				Step.Icon = Icon;
				Step.bEliminate = true;
				Step.IconIndex = IconIndex;
			};

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ClueOf(0) };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			for (const int32 Column : { 0, 3 })
			{
				Eliminate(0, 0, Column, TEXT("Star"), 2, NSLOCTEXT("LessonTutorial", "BetweenStarEnd",
					"Since <icon id=\"Star\"/> is between <icon id=\"Crescent\"/> and <icon id=\"Pear\"/>, it can't be in the "
					"first or last column\nEliminate the <icon id=\"Star\"/> from this cell."));
			}
			// The ladybug (given, column 3) is between the star and the triangle: neither is in its column
			Eliminate(1, 0, 2, TEXT("Star"), 2, NSLOCTEXT("LessonTutorial", "BetweenStarLadybug",
				"<icon id=\"Ladybug\"/> is between <icon id=\"Star\"/> and <icon id=\"Triangle\"/>, and <icon id=\"Ladybug\"/> "
				"is in column 3, so <icon id=\"Star\"/> can't be here\nEliminate the <icon id=\"Star\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 });	// and the ladybug
			Eliminate(1, 0, 2, TEXT("Triangle"), 1, NSLOCTEXT("LessonTutorial", "BetweenTriangleLadybug",
				"<icon id=\"Ladybug\"/> is between <icon id=\"Star\"/> and <icon id=\"Triangle\"/>, and <icon id=\"Ladybug\"/> "
				"is in column 3, so <icon id=\"Triangle\"/> can't be here\nEliminate the <icon id=\"Triangle\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 });	// and the ladybug
			// That leaves the star in column 2: the pear (between them, the first clue) isn't in its column
			Eliminate(0, 3, 1, TEXT("Pear"), 2, NSLOCTEXT("LessonTutorial", "BetweenPearStar",
				"<icon id=\"Star\"/> is between <icon id=\"Crescent\"/> and <icon id=\"Pear\"/>, and <icon id=\"Star\"/> "
				"is in column 2, so <icon id=\"Pear\"/> can't be here\nEliminate the <icon id=\"Pear\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 });	// and the star
			// The star (set, column 2) and the ladybug (column 3): the triangle, the other side of the ladybug, in column 4
			Eliminate(1, 0, 3, TEXT("Triangle"), 1, NSLOCTEXT("LessonTutorial", "BetweenTriangleSet",
				"<icon id=\"Star\"/> is in column 2 and <icon id=\"Ladybug\"/> is in column 3, so this is the only column where "
				"<icon id=\"Triangle\"/> fits the clue\nSet the <icon id=\"Triangle\"/> in this cell."));
			Steps.Last().bEliminate = false;
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 });	// the star
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 });	// and the ladybug
			// Its third Between clue: the orange between the peach and the given dragon (column 2). Left of the dragon there's
			// no room for the peach past it, so the orange is in column 3
			Eliminate(2, 3, 2, TEXT("Orange"), 1, NSLOCTEXT("LessonTutorial", "BetweenOrangeSet",
				"<icon id=\"Orange\"/> is between <icon id=\"Peach\"/> and <icon id=\"Dragon\"/>, and <icon id=\"Dragon\"/> "
				"is in column 2. Column 3 is the only place <icon id=\"Orange\"/> fits with room for <icon id=\"Peach\"/> on "
				"its other side\nSet the <icon id=\"Orange\"/> in this cell."));
			Steps.Last().bEliminate = false;
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 });	// and the dragon
			// The same clue: the peach on the other side of the orange, column 4
			Eliminate(2, 3, 3, TEXT("Peach"), 3, NSLOCTEXT("LessonTutorial", "BetweenPeachSet",
				"<icon id=\"Dragon\"/> is in column 2 and <icon id=\"Orange\"/> is in column 3, so <icon id=\"Peach\"/> goes here"
				"\nSet the <icon id=\"Peach\"/> in this cell."));
			Steps.Last().bEliminate = false;
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 });	// the dragon
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 3, 3 });	// and the orange
			// That sets the pear in column 1. The first clue: the crescent, the other side of the star, in column 3
			Eliminate(0, 0, 2, TEXT("Crescent"), 3, NSLOCTEXT("LessonTutorial", "BetweenCrescentSet",
				"<icon id=\"Pear\"/> is in column 1 and <icon id=\"Star\"/> is in column 2, so <icon id=\"Crescent\"/> has to be "
				"right of column 2. There's no <icon id=\"Crescent\"/> in column 4, so it goes here"
				"\nSet the <icon id=\"Crescent\"/> in this cell."));
			Steps.Last().bEliminate = false;
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 0, 3, 3 });	// the pear
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 });	// and the star
			// Its fourth Between clue: the crescent between the peach and the phoenix; the dragon is in column 2
			Eliminate(3, 1, 0, TEXT("Phoenix"), 2, NSLOCTEXT("LessonTutorial", "BetweenPhoenixSet",
				"<icon id=\"Crescent\"/> is between <icon id=\"Peach\"/> and <icon id=\"Phoenix\"/>\nThe only place "
				"<icon id=\"Phoenix\"/> can be is column 1. Set the <icon id=\"Phoenix\"/> in this cell."));
			Steps.Last().bEliminate = false;
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 3, 3, 3 });	// the peach
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 });	// and the crescent
			// Its fifth Between clue: the unicorn between the phoenix (now column 1) and the griffin; the dragon is in column 2
			Eliminate(4, 1, 2, TEXT("Griffin"), 3, NSLOCTEXT("LessonTutorial", "BetweenGriffin",
				"<icon id=\"Unicorn\"/> is between <icon id=\"Phoenix\"/> and <icon id=\"Griffin\"/>, and <icon id=\"Phoenix\"/> "
				"is in column 1. If <icon id=\"Griffin\"/> were here, <icon id=\"Unicorn\"/> would have to be in column 2, but "
				"<icon id=\"Dragon\"/> is there\nEliminate the <icon id=\"Griffin\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 });	// and the phoenix
			// Its sixth Between clue: the snail between the orange and the pear
			Eliminate(5, 2, 1, TEXT("Snail"), 3, NSLOCTEXT("LessonTutorial", "BetweenSnailSet",
				"<icon id=\"Pear\"/> is in column 1 and <icon id=\"Orange\"/> is in column 3, so this is the only column where "
				"<icon id=\"Snail\"/> fits the clue\nSet the <icon id=\"Snail\"/> in this cell."));
			Steps.Last().bEliminate = false;
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 0, 3, 3 });	// the pear
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 3, 3 });	// and the orange
			// Its seventh: the star between the butterfly and the unicorn (the generated ending follows, solved)
			Eliminate(6, 2, 0, TEXT("Butterfly"), 0, NSLOCTEXT("LessonTutorial", "BetweenButterflySet",
				"<icon id=\"Star\"/> is in column 2 and <icon id=\"Unicorn\"/> is in column 3, so this is the only column where "
				"<icon id=\"Butterfly\"/> fits the clue\nSet the <icon id=\"Butterfly\"/> in this cell."));
			Steps.Last().bEliminate = false;
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 });	// the star
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 });	// and the unicorn
		}
		else if (Lesson == ECampaignLesson::Chain)
		{
			// Chain (seed 193, 4x4), columns from 1. Its first clue: the butterfly, the dragon, the triangle, left to right; the
			// phoenix (column 2) is given. These first steps, then the generated ones (no final step here)
			FLessonTutorialFocus ChainClue;
			ChainClue.LessonClueIndex = 0;

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ChainClue };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			const auto DragonOut = [&Steps, &ChainClue](int32 Column, const FText& Message)
			{
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { ChainClue, FLessonTutorialFocus{ INDEX_NONE, Column, 1, 1 } };
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = 1;
				Step.Column = Column;
				Step.Icon = TEXT("Dragon");
				Step.bEliminate = true;
				Step.IconIndex = 0;
			};
			DragonOut(0, NSLOCTEXT("LessonTutorial", "ChainDragonFirst",
				"Since <icon id=\"Dragon\"/> has <icon id=\"Butterfly\"/> to its left, it can't be in the first column"
				"\nEliminate the <icon id=\"Dragon\"/> from this cell."));
			DragonOut(3, NSLOCTEXT("LessonTutorial", "ChainDragonLast",
				"Since <icon id=\"Dragon\"/> has <icon id=\"Triangle\"/> to its right, it can't be in the last column"
				"\nEliminate the <icon id=\"Dragon\"/> from this cell."));

			// That leaves the dragon in column 3: the triangle, right of it, in column 4
			FLessonTutorialStep& Triangle = Steps.AddDefaulted_GetRef();
			Triangle.Focus = { ChainClue, FLessonTutorialFocus{ INDEX_NONE, 3, 0, 0 }, FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 } };
			Triangle.Message = NSLOCTEXT("LessonTutorial", "ChainTriangle",
				"<icon id=\"Dragon\"/> is in column 3, <icon id=\"Triangle\"/> is to the right of the <icon id=\"Dragon\"/>"
				"\nSet the <icon id=\"Triangle\"/> in this cell.");
			Triangle.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Triangle.Row = 0;
			Triangle.Column = 3;
			Triangle.Icon = TEXT("Triangle");
			Triangle.bEliminate = false;
			Triangle.IconIndex = 1;

			// The butterfly, left of both, out of columns 3 and 4
			for (const int32 Column : { 2, 3 })
			{
				FLessonTutorialStep& Butterfly = Steps.AddDefaulted_GetRef();
				Butterfly.Focus = { ChainClue, FLessonTutorialFocus{ INDEX_NONE, Column, 2, 2 }, FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 },
					FLessonTutorialFocus{ INDEX_NONE, 3, 0, 0 } };
				Butterfly.Message = NSLOCTEXT("LessonTutorial", "ChainButterfly",
					"<icon id=\"Butterfly\"/> has to be left of <icon id=\"Dragon\"/>\nEliminate the <icon id=\"Butterfly\"/> from this cell.");
				Butterfly.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Butterfly.Row = 2;
				Butterfly.Column = Column;
				Butterfly.Icon = TEXT("Butterfly");
				Butterfly.bEliminate = true;
				Butterfly.IconIndex = 0;
			}

			// Its second clue: the orange, the crescent, the triangle (column 4): the orange out of columns 4 and 3
			FLessonTutorialFocus OrangeClue;
			OrangeClue.LessonClueIndex = 1;
			const auto OrangeOut = [&Steps, &OrangeClue](int32 Column, const FText& Message)
			{
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { OrangeClue, FLessonTutorialFocus{ INDEX_NONE, Column, 3, 3 }, FLessonTutorialFocus{ INDEX_NONE, 3, 0, 0 } };
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = 3;
				Step.Column = Column;
				Step.Icon = TEXT("Orange");
				Step.bEliminate = true;
				Step.IconIndex = 1;
			};
			OrangeOut(3, NSLOCTEXT("LessonTutorial", "ChainOrangeLast",
				"<icon id=\"Orange\"/> has to be left of <icon id=\"Triangle\"/>, and <icon id=\"Triangle\"/> is in column 4"
				"\nEliminate the <icon id=\"Orange\"/> from this cell."));
			OrangeOut(2, NSLOCTEXT("LessonTutorial", "ChainOrangeThird",
				"<icon id=\"Crescent\"/> has to be between <icon id=\"Orange\"/> and <icon id=\"Triangle\"/>, so there's no room "
				"for <icon id=\"Orange\"/> in column 3\nEliminate the <icon id=\"Orange\"/> from this cell."));

			// That sets the orange in column 2 (the apple is given in column 1): the crescent between it and the triangle
			FLessonTutorialStep& Crescent = Steps.AddDefaulted_GetRef();
			Crescent.Focus = { OrangeClue, FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 }, FLessonTutorialFocus{ INDEX_NONE, 3, 0, 0 },
				FLessonTutorialFocus{ INDEX_NONE, 1, 3, 3 } };
			Crescent.Message = NSLOCTEXT("LessonTutorial", "ChainCrescent",
				"<icon id=\"Orange\"/> is in column 2 and <icon id=\"Triangle\"/> is in column 4, so this is the only column where "
				"<icon id=\"Crescent\"/> fits the clue\nSet the <icon id=\"Crescent\"/> in this cell.");
			Crescent.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Crescent.Row = 0;
			Crescent.Column = 2;
			Crescent.Icon = TEXT("Crescent");
			Crescent.bEliminate = false;
			Crescent.IconIndex = 3;

			// Its third clue: the apple (given, column 1), the star, the griffin
			FLessonTutorialFocus StarClue;
			StarClue.LessonClueIndex = 2;
			FLessonTutorialStep& Star = Steps.AddDefaulted_GetRef();
			Star.Focus = { StarClue, FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 }, FLessonTutorialFocus{ INDEX_NONE, 0, 3, 3 } };
			Star.Message = NSLOCTEXT("LessonTutorial", "ChainStar",
				"<icon id=\"Star\"/> has to be right of <icon id=\"Apple\"/>, and <icon id=\"Apple\"/> is in column 1"
				"\nEliminate the <icon id=\"Star\"/> from this cell.");
			Star.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Star.Row = 0;
			Star.Column = 0;
			Star.Icon = TEXT("Star");
			Star.bEliminate = true;
			Star.IconIndex = 2;

			// The same clue: the griffin, right of the star (now column 2), in column 4 (the dragon is in column 3)
			FLessonTutorialStep& Griffin = Steps.AddDefaulted_GetRef();
			Griffin.Focus = { StarClue, FLessonTutorialFocus{ INDEX_NONE, 3, 1, 1 }, FLessonTutorialFocus{ INDEX_NONE, 0, 3, 3 },
				FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 } };
			Griffin.Message = NSLOCTEXT("LessonTutorial", "ChainGriffin",
				"<icon id=\"Apple\"/> is in column 1 and <icon id=\"Star\"/> is in column 2, so <icon id=\"Griffin\"/> has to be "
				"right of column 2. There's no <icon id=\"Griffin\"/> in column 3, so it goes here"
				"\nSet the <icon id=\"Griffin\"/> in this cell.");
			Griffin.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Griffin.Row = 1;
			Griffin.Column = 3;
			Griffin.Icon = TEXT("Griffin");
			Griffin.bEliminate = false;
			Griffin.IconIndex = 3;

			// Its fourth clue: the bee, the orange (column 2), the snail
			FLessonTutorialFocus BeeClue;
			BeeClue.LessonClueIndex = 3;
			FLessonTutorialStep& Bee = Steps.AddDefaulted_GetRef();
			Bee.Focus = { BeeClue, FLessonTutorialFocus{ INDEX_NONE, 0, 2, 2 }, FLessonTutorialFocus{ INDEX_NONE, 1, 3, 3 } };
			Bee.Message = NSLOCTEXT("LessonTutorial", "ChainBee",
				"<icon id=\"Orange\"/> is in column 2, so <icon id=\"Bee\"/> goes here\nSet the <icon id=\"Bee\"/> in this cell.");
			Bee.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Bee.Row = 2;
			Bee.Column = 0;
			Bee.Icon = TEXT("Bee");
			Bee.bEliminate = false;
			Bee.IconIndex = 1;

			// Its sixth clue: the phoenix, the snail, the pear
			FLessonTutorialFocus SnailClue;
			SnailClue.LessonClueIndex = 5;
			FLessonTutorialStep& Snail = Steps.AddDefaulted_GetRef();
			Snail.Focus = { SnailClue, FLessonTutorialFocus{ INDEX_NONE, 3, 2, 2 } };
			Snail.Message = NSLOCTEXT("LessonTutorial", "ChainSnail",
				"<icon id=\"Snail\"/> has to be left of <icon id=\"Pear\"/>\nEliminate the <icon id=\"Snail\"/> from this cell.");
			Snail.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Snail.Row = 2;
			Snail.Column = 3;
			Snail.Icon = TEXT("Snail");
			Snail.bEliminate = true;
			Snail.IconIndex = 3;

			// That sets the snail in column 3: the pear, right of it, in column 4 (the peach then fills column 3, solving it;
			// the generated ending follows)
			FLessonTutorialStep& Pear = Steps.AddDefaulted_GetRef();
			Pear.Focus = { SnailClue, FLessonTutorialFocus{ INDEX_NONE, 3, 3, 3 }, FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 },
				FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 } };
			Pear.Message = NSLOCTEXT("LessonTutorial", "ChainPear",
				"<icon id=\"Phoenix\"/> is in column 2 and <icon id=\"Snail\"/> is in column 3, so this is the only column where "
				"<icon id=\"Pear\"/> fits the clue\nSet the <icon id=\"Pear\"/> in this cell.");
			Pear.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Pear.Row = 3;
			Pear.Column = 3;
			Pear.Icon = TEXT("Pear");
			Pear.bEliminate = false;
			Pear.IconIndex = 2;
		}
		else if (Lesson == ECampaignLesson::AllApart)
		{
			// All Apart (seed 14), columns and rows from 1: row 1 Star, Triangle, Heart; row 2 Dragon, Unicorn, Phoenix; row 3
			// Bee, Ladybug, Butterfly (the solution). The unicorn is given. Its clues: the phoenix, the ladybug, the star; the
			// bee, the triangle, the phoenix; the butterfly, the unicorn, the star. All Apart only ever eliminates: the phoenix's
			// column, the unicorn's, the star's; that solves it (the generated ending follows)
			const auto ClueOf = [](int32 Index)
			{
				FLessonTutorialFocus Focus;
				Focus.LessonClueIndex = Index;
				return Focus;
			};
			const auto Eliminate = [&Steps, &ClueOf](int32 ClueIndex, int32 Row, int32 Column, const TCHAR* Icon, int32 IconIndex,
				const FText& Message)
			{
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { ClueOf(ClueIndex), FLessonTutorialFocus{ INDEX_NONE, Column, Row, Row } };
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = Row;
				Step.Column = Column;
				Step.Icon = Icon;
				Step.bEliminate = true;
				Step.IconIndex = IconIndex;
			};

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ClueOf(0) };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			Eliminate(0, 2, 2, TEXT("Ladybug"), 2, NSLOCTEXT("LessonTutorial", "AllApartLadybug",
				"<icon id=\"Phoenix\"/> is in this column, so <icon id=\"Ladybug\"/> can't be here"
				"\nEliminate the <icon id=\"Ladybug\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 });	// and the phoenix
			Eliminate(0, 0, 2, TEXT("Star"), 2, NSLOCTEXT("LessonTutorial", "AllApartStar",
				"<icon id=\"Phoenix\"/> is in this column, so <icon id=\"Star\"/> can't be here"
				"\nEliminate the <icon id=\"Star\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 });	// and the phoenix
			Eliminate(1, 2, 2, TEXT("Bee"), 1, NSLOCTEXT("LessonTutorial", "AllApartBee",
				"<icon id=\"Phoenix\"/> is in this column, so <icon id=\"Bee\"/> can't be here"
				"\nEliminate the <icon id=\"Bee\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 });	// and the phoenix
			Eliminate(1, 0, 2, TEXT("Triangle"), 1, NSLOCTEXT("LessonTutorial", "AllApartTriangle",
				"<icon id=\"Phoenix\"/> is in this column, so <icon id=\"Triangle\"/> can't be here"
				"\nEliminate the <icon id=\"Triangle\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 1, 1 });	// and the phoenix
			// The third clue: the star out of the given unicorn's column
			Eliminate(2, 0, 1, TEXT("Star"), 2, NSLOCTEXT("LessonTutorial", "AllApartStarUnicorn",
				"<icon id=\"Unicorn\"/> is in this column, so <icon id=\"Star\"/> can't be here"
				"\nEliminate the <icon id=\"Star\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 });	// and the unicorn
			// That sets the star in column 1. The first clue: the ladybug out of the star's column
			Eliminate(0, 2, 0, TEXT("Ladybug"), 2, NSLOCTEXT("LessonTutorial", "AllApartLadybugStar",
				"<icon id=\"Star\"/> is in this column, so <icon id=\"Ladybug\"/> can't be here"
				"\nEliminate the <icon id=\"Ladybug\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 0, 0, 0 });	// and the star
		}
		else if (Lesson == ECampaignLesson::EitherOr)
		{
			// Either Or (seed 12), columns and rows from 1: row 1 Star, Heart, Triangle; row 2 Dragon, Unicorn, Phoenix; row 3
			// Ladybug, Butterfly, Bee (the solution). The star and the bee are given (the bee by ApplyLessonTutorialSetup). Its
			// clues: the triangle with the unicorn or the bee; the heart with the dragon or the butterfly; (the third unused);
			// the star with the dragon or the bee. These steps solve it (the generated ending follows)
			const auto ClueOf = [](int32 Index)
			{
				FLessonTutorialFocus Focus;
				Focus.LessonClueIndex = Index;
				return Focus;
			};
			const auto CellStep = [&Steps, &ClueOf](int32 ClueIndex, int32 Row, int32 Column, const TCHAR* Icon, int32 IconIndex,
				bool bEliminate, const FText& Message)
			{
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { ClueOf(ClueIndex), FLessonTutorialFocus{ INDEX_NONE, Column, Row, Row } };
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = Row;
				Step.Column = Column;
				Step.Icon = Icon;
				Step.bEliminate = bEliminate;
				Step.IconIndex = IconIndex;
			};
			// The other cells of a column, each its own circle
			const auto AlsoColumn = [&Steps](int32 Column, int32 SkipRow)
			{
				for (int32 Row = 0; Row < 3; Row++)
				{
					if (Row != SkipRow)
					{
						Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, Column, Row, Row });
					}
				}
			};

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { ClueOf(0) };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			CellStep(0, 1, 2, TEXT("Unicorn"), 1, true, NSLOCTEXT("LessonTutorial", "EitherOrUnicorn",
				"<icon id=\"Bee\"/> is in this column, so <icon id=\"Unicorn\"/> can't be here"
				"\nEliminate the <icon id=\"Unicorn\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 });	// and the bee
			CellStep(3, 1, 0, TEXT("Dragon"), 0, false, NSLOCTEXT("LessonTutorial", "EitherOrDragon",
				"<icon id=\"Star\"/> is in this column and <icon id=\"Bee\"/> can't be, so <icon id=\"Dragon\"/> goes here too"
				"\nSet the <icon id=\"Dragon\"/> in this cell."));
			AlsoColumn(0, 1);
			CellStep(1, 2, 0, TEXT("Butterfly"), 0, true, NSLOCTEXT("LessonTutorial", "EitherOrButterfly",
				"<icon id=\"Dragon\"/> is in this column, so <icon id=\"Butterfly\"/> can't be here"
				"\nEliminate the <icon id=\"Butterfly\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 });	// and the dragon
			CellStep(1, 0, 2, TEXT("Heart"), 0, true, NSLOCTEXT("LessonTutorial", "EitherOrHeart",
				"Neither <icon id=\"Dragon\"/> nor <icon id=\"Butterfly\"/> can be in this column, so <icon id=\"Heart\"/> can't be here"
				"\nEliminate the <icon id=\"Heart\"/> from this cell."));
			AlsoColumn(2, 0);
		}
		else if (Lesson == ECampaignLesson::NextToEitherOr)
		{
			// Either Neighbor (seed 1205, 4x4), columns and rows from 1: row 1 Triangle, Star, Crescent, Heart; row 2 Unicorn,
			// Phoenix, Dragon, Griffin; row 3 Snail, Butterfly, Ladybug, Bee; row 4 Apple, Peach, Orange, Pear (the solution).
			// The heart and the snail are given. Its first clue: the unicorn next to the butterfly or the heart, not both.
			// These first steps, then the generated ones (no final step here)
			FLessonTutorialFocus UnicornClue;
			UnicornClue.LessonClueIndex = 0;
			const FLessonTutorialFocus Heart{ INDEX_NONE, 3, 0, 0 };
			const FLessonTutorialFocus UnicornCell{ INDEX_NONE, 2, 1, 1 };	// row 2, column 3

			FLessonTutorialStep& Clue = Steps.AddDefaulted_GetRef();
			Clue.Focus = { UnicornClue };
			Clue.Message = MakeLessonClueIntro(Lesson);
			Clue.Place = ETutorialPopupPlace::ClueCloseUp;

			// One wing known (the heart, column 4): the other wing not in its column
			FLessonTutorialStep& Wing = Steps.AddDefaulted_GetRef();
			Wing.Focus = { UnicornClue, Heart, UnicornCell, FLessonTutorialFocus{ INDEX_NONE, 3, 2, 2 } };
			Wing.Message = NSLOCTEXT("LessonTutorial", "NeighborWing",
				"When one wing of the Either Neighbor clue is known, the opposite wing can't be in the same column.");
			Wing.Place = ETutorialPopupPlace::BelowGridRightOfClues;

			FLessonTutorialStep& Butterfly = Steps.AddDefaulted_GetRef();
			Butterfly.Focus = Wing.Focus;
			Butterfly.Message = NSLOCTEXT("LessonTutorial", "NeighborButterfly",
				"If the <icon id=\"Unicorn\"/> was in column 3, it would be next to <icon id=\"Heart\"/> and couldn't be next to "
				"<icon id=\"Butterfly\"/>\nEliminate <icon id=\"Butterfly\"/> from column 4.");
			Butterfly.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Butterfly.RaiseRows = .3f;	// a little up, clear of the clues below the grid
			Butterfly.Row = 2;
			Butterfly.Column = 3;
			Butterfly.Icon = TEXT("Butterfly");
			Butterfly.bEliminate = true;
			Butterfly.IconIndex = 0;

			// The butterfly in column 2 still fits: the unicorn in column 1 would be next to it, not the heart. A circle off
			// the unicorn's cell to column 1
			FLessonTutorialFocus UnicornLeft{ INDEX_NONE, 0, 1, 1 };
			UnicornLeft.After = 2;
			FLessonTutorialStep& Valid = Steps.AddDefaulted_GetRef();
			Valid.Focus = { UnicornClue, Heart, UnicornCell, FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 }, UnicornLeft };
			Valid.Message = NSLOCTEXT("LessonTutorial", "NeighborValid",
				"This <icon id=\"Butterfly\"/> is still a valid option. If <icon id=\"Unicorn\"/> is in column 1, it would still "
				"need to be next to either the <icon id=\"Butterfly\"/> or the <icon id=\"Heart\"/> and couldn't be next to the "
				"<icon id=\"Heart\"/> in column 4.");
			Valid.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Valid.RaiseRows = .3f;	// a little up, clear of the clues below the grid

			// Its seventh clue: the heart (column 4) next to the snail or the ladybug; no snail in column 3
			FLessonTutorialFocus HeartClue;
			HeartClue.LessonClueIndex = 6;
			FLessonTutorialStep& Ladybug = Steps.AddDefaulted_GetRef();
			Ladybug.Focus = { HeartClue, FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 }, Heart };
			Ladybug.Message = NSLOCTEXT("LessonTutorial", "NeighborLadybug",
				"<icon id=\"Heart\"/> is next to <icon id=\"Snail\"/> or <icon id=\"Ladybug\"/>\nThere is no <icon id=\"Snail\"/> "
				"next to the <icon id=\"Heart\"/> so this must be <icon id=\"Ladybug\"/>\nSet the <icon id=\"Ladybug\"/> in this cell.");
			Ladybug.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Ladybug.RaiseRows = .3f;	// a little up, clear of the clues below the grid
			Ladybug.Row = 2;
			Ladybug.Column = 2;
			Ladybug.Icon = TEXT("Ladybug");
			Ladybug.IconIndex = 2;

			// The first clue again: no heart nor butterfly can be next to column 2, so no unicorn there. The unicorn's cell,
			// then off it to rows 1 and 3, columns 1 and 3
			FLessonTutorialStep& Unicorn = Steps.AddDefaulted_GetRef();
			Unicorn.Focus = { UnicornClue, FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 } };
			for (const int32 Row : { 0, 2 })
			{
				for (const int32 Column : { 0, 2 })
				{
					FLessonTutorialFocus Beside{ INDEX_NONE, Column, Row, Row };
					Beside.After = 1;
					Unicorn.Focus.Add(Beside);
				}
			}
			Unicorn.Message = NSLOCTEXT("LessonTutorial", "NeighborUnicorn",
				"There is no <icon id=\"Heart\"/> and no <icon id=\"Butterfly\"/> possibly next to column 2. "
				"<icon id=\"Unicorn\"/> can't be here, eliminate it now.");
			Unicorn.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Unicorn.Row = 1;
			Unicorn.Column = 1;
			Unicorn.Icon = TEXT("Unicorn");
			Unicorn.bEliminate = true;
			Unicorn.IconIndex = 1;

			// The same for column 4: its only neighbor is column 3 (no heart, the heart being in column 4; no butterfly, the
			// ladybug there). The unicorn's cell, then off it to rows 1 and 3, column 3
			FLessonTutorialStep& UnicornLast = Steps.AddDefaulted_GetRef();
			UnicornLast.Focus = { UnicornClue, FLessonTutorialFocus{ INDEX_NONE, 3, 1, 1 } };
			for (const int32 Row : { 0, 2 })
			{
				FLessonTutorialFocus Beside{ INDEX_NONE, 2, Row, Row };
				Beside.After = 1;
				UnicornLast.Focus.Add(Beside);
			}
			UnicornLast.Message = NSLOCTEXT("LessonTutorial", "NeighborUnicornLast",
				"There is no <icon id=\"Heart\"/> and no <icon id=\"Butterfly\"/> possibly next to column 4. "
				"<icon id=\"Unicorn\"/> can't be here, eliminate it now.");
			UnicornLast.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			UnicornLast.Row = 1;
			UnicornLast.Column = 3;
			UnicornLast.Icon = TEXT("Unicorn");
			UnicornLast.bEliminate = true;
			UnicornLast.IconIndex = 1;

			// Column 3: next to both the heart (column 4) and the butterfly (column 2, its only cell left)
			FLessonTutorialStep& UnicornBoth = Steps.AddDefaulted_GetRef();
			UnicornBoth.Focus = { UnicornClue, UnicornCell, Heart, FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 } };
			UnicornBoth.Message = NSLOCTEXT("LessonTutorial", "NeighborUnicornBoth",
				"<icon id=\"Unicorn\"/> can't be here because it would be next to both <icon id=\"Heart\"/> and "
				"<icon id=\"Butterfly\"/>\nEliminate <icon id=\"Unicorn\"/> from this cell.");
			UnicornBoth.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			UnicornBoth.Row = 1;
			UnicornBoth.Column = 2;
			UnicornBoth.Icon = TEXT("Unicorn");
			UnicornBoth.bEliminate = true;
			UnicornBoth.IconIndex = 1;

			// Its second clue: the heart (column 4) next to the crescent or the bee; the bee (column 4, the ladybug in
			// column 3) isn't, so the crescent is, in column 3
			FLessonTutorialFocus CrescentClue;
			CrescentClue.LessonClueIndex = 1;
			FLessonTutorialStep& Crescent = Steps.AddDefaulted_GetRef();
			Crescent.Focus = { CrescentClue, FLessonTutorialFocus{ INDEX_NONE, 2, 0, 0 }, Heart, FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 } };
			Crescent.Message = NSLOCTEXT("LessonTutorial", "NeighborCrescent",
				"<icon id=\"Bee\"/> isn't next to the <icon id=\"Heart\"/> so the <icon id=\"Crescent\"/> must be."
				"\nSet the <icon id=\"Crescent\"/> in this cell.");
			Crescent.Place = ETutorialPopupPlace::BelowGridRightOfClues;
			Crescent.Row = 0;
			Crescent.Column = 2;
			Crescent.Icon = TEXT("Crescent");
			Crescent.IconIndex = 3;

			// The generated next two, written out for their circles (Tools/puzzle.sh -tutorial -premoves=... lists them)
			const auto ClueStep = [&Steps](int32 ClueIndex, int32 Row, int32 Column, const TCHAR* Icon, int32 IconIndex, bool bEliminate,
				const FText& Message)
			{
				FLessonTutorialFocus ClueFocus;
				ClueFocus.LessonClueIndex = ClueIndex;
				FLessonTutorialStep& Step = Steps.AddDefaulted_GetRef();
				Step.Focus = { ClueFocus, FLessonTutorialFocus{ INDEX_NONE, Column, Row, Row } };
				Step.Message = Message;
				Step.Place = ETutorialPopupPlace::BelowGridRightOfClues;
				Step.Row = Row;
				Step.Column = Column;
				Step.Icon = Icon;
				Step.bEliminate = bEliminate;
				Step.IconIndex = IconIndex;
			};
			// Its fourth clue: the star next to the dragon or the butterfly
			ClueStep(3, 1, 1, TEXT("Dragon"), 0, true, NSLOCTEXT("LessonTutorial", "NeighborDragon",
				"<icon id=\"Butterfly\"/> is in this column, so <icon id=\"Dragon\"/> can't be here"
				"\nEliminate the <icon id=\"Dragon\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 2, 2 });	// and the butterfly
			// Its sixth: the apple next to the heart or the star
			ClueStep(5, 3, 3, TEXT("Apple"), 0, true, NSLOCTEXT("LessonTutorial", "NeighborApple",
				"Neither <icon id=\"Heart\"/> nor <icon id=\"Star\"/> can be next to this column, so <icon id=\"Apple\"/> can't be here"
				"\nEliminate the <icon id=\"Apple\"/> from this cell."));
			// Its eighth: the phoenix next to the unicorn (column 1) or the star: the star out of the unicorn's column (it
			// then has only column 2). The popup up over row 2's lower part, clear of the clue
			ClueStep(7, 0, 0, TEXT("Star"), 2, true, NSLOCTEXT("LessonTutorial", "NeighborStar",
				"<icon id=\"Unicorn\"/> is in column 1, so <icon id=\"Star\"/> can't be here"
				"\nEliminate the <icon id=\"Star\"/> from this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 0, 1, 1 });	// and the unicorn
			Steps.Last().Place = ETutorialPopupPlace::BelowRow2;
			Steps.Last().RaiseRows = .4f;

			// The fourth clue again: the star (column 2) next to the dragon or the butterfly (not next to it)
			ClueStep(3, 1, 2, TEXT("Dragon"), 0, false, NSLOCTEXT("LessonTutorial", "NeighborDragonSet",
				"<icon id=\"Star\"/> is in column 2, and this is the only <icon id=\"Dragon\"/> or <icon id=\"Butterfly\"/> that "
				"can be next to it, so <icon id=\"Dragon\"/> goes here\nSet the <icon id=\"Dragon\"/> in this cell."));
			Steps.Last().Focus.Add(FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 });	// and the star
			// Its third: the ladybug (column 3) next to the griffin or the orange; the griffin (columns 2 or 4) is next to it
			for (const int32 Column : { 1, 3 })
			{
				ClueStep(2, 3, Column, TEXT("Orange"), 1, true, NSLOCTEXT("LessonTutorial", "NeighborOrange",
					"<icon id=\"Griffin\"/> can only be next to <icon id=\"Ladybug\"/> so <icon id=\"Orange\"/> can't be next to "
					"<icon id=\"Ladybug\"/>\nEliminate the <icon id=\"Orange\"/> from this cell."));
				Steps.Last().Focus.Append({ FLessonTutorialFocus{ INDEX_NONE, 2, 2, 2 }, FLessonTutorialFocus{ INDEX_NONE, 1, 1, 1 },
					FLessonTutorialFocus{ INDEX_NONE, 3, 1, 1 } });	// the ladybug, and the griffin's two cells
			}
			// The generated next one, written out (step 17 follows it): its fifth clue, the peach next to the phoenix or the
			// triangle
			ClueStep(4, 3, 3, TEXT("Peach"), 3, true, NSLOCTEXT("LessonTutorial", "NeighborPeach",
				"Neither <icon id=\"Phoenix\"/> nor <icon id=\"Triangle\"/> can be next to this column, so <icon id=\"Peach\"/> "
				"can't be here\nEliminate the <icon id=\"Peach\"/> from this cell."));
			// Its sixth: the apple next to the heart (column 4) or the star (column 2), neither next to column 2
			ClueStep(5, 3, 1, TEXT("Apple"), 0, true, NSLOCTEXT("LessonTutorial", "NeighborAppleSecond",
				"Neither <icon id=\"Heart\"/> nor <icon id=\"Star\"/> can be next to this column, so <icon id=\"Apple\"/> can't be here"
				"\nEliminate the <icon id=\"Apple\"/> from this cell."));
			// The same clue: in column 3 the apple would be next to both
			ClueStep(5, 3, 2, TEXT("Apple"), 0, true, NSLOCTEXT("LessonTutorial", "NeighborAppleBoth",
				"<icon id=\"Apple\"/> would be next to both <icon id=\"Star\"/> and <icon id=\"Heart\"/> if it were here. It can't "
				"be next to both.\nEliminate the <icon id=\"Apple\"/> from this cell."));
			Steps.Last().Focus.Append({ FLessonTutorialFocus{ INDEX_NONE, 1, 0, 0 }, Heart });	// the star and the heart
			// The generated last one, written out for its popup's place (up over row 2's lower part, clear of the clue): its
			// eighth clue, the phoenix next to the unicorn or the star. That solves it (the generated ending follows)
			ClueStep(7, 1, 1, TEXT("Phoenix"), 2, false, NSLOCTEXT("LessonTutorial", "NeighborPhoenix",
				"<icon id=\"Phoenix\"/> is next to <icon id=\"Unicorn\"/> or <icon id=\"Star\"/>, so it's in column 2 or 3. "
				"There's no <icon id=\"Phoenix\"/> in column 3, so it goes here\nSet the <icon id=\"Phoenix\"/> in this cell."));
			Steps.Last().Place = ETutorialPopupPlace::BelowRow2;
			Steps.Last().RaiseRows = .4f;
		}
		return Steps;
	}
}

void UGamePanelWidget::SetTutorialPopupIcons(UTutorialPopup* Popup)
{
	for (const auto& Icon : TutorialMessageIcons::All)
	{
		Popup->SetIcon(Icon[0], LoadObject<UTexture2D>(nullptr, Icon[1]));
	}
}

UPuzzle* UGamePanelWidget::GetTutorialPuzzle() const
{
	// The puzzle screen's puzzle (WBP_Happiness.ThePuzzle)
	const UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	const FObjectPropertyBase* Property = Screen ? FindFProperty<FObjectPropertyBase>(Screen->GetClass(), TEXT("ThePuzzle")) : nullptr;
	return Property ? Cast<UPuzzle>(Property->GetObjectPropertyValue_InContainer(Screen)) : nullptr;
}

UWidget* UGamePanelWidget::FindClueWidget(const UClue* Clue) const
{
	// The clue panels' clue widgets (WBP_ClueBase) hold their clue in their Clue variable; its icon box, as GetShownClues
	const UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	UWidget* Found = nullptr;
	for (const FName PanelName : { FName(TEXT("VerticalCluePanel")), FName(TEXT("HorizontalCluePanel")) })
	{
		const UUserWidget* Panel = Screen && Clue ? Cast<UUserWidget>(Screen->GetWidgetFromName(PanelName)) : nullptr;
		if (!Panel || !Panel->WidgetTree || Found)
		{
			continue;
		}
		Panel->WidgetTree->ForEachWidget([Clue, &Found](UWidget* Widget)
		{
			UClueWidget* ClueWidget = Cast<UClueWidget>(Widget);
			const FObjectPropertyBase* Property = ClueWidget && !Found
				? FindFProperty<FObjectPropertyBase>(ClueWidget->GetClass(), TEXT("Clue")) : nullptr;
			if (Property && ClueWidget->IsVisible() && Property->GetObjectPropertyValue_InContainer(ClueWidget) == Clue)
			{
				UWidget* Icons = ClueWidget->GetWidgetFromName(TEXT("HorizontalBox"));
				Icons = Icons ? Icons : ClueWidget->GetWidgetFromName(TEXT("VerticalBox"));
				Found = Icons ? Icons : ClueWidget;
			}
		});
	}
	return Found;
}

bool UGamePanelWidget::MakeLessonTutorialStep(ECampaignLesson Lesson, int32 Index, FLessonTutorialStep& Out)
{
	// Hand-written steps
	// (Hand-written steps with no final step among them go on with the generated ones)
	const TArray<FLessonTutorialStep> Steps = GetLessonTutorialSteps(Lesson);
	if (Steps.IsValidIndex(Index))
	{
		Out = Steps[Index];
		// A circle on a clue of the lesson: the puzzle's clues of the lesson, in its order
		TArray<UClue*> LessonClues;
		if (UPuzzle* Puzzle = GetTutorialPuzzle())
		{
			for (UClue* Clue : Puzzle->m_Clues)
			{
				if (Clue && Clue->GetCampaignLesson() == Lesson)
				{
					LessonClues.Add(Clue);
				}
			}
		}
		for (FLessonTutorialFocus& Focus : Out.Focus)
		{
			if (LessonClues.IsValidIndex(Focus.LessonClueIndex))
			{
				Focus.Clue = LessonClues[Focus.LessonClueIndex];
			}
		}
		return true;
	}
	if (Steps.Num() > 0 && (Index < Steps.Num() || Steps.Last().bFinal))
	{
		return false;
	}

	// Or from the hints, on the board as it is: the lesson's clue first, then a step for each hint (the clue and the
	// cell, the hint's explanation, set or eliminate the icon), until the puzzle is solved; then the solved grid
	UPuzzle* Puzzle = GetTutorialPuzzle();
	if (!Puzzle)
	{
		return false;
	}
	Out = FLessonTutorialStep();
	const FString Name = UCampaignTree::GetLessonDisplayName(Lesson).ToString();
	if (Puzzle->IsSolved())
	{
		Out.Focus = { FLessonTutorialFocus{} };
		Out.Message = FText::Format(NSLOCTEXT("LessonTutorial", "AutoSolved", "You now understand the basics of how to use the '{0}' clue."),
			FText::FromString(Name));
		Out.Place = ETutorialPopupPlace::Bottom;
		Out.bFinal = true;
		return true;
	}
	if (Index == 0)
	{
		// The clue the first step uses, if it's the lesson's; else the puzzle's first clue of the lesson's
		const UHint* FirstHint = MakeTutorialHint(Lesson);
		UClue* First = FirstHint ? FirstHint->TheClue : nullptr;
		if (!First || First->GetCampaignLesson() != Lesson)
		{
			UClue* const* OfLesson = Puzzle->m_Clues.FindByPredicate([Lesson](const UClue* Clue)
			{
				return Clue && Clue->GetCampaignLesson() == Lesson;
			});
			First = OfLesson ? *OfLesson : First;
		}
		FLessonTutorialFocus ClueFocus;
		ClueFocus.Clue = First;
		Out.Focus = { ClueFocus };
		Out.Message = MakeLessonClueIntro(Lesson);
		Out.Place = ETutorialPopupPlace::ClueCloseUp;
		return true;
	}
	UHint* Hint = MakeTutorialHint(Lesson);
	const TCHAR* IconName = Hint ? GetTutorialIconName(Hint->Row, Hint->Icon) : nullptr;
	if (!Hint || !IconName)
	{
		return false;
	}
	if (Hint->TheClue && FindClueWidget(Hint->TheClue))
	{
		FLessonTutorialFocus ClueFocus;
		ClueFocus.Clue = Hint->TheClue;
		Out.Focus.Add(ClueFocus);
	}
	// Not Same Column: a vertical clue of two icons circles both of its rows in the column (one circle when they're next to
	// each other), not just the cell
	const UClue* HintClue = Hint->TheClue;
	if (Lesson == ECampaignLesson::TwoNot && HintClue && HintClue->m_Type == eClueType::Vertical
		&& (HintClue->m_VerticalType == eVerticalType::Two || HintClue->m_VerticalType == eVerticalType::TwoNot)
		&& (HintClue->m_iRow == Hint->Row || HintClue->m_iRow2 == Hint->Row))
	{
		const int32 Top = FMath::Min(HintClue->m_iRow, HintClue->m_iRow2);
		const int32 Bottom = FMath::Max(HintClue->m_iRow, HintClue->m_iRow2);
		if (Bottom - Top <= 1)
		{
			Out.Focus.Add(FLessonTutorialFocus{ INDEX_NONE, Hint->Col, Top, Bottom });
		}
		else
		{
			Out.Focus.Add(FLessonTutorialFocus{ INDEX_NONE, Hint->Col, Top, Top });
			Out.Focus.Add(FLessonTutorialFocus{ INDEX_NONE, Hint->Col, Bottom, Bottom });
		}
	}
	else
	{
		Out.Focus.Add(FLessonTutorialFocus{ INDEX_NONE, Hint->Col, Hint->Row, Hint->Row });
	}
	Out.Row = Hint->Row;
	Out.Column = Hint->Col;
	Out.Icon = IconName;
	Out.bEliminate = !Hint->bSetFinalIcon;
	Out.IconIndex = Hint->Icon;
	const FString Explanation = ClueHelpToRichText(Hint->GetExplanation());
	const FText Action = Out.bEliminate
		? FText::Format(NSLOCTEXT("LessonTutorial", "AutoEliminate", "Eliminate the <icon id=\"{0}\"/> from this cell."), FText::FromString(IconName))
		: FText::Format(NSLOCTEXT("LessonTutorial", "AutoSet", "Set the <icon id=\"{0}\"/> in this cell."), FText::FromString(IconName));
	Out.Message = FText::FromString(Explanation + TEXT("\n") + Action.ToString());
	Out.Place = ETutorialPopupPlace::BelowGridRightOfClues;
	return true;
}

UHint* UGamePanelWidget::MakeTutorialHint(ECampaignLesson Lesson)
{
	// One deduction straight from a clue and the board (UHint::Init without bPreferPlacement, as the rating solve's
	// steps): mostly an elimination ("[Ladybug] can't be in column 1, so [Phoenix] can't be here"), not the Hint button's
	// placement worked out across several columns. The lesson's clues first, in the puzzle's order, then the others on
	// screen
	UPuzzle* Puzzle = GetTutorialPuzzle();
	if (!Puzzle)
	{
		return nullptr;
	}
	for (const bool bLessonClues : { true, false })
	{
		for (UClue* Clue : Puzzle->m_Clues)
		{
			if (!Clue || (Clue->GetCampaignLesson() == Lesson) != bLessonClues || !FindClueWidget(Clue))
			{
				continue;
			}
			// Its outer is the puzzle: GetExplanation reads the board from it
			UHint* Hint = NewObject<UHint>(Puzzle);
			if (Hint->Init(*Puzzle, *Clue, false))
			{
				return Hint;
			}
		}
	}
	return nullptr;
}

void UGamePanelWidget::UpdateLessonTutorial(UGridPanel* Grid)
{
	UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
	UCanvasPanel* ScreenCanvas = Screen ? Cast<UCanvasPanel>(Screen->GetRootWidget()) : nullptr;
	const TOptional<ECampaignLesson> Lesson = UCampaignSubsystem::GetPlayingLessonTutorial(this);
	const int32 Start = Lesson.IsSet() ? UCampaignSubsystem::GetTutorialStarts(this) : -1;
	if (Start != LessonFocusStart)
	{
		// Not a lesson tutorial, or a new start of one: the last walkthrough goes
		EndLessonTutorial();
		LessonFocusStart = Start;
		LessonStep = INDEX_NONE;
	}
	if (!Lesson.IsSet() || !Grid || !ScreenCanvas)
	{
		return;
	}
	// Over the whole puzzle screen, once the grid is laid out (only at the start: the walkthrough is over once its focus
	// goes)
	if (!LessonFocus.IsValid())
	{
		if (LessonStep != INDEX_NONE || ScreenCanvas->GetCachedGeometry().GetLocalSize().IsNearlyZero()
			|| Grid->GetCachedGeometry().GetLocalSize().IsNearlyZero() || !GetTutorialPuzzle())
		{
			return;
		}
		UFocusOverlay* Overlay = Screen->WidgetTree->ConstructWidget<UFocusOverlay>(UFocusOverlay::StaticClass());
		UCanvasPanelSlot* OverlaySlot = ScreenCanvas->AddChildToCanvas(Overlay);
		OverlaySlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		OverlaySlot->SetOffsets(FMargin(0.f));
		OverlaySlot->SetZOrder(TutorialFocusZOrder);
		LessonFocus = Overlay;
		TutorialGrid = Grid;
		StartLessonTutorialStep(0);
		if (!LessonFocus.IsValid())
		{
			return;
		}
	}

	const FLessonTutorialStep& Step = LessonCurrentStep;
	LessonStepTime += FSlateApplication::Get().GetDeltaTime();
	// The circles that come in after another (FLessonTutorialFocus::After), off it once it has arrived; the popup waits
	// for them (from now)
	if (bLessonLaterFocusPending && LessonWindowStep == 0 && LessonStepTime >= TutorialFocusSeconds)
	{
		bLessonLaterFocusPending = false;
		LessonStepTime = 0.f;
		for (const FLessonTutorialFocus& Focus : Step.Focus)
		{
			if (Step.Focus.IsValidIndex(Focus.After))
			{
				const FLessonTutorialFocus& From = Step.Focus[Focus.After];
				LessonFocus->AddFocusMove(GetLessonFocusWidgets(From), GetLessonFocusWidgets(Focus), 0.f, TutorialFocusSeconds, 0.f,
					Focus.IsClue(), From.IsClue());
			}
		}
	}
	if (Step.Row != INDEX_NONE)
	{
		UUserWidget* Dialog = GetCellDialog();
		const bool bDialogOpen = Dialog && Dialog->IsVisible();
		const UTexture* IconTexture = LoadObject<UTexture2D>(nullptr, TutorialMessageIcons::Find(Step.Icon));
		const FObjectPropertyBase* Selected = Dialog ? FindFProperty<FObjectPropertyBase>(Dialog->GetClass(), TEXT("SelectedIcon")) : nullptr;
		// Placed (mouse: clicked in; touch: committed in the cell window, now closed), or the icon eliminated: the next step
		if (!bDialogOpen && (Step.bEliminate ? IsTutorialIconRuledOut(Step.Row, Step.Column, Step.IconIndex)
			: IsTutorialCellPlaced(Step.Row, Step.Column)))
		{
			StartLessonTutorialStep(LessonStep + 1);
			return;
		}
		// Touch: the cell window open on the cell (it shows the icon), then its icon selected, then Confirm pressed (it
		// places the icon and clears SelectedIcon) or Eliminate (it hides the icon, and its button says Restore, the
		// window's EliminatedButtonText): the window's icon, Confirm (Eliminate) and Commit, each alone taking input
		if (LessonWindowStep == 0 && IsTutorialTouch())
		{
			if (UWidget* Icon = FindCellDialogIcon(IconTexture))
			{
				StartLessonWindowStep(1, Icon);
			}
		}
		else if (LessonWindowStep == 1)
		{
			UWidget* Icon = FindCellDialogIcon(IconTexture);
			if (Selected && Icon && Selected->GetObjectPropertyValue_InContainer(Dialog) == Icon)
			{
				StartLessonWindowStep(2, Icon);
			}
		}
		else if (LessonWindowStep == 2 && bDialogOpen)
		{
			const FStrProperty* ButtonText = FindFProperty<FStrProperty>(Dialog->GetClass(), TEXT("EliminatedButtonText"));
			if (Step.bEliminate ? ButtonText && ButtonText->GetPropertyValue_InContainer(Dialog) == TEXT("Restore")
				: Selected && !Selected->GetObjectPropertyValue_InContainer(Dialog))
			{
				StartLessonWindowStep(3, nullptr);
			}
		}
	}
	// Once the circles have got where the step takes them: its popup
	if (!LessonPopup.IsValid() && LessonStepTime >= TutorialFocusSeconds && (!bLessonLaterFocusPending || LessonWindowStep != 0))
	{
		FText Message = Step.Message;
		if (LessonWindowStep == 1)
		{
			Message = FText::Format(NSLOCTEXT("LessonTutorial", "SelectDialog", "Tap on the <icon id=\"{0}\"/> icon to select it."),
				FText::FromString(Step.Icon));
		}
		else if (LessonWindowStep == 2)
		{
			Message = Step.bEliminate
				? FText::Format(NSLOCTEXT("LessonTutorial", "EliminateDialog",
					"Tap the Eliminate button to remove the <icon id=\"{0}\"/> from this cell."), FText::FromString(Step.Icon))
				: FText::Format(NSLOCTEXT("LessonTutorial", "ConfirmDialog",
					"Tap the Confirm button to set the <icon id=\"{0}\"/> in this cell."), FText::FromString(Step.Icon));
		}
		else if (LessonWindowStep == 3)
		{
			Message = NSLOCTEXT("Tutorial", "CommitDialog", "Tap the Commit button to apply this change to the puzzle.");
		}
		UTutorialPopup* Popup = Screen->WidgetTree->ConstructWidget<UTutorialPopup>(UTutorialPopup::StaticClass());
		// A step with a cell moves on by what the player does, not Next
		Popup->bShowNext = Step.Row == INDEX_NONE;
		// The last step: Finish (its Next) and Repeat left of it. Reaching it, the lesson's tutorial is done (opening the
		// lesson no longer offers it)
		if (Step.bFinal)
		{
			const TOptional<ECampaignLesson> Playing = UCampaignSubsystem::GetPlayingLessonTutorial(this);
			UCampaignSubsystem* Campaign = UCampaignSubsystem::Get(this);
			if (Playing.IsSet() && Campaign)
			{
				Campaign->SetLessonTutorialDone(Playing.GetValue());
			}
			Popup->NextLabel = NSLOCTEXT("LessonTutorial", "Finish", "Finish");
			Popup->SecondLabel = NSLOCTEXT("LessonTutorial", "Repeat", "Repeat");
			Popup->OnSecond.AddUniqueDynamic(this, &UGamePanelWidget::HandleLessonTutorialRepeat);
		}
		SetTutorialPopupIcons(Popup);
		Popup->SetMessage(Message);
		UCanvasPanelSlot* PopupSlot = ScreenCanvas->AddChildToCanvas(Popup);
		PopupSlot->SetAutoSize(true);
		// Just above the focus (which goes above the cell window for its steps)
		const UCanvasPanelSlot* FocusSlot = Cast<UCanvasPanelSlot>(LessonFocus->Slot);
		PopupSlot->SetZOrder((FocusSlot ? FocusSlot->GetZOrder() : TutorialFocusZOrder) + 1);
		Popup->OnNext.AddUniqueDynamic(this, &UGamePanelWidget::HandleLessonTutorialNext);
		LessonPopup = Popup;
	}
	// The cell window's steps over its buttons (an elimination's Eliminate step left of Eliminate, which takes input)
	const ETutorialPopupPlace Place = LessonWindowStep == 0 ? Step.Place
		: LessonWindowStep == 2 && Step.bEliminate ? ETutorialPopupPlace::CellWindowEliminate : ETutorialPopupPlace::CellWindow;
	PlaceTutorialPopupAt(LessonPopup.Get(), Grid, ScreenCanvas, Place, LessonWindowStep == 0 ? Step.RaiseRows : 0.f);
}

void UGamePanelWidget::HandleLessonTutorialNext()
{
	const TOptional<ECampaignLesson> Lesson = UCampaignSubsystem::GetPlayingLessonTutorial(this);
	// The last step's Next is Finish: the puzzle screen closes onto the Lessons screen with the lesson's popup open
	if (Lesson.IsSet() && LessonFocus.IsValid() && LessonCurrentStep.bFinal)
	{
		if (UCanvasPanel* Menu = CloseTutorialScreen())
		{
			for (UWidget* Child : Menu->GetAllChildren())
			{
				if (UHappinessModeWidget* Mode = Cast<UHappinessModeWidget>(Child))
				{
					Mode->ShowLessonsAt(Lesson.GetValue());
					break;
				}
			}
		}
		return;
	}
	StartLessonTutorialStep(LessonStep + 1);
}

void UGamePanelWidget::HandleLessonTutorialRepeat()
{
	// The puzzle screen closes and the lesson's tutorial plays again from its start, as its popup's Tutorial button does
	// (as the main tutorial's Restart Tutorial: the mode screen hides and the Lessons tree plays it)
	const TOptional<ECampaignLesson> Lesson = UCampaignSubsystem::GetPlayingLessonTutorial(this);
	UCanvasPanel* Menu = Lesson.IsSet() ? CloseTutorialScreen() : nullptr;
	if (!Menu)
	{
		return;
	}
	UCampaignTreeWidget* Tree = nullptr;
	for (UWidget* Child : Menu->GetAllChildren())
	{
		if (UHappinessModeWidget* Mode = Cast<UHappinessModeWidget>(Child))
		{
			Mode->Hide();
		}
		Tree = Tree ? Tree : Cast<UCampaignTreeWidget>(Child);
	}
	if (Tree)
	{
		Tree->PlayLessonTutorial(Lesson.GetValue());
	}
}

void UGamePanelWidget::StartLessonTutorialStep(int32 NewStep)
{
	const TOptional<ECampaignLesson> Lesson = UCampaignSubsystem::GetPlayingLessonTutorial(this);
	const TArray<FLessonTutorialFocus> PreviousFocus = LessonStep != INDEX_NONE ? LessonCurrentStep.Focus : TArray<FLessonTutorialFocus>();
	LessonStep = NewStep;
	LessonWindowStep = 0;
	LessonStepTime = 0.f;
	if (LessonPopup.IsValid())
	{
		LessonPopup->RemoveFromParent();
	}
	LessonPopup.Reset();
	// After the last step the walkthrough is over: the puzzle plays on as usual
	FLessonTutorialStep Step;
	if (!Lesson.IsSet() || !LessonFocus.IsValid() || !MakeLessonTutorialStep(Lesson.GetValue(), NewStep, Step))
	{
		EndLessonTutorial();
		return;
	}
	LessonCurrentStep = Step;
	// Back under the screen's dialogs (a cell window step raised it over the window)
	if (UCanvasPanelSlot* FocusSlot = Cast<UCanvasPanelSlot>(LessonFocus->Slot))
	{
		FocusSlot->SetZOrder(TutorialFocusZOrder);
	}
	const auto Widgets = [this](const FLessonTutorialFocus& Focus) { return GetLessonFocusWidgets(Focus); };
	// A circle the last step had stays. A new one moves off the last step's circle of its kind that this step doesn't
	// keep (cells from cells, a clue from a clue), or else off the last step's first circle (the first step's, off the
	// grid)
	// One that comes in after another (After) waits for it (UpdateLessonTutorial)
	LessonFocus->ClearFocus();
	bLessonLaterFocusPending = false;
	for (const FLessonTutorialFocus& Focus : Step.Focus)
	{
		const bool bTight = Focus.IsClue();
		const TArray<UWidget*> To = Widgets(Focus);
		if (PreviousFocus.Contains(Focus))
		{
			LessonFocus->AddFocusMove(To, To, 0.f, 0.f, 0.f, bTight, bTight);
			continue;
		}
		if (Step.Focus.IsValidIndex(Focus.After))
		{
			bLessonLaterFocusPending = true;
			continue;
		}
		const FLessonTutorialFocus* FromFocus = PreviousFocus.FindByPredicate([&Step, bTight](const FLessonTutorialFocus& Previous)
		{
			return Previous.IsClue() == bTight && !Step.Focus.Contains(Previous);
		});
		if (!FromFocus && PreviousFocus.Num() > 0)
		{
			FromFocus = &PreviousFocus[0];
		}
		const TArray<UWidget*> From = FromFocus ? Widgets(*FromFocus)
			: TutorialGrid.IsValid() ? TArray<UWidget*>{ TutorialGrid.Get() } : TArray<UWidget*>();
		const bool bFromTight = FromFocus && FromFocus->IsClue();
		LessonFocus->AddFocusMove(From, To, 0.f, TutorialFocusSeconds, FromFocus ? 0.f : 8.f, bTight, bFromTight);
	}
	// Only the popup's Next takes input; or only the step's cell (and, touch, the cell window it opens)
	LessonFocus->SetInputWindow({});
	LessonFocus->SetBlocksInput(true);
	if (Step.Row != INDEX_NONE)
	{
		TArray<UWidget*> Window = GetGridCells(Step.Column, Step.Row, Step.Row);
		if (UWidget* CellDialog = IsTutorialTouch() ? GetCellDialog() : nullptr)
		{
			Window.Add(CellDialog);
		}
		// Mouse: only the step's icon in the cell (the cell's other icons take clicks of their own: another could be
		// eliminated or set instead)
		int32 IconIndex = Step.IconIndex;
		for (int32 Icon = 0; IconIndex == INDEX_NONE && Step.Icon && Icon < 4; Icon++)
		{
			const TCHAR* Name = GetTutorialIconName(Step.Row, Icon);
			IconIndex = Name && FCString::Strcmp(Name, Step.Icon) == 0 ? Icon : INDEX_NONE;
		}
		UWidget* IconWidget = !IsTutorialTouch() && Window.Num() > 0 ? GetCellIconWidget(Window[0], IconIndex) : nullptr;
		LessonFocus->SetInputWindow(IconWidget ? TArray<UWidget*>{ IconWidget } : Window);
		// And only the click the step wants: left sets the icon, right eliminates it (WBP_Happiness CellIconLeftClicked,
		// CellIconRightClicked); the others would do the wrong thing
		if (IconWidget)
		{
			LessonFocus->SetInputWindowButton(Step.bEliminate ? EKeys::RightMouseButton : EKeys::LeftMouseButton);
		}
	}
}

UWidget* UGamePanelWidget::GetCellIconWidget(UWidget* Cell, int32 Icon)
{
	// WBP_Cell's AllIcons: its candidate icons' widgets (WBP_Icon), in icon order
	const FArrayProperty* Property = Cell ? FindFProperty<FArrayProperty>(Cell->GetClass(), TEXT("AllIcons")) : nullptr;
	const FObjectPropertyBase* Inner = Property ? CastField<FObjectPropertyBase>(Property->Inner) : nullptr;
	if (!Inner)
	{
		return nullptr;
	}
	FScriptArrayHelper Icons(Property, Property->ContainerPtrToValuePtr<void>(Cell));
	return Icons.IsValidIndex(Icon) ? Cast<UWidget>(Inner->GetObjectPropertyValue(Icons.GetRawPtr(Icon))) : nullptr;
}

TArray<UWidget*> UGamePanelWidget::GetLessonFocusWidgets(const FLessonTutorialFocus& Focus) const
{
	if (Focus.Clue.IsValid())
	{
		UWidget* ClueWidget = FindClueWidget(Focus.Clue.Get());
		return ClueWidget ? TArray<UWidget*>{ ClueWidget } : TArray<UWidget*>();
	}
	if (Focus.VerticalClue == INDEX_NONE && Focus.Column == INDEX_NONE)
	{
		return TutorialGrid.IsValid() ? TArray<UWidget*>{ TutorialGrid.Get() } : TArray<UWidget*>();
	}
	if (Focus.VerticalClue == INDEX_NONE)
	{
		TArray<UWidget*> Cells;
		for (int32 Column = Focus.Column; Column <= FMath::Max(Focus.Column, Focus.LastColumn); Column++)
		{
			Cells.Append(GetGridCells(Column, Focus.FirstRow, Focus.LastRow));
		}
		return Cells;
	}
	const TArray<UWidget*> Clues = GetShownClues(TEXT("VerticalCluePanel"), true);
	return Clues.IsValidIndex(Focus.VerticalClue) ? TArray<UWidget*>{ Clues[Focus.VerticalClue] } : TArray<UWidget*>();
}

void UGamePanelWidget::StartLessonWindowStep(int32 WindowStep, UWidget* Icon)
{
	UUserWidget* Dialog = GetCellDialog();
	if (LessonStep == INDEX_NONE || !LessonFocus.IsValid() || !Dialog)
	{
		return;
	}
	const FLessonTutorialStep& Step = LessonCurrentStep;
	// One circle, moving on from the last thing in focus: the cell, the window's icon, its Confirm (or Eliminate), its
	// Commit
	UWidget* Confirm = Dialog->GetWidgetFromName(Step.bEliminate ? TEXT("SizeBox_Eliminate") : TEXT("SizeBox_Confirm"));
	UWidget* Commit = Dialog->GetWidgetFromName(TEXT("Button_Done"));
	UWidget* To = WindowStep == 1 ? Icon : WindowStep == 2 ? Confirm : Commit;
	if (!To)
	{
		return;
	}
	const TArray<UWidget*> From = WindowStep == 1 ? GetGridCells(Step.Column, Step.Row, Step.Row)
		: WindowStep == 2 ? TArray<UWidget*>{ Icon } : TArray<UWidget*>{ Confirm };
	LessonWindowStep = WindowStep;
	LessonStepTime = 0.f;
	if (LessonPopup.IsValid())
	{
		LessonPopup->RemoveFromParent();
	}
	LessonPopup.Reset();
	// Above the cell window (it's drawn over the screen's dim otherwise), so what the step is about is in focus
	const UCanvasPanelSlot* DialogSlot = Cast<UCanvasPanelSlot>(Dialog->Slot);
	if (UCanvasPanelSlot* FocusSlot = Cast<UCanvasPanelSlot>(LessonFocus->Slot); FocusSlot && DialogSlot)
	{
		FocusSlot->SetZOrder(FMath::Max(TutorialFocusZOrder, DialogSlot->GetZOrder() + 1));
	}
	LessonFocus->ClearFocus();
	LessonFocus->AddFocusMove(From, { To }, WindowStep == 1 ? 0.f : 8.f, TutorialFocusSeconds, 8.f, true, true);
	LessonFocus->SetInputWindow({ To });
}

void UGamePanelWidget::EndLessonTutorial()
{
	if (LessonFocus.IsValid())
	{
		LessonFocus->SetInputWindow({});
		LessonFocus->RemoveFromParent();
	}
	if (LessonPopup.IsValid())
	{
		LessonPopup->RemoveFromParent();
	}
	LessonFocus.Reset();
	LessonPopup.Reset();
	LessonWindowStep = 0;
	LessonStepTime = 0.f;
}

void UGamePanelWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bBursting)
	{
		UpdateFireworks(InDeltaTime);
	}
	else if (FiredCells.Num() > 0 && !IsFireworksPuzzleComplete())
	{
		// Restarted or another puzzle: the board shows its icons again
		EndFireworks();
	}
	if (!Border_44)
	{
		return;
	}

	UGridPanel* BoardGrid = nullptr;
	for (UWidget* Child : Border_44->GetAllChildren())
	{
		UGridPanel* Grid = Cast<UGridPanel>(Child);
		BoardGrid = !BoardGrid && Grid && Grid->GetChildrenCount() > 0 ? Grid : BoardGrid;
	}
	UpdateTutorialFocus(BoardGrid);
	UpdateLessonTutorial(BoardGrid);

	for (UWidget* Child : Border_44->GetAllChildren())
	{
		UGridPanel* Grid = Cast<UGridPanel>(Child);
		UCanvasPanelSlot* CanvasSlot = Grid ? Cast<UCanvasPanelSlot>(Grid->Slot) : nullptr;
		if (!CanvasSlot || Grid->GetChildrenCount() == 0)
		{
			continue;
		}

		int32 Rows = 0;
		int32 Columns = 0;
		for (UWidget* Cell : Grid->GetAllChildren())
		{
			if (const UGridSlot* CellSlot = Cast<UGridSlot>(Cell->Slot))
			{
				Rows = FMath::Max(Rows, CellSlot->GetRow() + 1);
				Columns = FMath::Max(Columns, CellSlot->GetColumn() + 1);
			}
		}

		// Large puzzles use the strip normally reserved for the inline clue description.
		UUserWidget* Screen = GetParent() ? GetParent()->GetTypedOuter<UUserWidget>() : nullptr;
		UWidget* HintPanel = Screen ? Screen->GetWidgetFromName(TEXT("HelpPanel")) : nullptr;
		UCanvasPanelSlot* PanelSlot = Cast<UCanvasPanelSlot>(Slot);
		UCanvasPanelSlot* HintSlot = HintPanel ? Cast<UCanvasPanelSlot>(HintPanel->Slot) : nullptr;
		if (PanelSlot && HintSlot)
		{
			if (!bSavedHintLayout)
			{
				NormalPanelTop = PanelSlot->GetOffsets().Top;
				NormalHintVisibility = HintPanel->GetVisibility();
				bSavedHintLayout = true;
			}
			const bool bLargePuzzle = Rows >= 7;
			const ESlateVisibility HintVisibility = bLargePuzzle ? ESlateVisibility::Collapsed : NormalHintVisibility;
			if (HintPanel->GetVisibility() != HintVisibility)
			{
				HintPanel->SetVisibility(HintVisibility);
			}
			FMargin PanelOffsets = PanelSlot->GetOffsets();
			const float PanelTop = bLargePuzzle ? HintSlot->GetOffsets().Top : NormalPanelTop;
			if (!FMath::IsNearlyEqual(PanelOffsets.Top, PanelTop))
			{
				PanelOffsets.Top = PanelTop;
				PanelSlot->SetOffsets(PanelOffsets);
			}
		}

		const FVector2D Available = Border_44->GetCachedGeometry().GetLocalSize();
		if (Rows == 0 || Columns == 0 || Available.X <= 0.f || Available.Y <= 0.f)
		{
			continue;
		}
		// Let both icon rows fill the cell; the painted frame draws over their outside edges.
		const float CellHeight = Available.Y / Rows;
		const float FrameInset = 0.f;
		const float IconHeight = FMath::Max(0.f, (CellHeight - FrameInset * 2.f) / 2.f);
		const float ColumnGap = 4.f;
		const int32 IconsPerRow = FMath::DivideAndRoundUp(Columns, 2);
		const float CellWidth = IconHeight * IconsPerRow + FrameInset * 2.f;
		const float GridWidth = FMath::Min(static_cast<float>(Available.X), (CellWidth + ColumnGap) * Columns);
		const float AllocatedCellWidth = GridWidth / Columns - ColumnGap;
		const float ContentWidth = FMath::Max(0.f, AllocatedCellWidth - FrameInset * 2.f);
		const float IconWidth = FMath::Min(IconHeight, ContentWidth / IconsPerRow);
		// Icons stay square. Where the width limits them (wider screens, like iPads), the grid gets shorter instead of
		// leaving spare height in every cell, so the icons still fill their cells top to bottom.
		const float GridHeight = FMath::Min(static_cast<float>(Available.Y), (IconWidth * 2.f + FrameInset * 2.f) * Rows);
		for (UWidget* Cell : Grid->GetAllChildren())
		{
			if (UGridSlot* CellSlot = Cast<UGridSlot>(Cell->Slot))
			{
				const FMargin CellPadding(ColumnGap / 2.f, 0.f);
				if (CellSlot->GetPadding() != CellPadding)
				{
					CellSlot->SetPadding(CellPadding);
				}
			}
			if (UUserWidget* CellWidget = Cast<UUserWidget>(Cell))
			{
				for (const FName RowName : {FName(TEXT("TopRowIcons")), FName(TEXT("BottomRowIcons"))})
				{
					if (UHorizontalBox* IconRow = Cast<UHorizontalBox>(CellWidget->GetWidgetFromName(RowName)))
					{
						if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(IconRow->Slot))
						{
							// Give a short row only the width its icons need, with equal space outside the group.
							const float SidePadding = FMath::Max(0.f, (ContentWidth - IconWidth * IconRow->GetChildrenCount()) / 2.f);
							FMargin RowPadding = RowSlot->GetPadding();
							if (!FMath::IsNearlyEqual(RowPadding.Left, SidePadding) || !FMath::IsNearlyEqual(RowPadding.Right, SidePadding))
							{
								RowPadding.Left = RowPadding.Right = SidePadding;
								RowSlot->SetPadding(RowPadding);
							}
							if (RowSlot->GetHorizontalAlignment() != HAlign_Fill)
							{
								RowSlot->SetHorizontalAlignment(HAlign_Fill);
							}
						}
						for (UWidget* Icon : IconRow->GetAllChildren())
						{
							if (UUserWidget* IconWidget = Cast<UUserWidget>(Icon))
							{
								if (UScaleBox* IconScale = Cast<UScaleBox>(IconWidget->GetWidgetFromName(TEXT("ScaleBox"))))
								{
									if (IconScale->GetStretch() != EStretch::ScaleToFit)
									{
										IconScale->SetStretch(EStretch::ScaleToFit);
									}
									// Width-limited icons meet at the cell center; spare height stays outside both rows.
									UWidget* Content = IconScale->GetContent();
									if (UScaleBoxSlot* ContentSlot = Content ? Cast<UScaleBoxSlot>(Content->Slot) : nullptr)
									{
										const EVerticalAlignment Align = RowName == TEXT("TopRowIcons") ? VAlign_Bottom : VAlign_Top;
										if (ContentSlot->GetVerticalAlignment() != Align) ContentSlot->SetVerticalAlignment(Align);
									}

								}
							}
							if (UHorizontalBoxSlot* IconSlot = Cast<UHorizontalBoxSlot>(Icon->Slot))
							{
								if (IconSlot->GetSize().SizeRule != ESlateSizeRule::Fill)
								{
									IconSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
								}
							}
						}
					}
				}
			}
		}

		// Centred in the area: a grid shorter than the area gets equal space above and below
		const FAnchors Anchors(0.5f, 0.5f, 0.5f, 0.5f);
		const FVector2D Alignment(0.5f, 0.5f);
		const FMargin Offsets(0.f, 0.f, GridWidth, GridHeight);
		if (CanvasSlot->GetAnchors() != Anchors || CanvasSlot->GetAlignment() != Alignment || CanvasSlot->GetOffsets() != Offsets)
		{
			CanvasSlot->SetAnchors(Anchors);
			CanvasSlot->SetAlignment(Alignment);
			CanvasSlot->SetOffsets(Offsets);
		}
		// The outer column padding is only for spacing between cells, not a second border gutter.
		const FMargin SurfaceOffsets(0.f, 0.f, FMath::Max(0.f, GridWidth - ColumnGap), GridHeight);
		for (const FName SurfaceName : {FName(TEXT("PanelSurface")), FName(TEXT("PanelFrame"))})
		{
			UWidget* Surface = GetWidgetFromName(SurfaceName);
			if (UCanvasPanelSlot* SurfaceSlot = Surface ? Cast<UCanvasPanelSlot>(Surface->Slot) : nullptr)
			{
				if (SurfaceSlot->GetAnchors() != Anchors || SurfaceSlot->GetAlignment() != Alignment || SurfaceSlot->GetOffsets() != SurfaceOffsets)
				{
					SurfaceSlot->SetAnchors(Anchors);
					SurfaceSlot->SetAlignment(Alignment);
					SurfaceSlot->SetOffsets(SurfaceOffsets);
				}
			}
		}
	}
}
