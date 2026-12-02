#include "StatsPanel.h"
#include "UI/PlayerInfoPanel.h"
#include "HappinessClassic/CampaignProgress.h"
#include "HappinessClassic/DailyPuzzle.h"
#include "HappinessClassic/FreePlaySettings.h"
#include "HappinessClassic/PlayerStats.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "PlayerStats"

namespace
{
	const FLinearColor StatsInk(.17f, .085f, .035f);
	FText StatsTime(double Seconds)
	{
		const int64 Total = FMath::FloorToInt64(FMath::Max(Seconds, 0.0));
		return FText::FromString(FString::Printf(TEXT("%02lld:%02lld:%02lld"), Total / 3600, Total / 60 % 60, Total % 60));
	}
}

UStatsPanel::UStatsPanel(const FObjectInitializer& Initializer) : Super(Initializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> Panel(TEXT("/Game/General/Textures/T_OptionsGarden.T_OptionsGarden"));
	static ConstructorHelpers::FObjectFinder<UFont> Font(TEXT("/Game/Happiness/UI/Fonts/LessonsSerif_Font.LessonsSerif_Font"));
	PanelTexture = Panel.Object;
	StatsFont = Font.Object;
}

TSharedRef<SWidget> UStatsPanel::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget) BuildLayout();
	return Super::RebuildWidget();
}

void UStatsPanel::BuildLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	auto Place = [](UCanvasPanel* Canvas, UWidget* Widget, FVector2D Position, FVector2D Size, int32 Z = 1)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetPosition(Position); Slot->SetSize(Size); Slot->SetZOrder(Z);
		return Slot;
	};
	UBackgroundBlur* Blur = WidgetTree->ConstructWidget<UBackgroundBlur>();
	Blur->SetBlurStrength(7.f); Blur->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* BlurSlot = Place(Root, Blur, {}, {}, 0);
	BlurSlot->SetAnchors(FAnchors(0, 0, 1, 1)); BlurSlot->SetOffsets(FMargin(0));
	UImage* Dim = WidgetTree->ConstructWidget<UImage>();
	Dim->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0, 0, 0, .3f), 0));
	Dim->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* DimSlot = Place(Root, Dim, {}, {}, 1);
	DimSlot->SetAnchors(FAnchors(0, 0, 1, 1)); DimSlot->SetOffsets(FMargin(0));
	UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>();
	Fit->SetStretch(EStretch::ScaleToFit); Fit->SetStretchDirection(EStretchDirection::DownOnly);
	UCanvasPanelSlot* FitSlot = Place(Root, Fit, {}, {}, 2);
	FitSlot->SetAnchors(FAnchors(0, 0, 1, 1)); FitSlot->SetOffsets(FMargin(45));
	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(1400); Size->SetHeightOverride(800); Fit->AddChild(Size);
	UCanvasPanel* Panel = WidgetTree->ConstructWidget<UCanvasPanel>(); Size->AddChild(Panel);
	UImage* Art = WidgetTree->ConstructWidget<UImage>();
	Art->SetBrushFromTexture(PanelTexture); Art->SetVisibility(ESlateVisibility::HitTestInvisible);
	Place(Panel, Art, {0, 0}, {1400, 800}, 0);
	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>();
	Title->SetText(LOCTEXT("Title", "Statistics")); Title->SetFont(FSlateFontInfo(StatsFont, 48));
	Title->SetColorAndOpacity(StatsInk); Title->SetJustification(ETextJustify::Center);
	Title->SetVisibility(ESlateVisibility::HitTestInvisible);
	Place(Panel, Title, {450, 24}, {500, 78});
	UButton* Close = UPlayerInfoPanel::MakeCloseButton(*WidgetTree);
	Close->OnClicked.AddUniqueDynamic(this, &UStatsPanel::HandleClose);
	Place(Panel, Close, {1264, 43}, {64, 64}, 3);
	Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	Scroll->SetOrientation(Orient_Vertical); Scroll->SetAllowOverscroll(false);
	Scroll->SetScrollbarThickness({10, 10}); Scroll->SetAlwaysShowScrollbar(true);
	FScrollBarStyle Bar = Scroll->GetWidgetBarStyle();
	Bar.NormalThumbImage = FSlateRoundedBoxBrush(FLinearColor(.65f, .36f, .07f), 5.f);
	Bar.HoveredThumbImage = Bar.DraggedThumbImage = Bar.NormalThumbImage;
	Scroll->SetWidgetBarStyle(Bar);
	Place(Panel, Scroll, {90, 147}, {1220, 573}, 2);
	Rows = WidgetTree->ConstructWidget<UVerticalBox>(); Scroll->AddChild(Rows);
	Refresh();
}

void UStatsPanel::AddStat(const FText& Label, const FText& Value, bool bGroupStart)
{
	UBorder* Row = WidgetTree->ConstructWidget<UBorder>();
	Row->SetBrush(FSlateRoundedBoxBrush(FLinearColor(1.f, .97f, .87f, .65f), 10.f));
	Row->SetPadding(FMargin(24.f, 13.f));
	UVerticalBoxSlot* RowSlot = Rows->AddChildToVerticalBox(Row);
	RowSlot->SetPadding(FMargin(0, bGroupStart ? 22.f : 3.f, 12.f, 3.f));
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(); Row->AddChild(Line);
	auto Text = [&](const FText& Caption)
	{
		UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>();
		Block->SetText(Caption); Block->SetFont(FSlateFontInfo(StatsFont, 30));
		Block->SetColorAndOpacity(StatsInk); Block->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Block;
	};
	UHorizontalBoxSlot* LabelSlot = Line->AddChildToHorizontalBox(Text(Label));
	LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	UTextBlock* Number = Text(Value); Number->SetJustification(ETextJustify::Right);
	Line->AddChildToHorizontalBox(Number)->SetPadding(FMargin(30.f, 0, 0, 0));
}

void UStatsPanel::Refresh()
{
	if (!Rows) return;
	Rows->ClearChildren();
	const FPlayerCompletion Completion = UPlayerStatsSubsystem::GetCompletion(this);
	const UPlayerStatsSubsystem* Stats = UPlayerStatsSubsystem::Get(this);
	const FPlayerStatsData Data = Stats ? Stats->GetSaveData() : FPlayerStatsData();
	const UCampaignSubsystem* Campaign = UCampaignSubsystem::Get(this);
	const UDailySubsystem* Daily = UDailySubsystem::Get(this);
	const UFreePlaySubsystem* FreePlay = UFreePlaySubsystem::Get(this);
	FNumberFormattingOptions Format; Format.MinimumFractionalDigits = Format.MaximumFractionalDigits = 1;
	auto Percent = [&](float Fraction) { return FText::AsPercent(Fraction, &Format); };
	AddStat(LOCTEXT("Completion", "Completion Percentage"), Percent(Completion.Overall()));
	AddStat(LOCTEXT("Lessons", "Lessons Percentage"), Percent(Completion.Lessons));
	AddStat(LOCTEXT("Campaign", "Campaign Percentage"), Percent(Completion.Campaign));
	AddStat(LOCTEXT("Mastery", "Mastery Percentage"), Percent(Completion.Mastery));
	AddStat(LOCTEXT("IconSets", "Icon Set Percentage"), Percent(Completion.IconSets));
	AddStat(LOCTEXT("Puzzles", "Puzzles Completed"), FText::AsNumber(Data.PuzzlesCompleted), true);
#if PLATFORM_ANDROID || PLATFORM_IOS
	AddStat(LOCTEXT("Tokens", "Icon Set Tokens Collected"), FText::AsNumber(Data.TokensCollected));
#endif
	AddStat(LOCTEXT("Streak", "Longest Streak"), FText::AsNumber(Daily ? Daily->GetSaveData().BestStreak : 0));
#if PLATFORM_ANDROID || PLATFORM_IOS
	AddStat(LOCTEXT("Interstitials", "Interstitials Viewed"), FText::AsNumber(Data.InterstitialsViewed));
#endif
	const double DailyTime = Daily ? Daily->GetTotalPlaySeconds() : 0.0;
	const double FreeTime = FreePlay ? FreePlay->GetTotalPlaySeconds() : 0.0;
	const double LessonsTime = Campaign ? Campaign->GetTotalPlaySeconds(ECampaignMode::Lessons) : 0.0;
	const double CampaignTime = Campaign ? Campaign->GetTotalPlaySeconds(ECampaignMode::Campaign) : 0.0;
	AddStat(LOCTEXT("TotalTime", "Total Time Played"), StatsTime(DailyTime + FreeTime + LessonsTime + CampaignTime), true);
	AddStat(LOCTEXT("DailyTime", "Daily Time Played"), StatsTime(DailyTime));
	AddStat(LOCTEXT("FreeTime", "Free Play Time Played"), StatsTime(FreeTime));
	AddStat(LOCTEXT("LessonsTime", "Lesson Time Played"), StatsTime(LessonsTime));
	AddStat(LOCTEXT("CampaignTime", "Campaign Time Played"), StatsTime(CampaignTime));
#if PLATFORM_ANDROID || PLATFORM_IOS
	AddStat(LOCTEXT("BannerTime", "Ad Banner Time"), StatsTime(Data.BannerSeconds));
#endif
}

void UStatsPanel::Show()
{
	TakeWidget(); Refresh();
	if (Scroll) Scroll->ScrollToStart();
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UStatsPanel::HandleClose() { SetVisibility(ESlateVisibility::Collapsed); }

#undef LOCTEXT_NAMESPACE
