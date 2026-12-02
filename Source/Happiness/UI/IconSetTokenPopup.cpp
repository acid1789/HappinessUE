#include "UI/IconSetTokenPopup.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "HappinessClassic/IconSets.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UI/FireworksWidget.h"
#include "UI/IconSetsPanel.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "IconSetToken"

namespace
{
	// Option A: cream garden plaque, blue-and-gold token, and live serif text.
	const FLinearColor TokenInk(.17f, .085f, .035f);
	const FLinearColor TokenIvory(1.f, .95f, .8f);
	constexpr float TokenWindowWidth = 1400.f;
	constexpr float TokenWindowHeight = 747.f;

	// Over everything on screen, the end screen included; the icon sets screen it opens goes above it
	constexpr int32 TokenPopupZOrder = 200;
	constexpr int32 TokenSetsZOrder = 210;
}

UIconSetTokenPopup::UIconSetTokenPopup(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> Art(TEXT("/Game/General/Textures/T_IconSetTokenRewardA.T_IconSetTokenRewardA"));
	static ConstructorHelpers::FObjectFinder<UFont> Font(TEXT("/Game/Happiness/UI/Fonts/LessonsSerif_Font.LessonsSerif_Font"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Reward(TEXT("/Game/General/Audio/Cues/PuzzleComplete.PuzzleComplete"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Accept(TEXT("/Game/General/Audio/Cues/MenuAccept.MenuAccept"));
	RewardTexture = Art.Object;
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
	FitSlot->SetAnchors(FAnchors(.1f, .07f, .9f, .93f));
	FitSlot->SetOffsets(FMargin(0.f));
	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(TokenWindowWidth);
	Size->SetHeightOverride(TokenWindowHeight);
	Fit->AddChild(Size);
	Window = Size;
	Window->SetRenderTransformPivot(FVector2D(.5f));

	UCanvasPanel* Layout = WidgetTree->ConstructWidget<UCanvasPanel>();
	Layout->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Size->AddChild(Layout);
	auto Place = [Layout](UWidget* Widget, float X, float Y, float Width, float Height)
	{
		UCanvasPanelSlot* Slot = Layout->AddChildToCanvas(Widget);
		Slot->SetPosition(FVector2D(X, Y));
		Slot->SetSize(FVector2D(Width, Height));
	};

	// The frame, token, rays and button faces are one tight artwork; text and hit areas stay live.
	UImage* Surface = WidgetTree->ConstructWidget<UImage>();
	Surface->SetBrushFromTexture(RewardTexture);
	Surface->SetVisibility(ESlateVisibility::HitTestInvisible);
	Place(Surface, 0.f, 0.f, TokenWindowWidth, TokenWindowHeight);
	auto Text = [this, &Place](const FText& Caption, int32 Points, const FLinearColor& Color,
		float X, float Y, float Width, float Height)
	{
		UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>();
		Block->SetText(Caption);
		Block->SetFont(FSlateFontInfo(PlaqueFont, Points));
		Block->SetColorAndOpacity(Color);
		Block->SetJustification(ETextJustify::Center);
		Block->SetVisibility(ESlateVisibility::HitTestInvisible);
		UScaleBox* Line = WidgetTree->ConstructWidget<UScaleBox>();
		Line->SetStretch(EStretch::ScaleToFit);
		Line->SetStretchDirection(EStretchDirection::DownOnly);
		Line->SetVisibility(ESlateVisibility::HitTestInvisible);
		Line->AddChild(Block);
		Place(Line, X, Y, Width, Height);
		return Block;
	};

	Text(LOCTEXT("Title", "Icon Set Token"), 54, TokenInk, 380.f, 15.f, 640.f, 88.f);
	Text(FText::FromString(TEXT("+1")), 54, TokenInk, 820.f, 347.f, 180.f, 99.f);
	Text(LOCTEXT("Message", "Unlock an icon set of your choice."), 35, TokenInk, 130.f, 478.f, 1140.f, 53.f);
	Text(LOCTEXT("Instructions", "Redeem your token on the Icon Sets screen."), 26, TokenInk,
		170.f, 548.f, 1060.f, 44.f);
	CountText = Text(FText::GetEmpty(), 21, TokenInk, 1040.f, 400.f, 245.f, 45.f);

	// Transparent buttons sit inside the painted gold rims, with a subtle hover/press wash.
	auto Action = [this, &Place, &Text](const FText& Caption, bool bPrimary)
	{
		const float X = bPrimary ? 716.f : 152.f;
		UButton* Button = WidgetTree->ConstructWidget<UButton>();
		FButtonStyle Style;
		Style.Normal = Style.Disabled = FSlateRoundedBoxBrush(FLinearColor::Transparent, 28.f);
		Style.Hovered = FSlateRoundedBoxBrush(FLinearColor(1.f, 1.f, 1.f, .08f), 28.f);
		Style.Pressed = FSlateRoundedBoxBrush(FLinearColor(0.f, 0.f, 0.f, .10f), 28.f);
		Style.NormalPadding = Style.PressedPadding = FMargin(0.f);
		Button->SetStyle(Style);
		Button->SetCursor(EMouseCursor::Hand);
		Place(Button, X, 603.f, 530.f, 91.f);
		Text(Caption, 38, bPrimary ? TokenIvory : TokenInk, X + 18.f, 605.f, 494.f, 87.f);
		return Button;
	};
	UButton* Later = Action(LOCTEXT("RedeemLater", "Redeem Later"), false);
	UButton* Now = Action(LOCTEXT("RedeemNow", "Redeem Now"), true);
	Later->OnClicked.AddUniqueDynamic(this, &UIconSetTokenPopup::HandleRedeemLaterClicked);
	Now->OnClicked.AddUniqueDynamic(this, &UIconSetTokenPopup::HandleRedeemNowClicked);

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
