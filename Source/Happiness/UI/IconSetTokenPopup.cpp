#include "UI/IconSetTokenPopup.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "HappinessClassic/IconSets.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UI/ConfirmDialogWidget.h"
#include "UI/FireworksWidget.h"
#include "UI/IconSetsPanel.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "IconSetToken"

namespace
{
	// The confirm dialog's plaque colors
	const FLinearColor TokenInk(.17f, .085f, .035f);
	const FLinearColor TokenIvory(1.f, .95f, .8f);
	const FLinearColor TokenSage(.16f, .29f, .075f);
	const FLinearColor TokenGold(.55f, .36f, .08f);
	constexpr float TokenWindowWidth = 1300.f;
	constexpr float TokenCoinSize = 190.f;
	constexpr int32 TokenGemIndex = 0;

	// Over everything on screen, the end screen included; the icon sets screen it opens goes above it
	constexpr int32 TokenPopupZOrder = 200;
	constexpr int32 TokenSetsZOrder = 210;
}

UIconSetTokenPopup::UIconSetTokenPopup(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> Plaque(TEXT("/Game/General/Textures/T_ConfirmGardenPlaque.T_ConfirmGardenPlaque"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Confirm(TEXT("/Game/General/Textures/T_PauseQuitButton.T_PauseQuitButton"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Buttons(TEXT("/Game/General/Textures/T_LessonNotebookButtons.T_LessonNotebookButtons"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Gem(TEXT("/Game/General/Textures/T_MasterRewardGems.T_MasterRewardGems"));
	static ConstructorHelpers::FObjectFinder<UFont> Font(TEXT("/Game/Happiness/UI/Fonts/LessonsSerif_Font.LessonsSerif_Font"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Reward(TEXT("/Game/General/Audio/Cues/PuzzleComplete.PuzzleComplete"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Accept(TEXT("/Game/General/Audio/Cues/MenuAccept.MenuAccept"));
	PlaqueTexture = Plaque.Object;
	ConfirmTexture = Confirm.Object;
	ButtonTexture = Buttons.Object;
	GemTexture = Gem.Object;
	PlaqueFont = Font.Object;
	RewardSound = Reward.Object;
	AcceptSound = Accept.Object;
}

bool UIconSetTokenPopup::Offer(UUserWidget* EndScreen, int32 Size, int32 Difficulty, bool bMaster)
{
	UIconSetSubsystem* IconSets = EndScreen ? UIconSetSubsystem::Get(EndScreen) : nullptr;
	if (!IconSets || !IconSets->RollForToken(Size, Difficulty, bMaster))
	{
		return false;
	}
	UIconSetTokenPopup* TokenPopup = EndScreen->GetOwningPlayer()
		? CreateWidget<UIconSetTokenPopup>(EndScreen->GetOwningPlayer(), UIconSetTokenPopup::StaticClass())
		: CreateWidget<UIconSetTokenPopup>(EndScreen, UIconSetTokenPopup::StaticClass());
	if (!TokenPopup)
	{
		return false;
	}
	TokenPopup->AddToViewport(TokenPopupZOrder);
	return true;
}

TSharedRef<SWidget> UIconSetTokenPopup::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildLayout();
	}
	return Super::RebuildWidget();
}

void UIconSetTokenPopup::BuildLayout()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TokenCanvas"));
	WidgetTree->RootWidget = Root;

	// The popup itself (dim, blur and plaque), under its fireworks
	UCanvasPanel* PopupCanvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	UCanvasPanelSlot* PopupSlot = Root->AddChildToCanvas(PopupCanvas);
	PopupSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	PopupSlot->SetOffsets(FMargin(0.f));
	Popup = PopupCanvas;

	// The end screen behind blurs and dims, and takes no taps
	UBackgroundBlur* Blur = WidgetTree->ConstructWidget<UBackgroundBlur>();
	Blur->SetBlurStrength(4.f);
	UCanvasPanelSlot* BlurSlot = PopupCanvas->AddChildToCanvas(Blur);
	BlurSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	BlurSlot->SetOffsets(FMargin(0.f));
	UBorder* Dim = WidgetTree->ConstructWidget<UBorder>();
	Dim->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, 0.f));
	Dim->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, .32f));
	UCanvasPanelSlot* DimSlot = PopupCanvas->AddChildToCanvas(Dim);
	DimSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	DimSlot->SetOffsets(FMargin(0.f));

	UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>();
	Fit->SetStretch(EStretch::ScaleToFit);
	Fit->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UCanvasPanelSlot* FitSlot = PopupCanvas->AddChildToCanvas(Fit);
	FitSlot->SetAnchors(FAnchors(.12f, .08f, .88f, .92f));
	FitSlot->SetOffsets(FMargin(0.f));
	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(TokenWindowWidth);
	Size->SetMinDesiredHeight(860.f);
	Fit->AddChild(Size);
	Window = Size;
	Window->SetRenderTransformPivot(FVector2D(.5f));

	UOverlay* Layers = WidgetTree->ConstructWidget<UOverlay>();
	Size->AddChild(Layers);
	UImage* Surface = WidgetTree->ConstructWidget<UImage>();
	Surface->SetBrushFromTexture(PlaqueTexture);
	UOverlaySlot* SurfaceSlot = Layers->AddChildToOverlay(Surface);
	SurfaceSlot->SetHorizontalAlignment(HAlign_Fill);
	SurfaceSlot->SetVerticalAlignment(VAlign_Fill);

	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
	UOverlaySlot* ContentSlot = Layers->AddChildToOverlay(Content);
	ContentSlot->SetHorizontalAlignment(HAlign_Fill);
	ContentSlot->SetVerticalAlignment(VAlign_Center);
	ContentSlot->SetPadding(FMargin(110.f, 100.f, 110.f, 60.f));

	auto MakeText = [this](const FText& Text, int32 Points, const FLinearColor& Color, float WrapAt = 0.f)
	{
		UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>();
		Block->SetText(Text);
		Block->SetFont(FSlateFontInfo(PlaqueFont, Points));
		Block->SetColorAndOpacity(Color);
		Block->SetJustification(ETextJustify::Center);
		if (WrapAt > 0.f)
		{
			// A fixed width: auto wrap in a centered slot wraps to its own last width, which can stay too narrow
			Block->SetWrapTextAt(WrapAt);
		}
		return Block;
	};

	Content->AddChildToVerticalBox(MakeText(LOCTEXT("Title", "Rare Find!"), 58, TokenInk))->SetHorizontalAlignment(HAlign_Center);

	// The dialog's leaf divider
	USizeBox* DividerSize = WidgetTree->ConstructWidget<USizeBox>();
	DividerSize->SetWidthOverride(600.f);
	DividerSize->SetHeightOverride(55.f);
	UCanvasPanel* Divider = WidgetTree->ConstructWidget<UCanvasPanel>();
	DividerSize->AddChild(Divider);
	for (float X : { 0.f, 360.f })
	{
		UImage* Line = WidgetTree->ConstructWidget<UImage>();
		Line->SetBrush(FSlateRoundedBoxBrush(FLinearColor(.44f, .28f, .10f, .45f), 0.f));
		UCanvasPanelSlot* LineSlot = Divider->AddChildToCanvas(Line);
		LineSlot->SetPosition(FVector2D(X, 27.f));
		LineSlot->SetSize(FVector2D(240.f, 1.f));
	}
	UConfirmDialogGlyph* Leaf = WidgetTree->ConstructWidget<UConfirmDialogGlyph>();
	Leaf->Symbol = 2;
	Leaf->Color = TokenSage;
	UCanvasPanelSlot* LeafSlot = Divider->AddChildToCanvas(Leaf);
	LeafSlot->SetPosition(FVector2D(270.f, 0.f));
	LeafSlot->SetSize(FVector2D(60.f, 55.f));
	Content->AddChildToVerticalBox(DividerSize)->SetHorizontalAlignment(HAlign_Center);

	// The token: a gold coin with a gem on it
	USizeBox* CoinSize = WidgetTree->ConstructWidget<USizeBox>();
	CoinSize->SetWidthOverride(TokenCoinSize);
	CoinSize->SetHeightOverride(TokenCoinSize);
	UOverlay* Coin = WidgetTree->ConstructWidget<UOverlay>();
	CoinSize->AddChild(Coin);
	UImage* Rim = WidgetTree->ConstructWidget<UImage>();
	Rim->SetBrush(FSlateRoundedBoxBrush(FLinearColor(.86f, .62f, .16f), TokenCoinSize * .5f, FLinearColor(.45f, .27f, .05f), 4.f));
	UOverlaySlot* RimSlot = Coin->AddChildToOverlay(Rim);
	RimSlot->SetHorizontalAlignment(HAlign_Fill);
	RimSlot->SetVerticalAlignment(VAlign_Fill);
	UImage* Face = WidgetTree->ConstructWidget<UImage>();
	Face->SetBrush(FSlateRoundedBoxBrush(FLinearColor(1.f, .84f, .38f), TokenCoinSize * .5f - 16.f, FLinearColor(.66f, .44f, .1f), 2.f));
	UOverlaySlot* FaceSlot = Coin->AddChildToOverlay(Face);
	FaceSlot->SetHorizontalAlignment(HAlign_Fill);
	FaceSlot->SetVerticalAlignment(VAlign_Fill);
	FaceSlot->SetPadding(FMargin(16.f));
	UImage* GemImage = WidgetTree->ConstructWidget<UImage>();
	// One of the sun badge's shaped rewards (a 4x3 atlas)
	FSlateBrush GemBrush;
	GemBrush.SetResourceObject(GemTexture);
	GemBrush.DrawAs = ESlateBrushDrawType::Image;
	const int32 GemColumn = TokenGemIndex % 4, GemRow = TokenGemIndex / 4;
	GemBrush.SetUVRegion(FBox2f(FVector2f((GemColumn + .02f) / 4.f, (GemRow + .02f) / 3.f),
		FVector2f((GemColumn + .98f) / 4.f, (GemRow + .98f) / 3.f)));
	GemImage->SetBrush(GemBrush);
	UOverlaySlot* GemSlot = Coin->AddChildToOverlay(GemImage);
	GemSlot->SetHorizontalAlignment(HAlign_Fill);
	GemSlot->SetVerticalAlignment(VAlign_Fill);
	GemSlot->SetPadding(FMargin(34.f));
	UVerticalBoxSlot* CoinSlot = Content->AddChildToVerticalBox(CoinSize);
	CoinSlot->SetHorizontalAlignment(HAlign_Center);
	CoinSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 18.f));

	Content->AddChildToVerticalBox(MakeText(LOCTEXT("Name", "Icon Set Token"), 42, TokenSage))->SetHorizontalAlignment(HAlign_Center);
	UVerticalBoxSlot* MessageSlot = Content->AddChildToVerticalBox(MakeText(
		LOCTEXT("Message", "You found a rare token! Redeem it on the Icon Sets screen to unlock any icon set for free."), 29, TokenInk, 1000.f));
	MessageSlot->SetHorizontalAlignment(HAlign_Center);
	MessageSlot->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
	CountText = MakeText(FText::GetEmpty(), 24, TokenGold);
	UVerticalBoxSlot* CountSlot = Content->AddChildToVerticalBox(CountText);
	CountSlot->SetHorizontalAlignment(HAlign_Center);
	CountSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));

	// Redeem Later (the dialog's Cancel style), Redeem Now (its Confirm style)
	UHorizontalBox* Actions = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto Action = [&](const FText& Caption, bool bPrimary) -> UButton*
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>();
		FSlateBrush ButtonFace;
		ButtonFace.DrawAs = ESlateBrushDrawType::Image;
		ButtonFace.SetResourceObject(bPrimary ? ConfirmTexture : ButtonTexture);
		ButtonFace.SetUVRegion(bPrimary ? FBox2f(FVector2f(.024f, .19f), FVector2f(.976f, .782f))
			: FBox2f(FVector2f(.03f, .06f), FVector2f(.98f, .485f)));
		FButtonStyle Style;
		Style.Normal = Style.Hovered = Style.Pressed = Style.Disabled = ButtonFace;
		Style.Hovered.TintColor = FLinearColor(1.08f, 1.08f, 1.04f);
		Style.Pressed.TintColor = FLinearColor(.83f, .88f, .78f);
		Style.NormalPadding = Style.PressedPadding = FMargin(35.f, 8.f);
		Button->SetStyle(Style);
		Button->SetCursor(EMouseCursor::Hand);
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		USizeBox* GlyphSize = WidgetTree->ConstructWidget<USizeBox>();
		GlyphSize->SetWidthOverride(64.f);
		GlyphSize->SetHeightOverride(64.f);
		UConfirmDialogGlyph* Glyph = WidgetTree->ConstructWidget<UConfirmDialogGlyph>();
		Glyph->Symbol = bPrimary ? 1 : 0;
		Glyph->Color = bPrimary ? TokenIvory : TokenInk;
		Glyph->SetVisibility(ESlateVisibility::HitTestInvisible);
		GlyphSize->AddChild(Glyph);
		UHorizontalBoxSlot* GlyphSlot = Row->AddChildToHorizontalBox(GlyphSize);
		GlyphSlot->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));
		GlyphSlot->SetVerticalAlignment(VAlign_Center);
		Row->AddChildToHorizontalBox(MakeText(Caption, 36, Glyph->Color))->SetVerticalAlignment(VAlign_Center);
		UButtonSlot* RowSlot = CastChecked<UButtonSlot>(Button->AddChild(Row));
		RowSlot->SetHorizontalAlignment(HAlign_Center);
		RowSlot->SetVerticalAlignment(VAlign_Center);
		USizeBox* ButtonSize = WidgetTree->ConstructWidget<USizeBox>();
		ButtonSize->SetWidthOverride(470.f);
		ButtonSize->SetHeightOverride(130.f);
		ButtonSize->AddChild(Button);
		Actions->AddChildToHorizontalBox(ButtonSize)->SetPadding(FMargin(bPrimary ? 40.f : 0.f, 0.f, 0.f, 0.f));
		return Button;
	};
	UButton* Later = Action(LOCTEXT("RedeemLater", "Redeem Later"), false);
	UButton* Now = Action(LOCTEXT("RedeemNow", "Redeem Now"), true);
	Later->OnClicked.AddUniqueDynamic(this, &UIconSetTokenPopup::HandleRedeemLaterClicked);
	Now->OnClicked.AddUniqueDynamic(this, &UIconSetTokenPopup::HandleRedeemNowClicked);
	UVerticalBoxSlot* ActionsSlot = Content->AddChildToVerticalBox(Actions);
	ActionsSlot->SetHorizontalAlignment(HAlign_Center);
	ActionsSlot->SetPadding(FMargin(0.f, 30.f, 0.f, 0.f));

	// Only the buttons take taps: the rest just blocks the screen behind
	for (UWidget* Widget : { static_cast<UWidget*>(Surface), static_cast<UWidget*>(Content), static_cast<UWidget*>(Coin) })
	{
		Widget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	// Fireworks over the whole screen, above the popup; the popup takes the taps
	Fireworks = WidgetTree->ConstructWidget<UFireworksWidget>(UFireworksWidget::StaticClass(), TEXT("TokenFireworks"));
	UCanvasPanelSlot* FireworksSlot = Root->AddChildToCanvas(Fireworks);
	FireworksSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	FireworksSlot->SetOffsets(FMargin(0.f));
	Fireworks->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UIconSetTokenPopup::NativeConstruct()
{
	Super::NativeConstruct();
	const UIconSetSubsystem* IconSets = UIconSetSubsystem::Get(this);
	const int32 Tokens = IconSets ? IconSets->GetTokens() : 1;
	if (CountText)
	{
		CountText->SetText(Tokens > 1 ? FText::Format(LOCTEXT("Count", "You have {0} tokens"), Tokens) : FText::GetEmpty());
		CountText->SetVisibility(Tokens > 1 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	SetVisibility(ESlateVisibility::Visible);
	OpenTime = GetGameInstance() ? 0.f : FadeInTime;	// a render (no game) shows it opened
	bFireworksStarted = false;
	FirstBurstAt = -1.f;
	SetRenderOpacity(GetGameInstance() ? 0.f : 1.f);
	if (Window)
	{
		Window->SetRenderScale(FVector2D(GetGameInstance() ? .9f : 1.f));
	}
}

bool UIconSetTokenPopup::StartFireworks()
{
	if (!Fireworks || !Window)
	{
		return false;
	}
	const FGeometry& Area = Fireworks->GetCachedGeometry();
	const FGeometry& Target = Window->GetCachedGeometry();
	if (Area.GetLocalSize().X <= 0.f || Target.GetLocalSize().X <= 0.f || Area.Scale <= 0.f)
	{
		return false;
	}
	// Over the popup's window, in the fireworks' space; sizes go with the window's
	const FVector2D Center = Area.AbsoluteToLocal(Target.GetAbsolutePositionAtCoordinates(FVector2D(.5f)));
	const FVector2D WindowSize = Target.GetAbsoluteSize() / Area.Scale;
	const float Unit = 1.6f * WindowSize.X / TokenWindowWidth;
	// Offsets in window sizes, from its center
	const struct { float X, Y, Delay; } Plan[] =
	{
		{ 0.f, -.3f, .2f }, { -.36f, -.14f, .55f }, { .36f, -.2f, .85f }, { -.2f, .16f, 1.2f },
		{ .25f, .1f, 1.5f }, { 0.f, -.04f, 1.8f }, { -.42f, .3f, 2.1f }, { .42f, .28f, 2.35f },
	};
	TArray<UFireworksWidget::FBurst> Bursts;
	for (const auto& Step : Plan)
	{
		UFireworksWidget::FBurst& Burst = Bursts.AddDefaulted_GetRef();
		Burst.Position = Center + FVector2D(Step.X * WindowSize.X, Step.Y * WindowSize.Y);
		Burst.Delay = Step.Delay;
		// Each rocket climbs from just below the window
		Burst.RocketRise = Center.Y + WindowSize.Y * .5f + 40.f * Unit - Burst.Position.Y;
	}
	Fireworks->Play(Bursts, Unit);
	return true;
}

void UIconSetTokenPopup::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	OpenTime += InDeltaTime;

	// Fade in, growing into place, just past its size and back
	const float T = FMath::Clamp(OpenTime / FMath::Max(FadeInTime, .01f), 0.f, 1.f);
	SetRenderOpacity(T);
	if (Window)
	{
		const float Ease = 1.f + 2.7f * FMath::Pow(T - 1.f, 3.f) + 1.7f * FMath::Pow(T - 1.f, 2.f);
		Window->SetRenderScale(FVector2D(FMath::Lerp(.9f, 1.f, Ease)));
	}

	// Once the popup has opened (and been laid out)
	if (!bFireworksStarted && OpenTime >= FireworksDelay && StartFireworks())
	{
		bFireworksStarted = true;
		FirstBurstAt = OpenTime + Fireworks->GetFirstBurstTime();
	}
	if (Fireworks)
	{
		Fireworks->Advance(InDeltaTime);
	}
	if (FirstBurstAt >= 0.f && OpenTime >= FirstBurstAt)
	{
		FirstBurstAt = -1.f;
		if (RewardSound)
		{
			UGameplayStatics::PlaySound2D(this, RewardSound, 1.f, 1.f, 0.f, nullptr, nullptr, true);
		}
	}
}

void UIconSetTokenPopup::Close()
{
	if (Fireworks)
	{
		Fireworks->Stop();
	}
	RemoveFromParent();
}

void UIconSetTokenPopup::HandleRedeemLaterClicked()
{
	// The token is the player's already (saved when it was won): back to the end screen
	if (AcceptSound)
	{
		UGameplayStatics::PlaySound2D(this, AcceptSound, 1.f, 1.f, 0.f, nullptr, nullptr, true);
	}
	Close();
}

void UIconSetTokenPopup::HandleRedeemNowClicked()
{
	if (AcceptSound)
	{
		UGameplayStatics::PlaySound2D(this, AcceptSound, 1.f, 1.f, 0.f, nullptr, nullptr, true);
	}
	// The icon sets screen over the end screen (no interstitial); this popup waits, hidden, until it closes
	SetsPanel = GetOwningPlayer() ? CreateWidget<UIconSetsPanel>(GetOwningPlayer(), UIconSetsPanel::StaticClass()) : nullptr;
	if (!SetsPanel)
	{
		Close();
		return;
	}
	if (Fireworks)
	{
		Fireworks->Stop();
	}
	SetVisibility(ESlateVisibility::Collapsed);
	SetsPanel->OnClosed.AddUObject(this, &UIconSetTokenPopup::HandleSetsClosed);
	SetsPanel->AddToViewport(TokenSetsZOrder);
	SetsPanel->ShowForRedeem();
}

void UIconSetTokenPopup::HandleSetsClosed()
{
	if (SetsPanel)
	{
		SetsPanel->RemoveFromParent();
		SetsPanel = nullptr;
	}
	Close();
}

#undef LOCTEXT_NAMESPACE
