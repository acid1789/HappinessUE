#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateTypes.h"
#include "HappinessClassic/CampaignLesson.h"
#include "LessonPopupWidget.generated.h"

class UButton;
class UPanelWidget;
class UProgressBar;
class UTextBlock;
class UBorder;
class UImage;
class ULessonProgressTicks;
class ULessonPopupWidget;
class UCampaignSubsystem;
class UCanvasPanel;
class UAudioComponent;
class USoundBase;
class USizeBox;
class UTexture2D;
class UFont;
class ULessonClueDiagram;
class UPlayerLevelBadge;
class UNativeWidgetHost;
class UTextureRenderTarget2D;
class SMasterCollapseMesh;
class SMasterRevealSheet;
class UFireworksWidget;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLessonStageChosen, ECampaignLesson, Lesson, int32, Stage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLessonPopupClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLessonLearnMoreRequested, ECampaignLesson, Lesson);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLessonTutorialRequested, ECampaignLesson, Lesson);

/** Small line-art symbols used by the notebook's live action buttons. */
UCLASS()
class HAPPINESS_API ULessonPopupGlyph : public UWidget
{
	GENERATED_BODY()
public:
	int32 Symbol = 0;
	FLinearColor Color = FLinearColor::White;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
};

/** Routes one stage button's click to the popup (UButton::OnClicked has no parameters) */
UCLASS()
class ULessonStageClick : public UObject
{
	GENERATED_BODY()

public:
	int32 Stage = 0;
	TWeakObjectPtr<ULessonPopupWidget> Popup;

	UFUNCTION()
	void HandleClicked();
};

/**
 * Popup for one campaign lesson: its name and explanation, a progress bar toward the final, and one button
 * per stage (3x3 easy, 3x3 normal, 4x4 easy, 4x4 normal, final). Unlocked stages can always be replayed.
 * Play starts the stage that currently earns points (or the final once it is unlocked).
 *
 * Choosing a stage calls UCampaignSubsystem::RequestLessonPuzzle and fires OnStageChosen.
 */
UCLASS(Abstract)
class HAPPINESS_API ULessonPopupWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULessonPopupWidget(const FObjectInitializer& ObjectInitializer);

	/** Display the completed Master state for an art preview without changing campaign progress. */
	void PreviewMasterCompletion(ECampaignLesson InLesson);
	void PreviewMasterReturn() { HandleCloseClicked(); }
	void PreviewMasterTransition(ECampaignLesson InLesson);
	bool bPreviewMasterCompletion = false;
	bool bPreviewMasterTransition = false;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UTextBlock> DescriptionText;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UProgressBar> LessonProgress;

	/** e.g. "12 / 36 points - 3x3 Normal" */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ProgressText;

	/** Stage buttons are created in here, left to right */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidget))
	TObjectPtr<UPanelWidget> StageBox;

	/** Master Mode's stage buttons (Campaign), shown once the clue's final is completed */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> MasterBox;

	/** Tick marks over LessonProgress; switched to the Master Mode track once that's shown */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<ULessonProgressTicks> ProgressTicks;

	// Master Mode reveal erases the control rows with a pencil, turns it, then draws the Master rows.
	// Keep the old optional image bindings for existing Blueprints; the snapshot animation hides them.

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UBorder> Panel;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UImage> EraseCover;

	/** The eraser; a plain rectangle until it gets art */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UImage> Eraser;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup|Master Reveal")
	float RevealDrainTime = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup|Master Reveal")
	float RevealEraseTime = 3.f;

	/** Rubbing, played as the eraser clears the Campaign controls; sped up or slowed to last RevealEraseTime */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup|Master Reveal")
	TObjectPtr<USoundBase> EraseSound;

	/** Pencil scratching, played as the Master controls are drawn in (that also takes RevealEraseTime) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup|Master Reveal")
	TObjectPtr<USoundBase> DrawSound;

	/** Seconds the Master line shows before the Master buttons and bar come in */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup|Master Reveal")
	float RevealTextHold = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup|Master Reveal")
	float EraserWidth = 28.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup|Master Reveal")
	FLinearColor EraserColor = FLinearColor(0.85f, 0.45f, 0.5f, 1.f);

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> PlayButton;

	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;

	/** Optional label of CloseButton; reads "Return to Lessons" once the lesson is complete (Play is hidden then) */
	UPROPERTY(BlueprintReadOnly, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CloseLabel;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "Lesson Popup")
	TObjectPtr<UButton> LearnMoreButton;

	/** Future rules navigation receives the clue belonging to this notebook. */
	UPROPERTY(BlueprintAssignable, Category = "Lesson Popup")
	FOnLessonLearnMoreRequested OnLearnMoreRequested;

	/** The Tutorial button (Lessons only, where Campaign has the Normal / Master switch): the tree plays the lesson's tutorial */
	UPROPERTY(BlueprintAssignable, Category = "Lesson Popup")
	FOnLessonTutorialRequested OnTutorialRequested;

	/** The lesson has a tutorial (UCampaignSubsystem::HasLessonTutorial), so its popup shows the Tutorial button */
	static bool HasTutorial(ECampaignLesson InLesson);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup")
	FVector2D StageButtonSize = FVector2D(150.f, 60.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup")
	FButtonStyle StageButtonStyle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup")
	FSlateFontInfo StageFont;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup")
	FSlateColor StageTextColor = FSlateColor(FLinearColor(0.02f, 0.02f, 0.05f, 1.f));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup")
	FLinearColor LockedTint = FLinearColor(0.3f, 0.3f, 0.3f, 1.f);

	/** Unlocked stage that no longer earns points (replay) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup")
	FLinearColor PassedTint = FLinearColor(0.45f, 0.85f, 0.45f, 1.f);

	/** The stage that currently earns points */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lesson Popup")
	FLinearColor CurrentTint = FLinearColor(1.f, 0.85f, 0.3f, 1.f);

	/** Fired when the player picks a stage (Play or a stage button), after the subsystem request */
	UPROPERTY(BlueprintAssignable, Category = "Lesson Popup")
	FOnLessonStageChosen OnStageChosen;

	UPROPERTY(BlueprintAssignable, Category = "Lesson Popup")
	FOnLessonPopupClosed OnClosed;

	/** Fill the popup for Lesson and show it */
	UFUNCTION(BlueprintCallable, Category = "Lesson Popup")
	void ShowLesson(ECampaignLesson Lesson);

	/** Show the lesson again after playing one of its puzzles. Unlike ShowLesson (the player opening it), this
	 *  doesn't reveal a newly unlocked Master Mode. */
	UFUNCTION(BlueprintCallable, Category = "Lesson Popup")
	void ShowLessonAfterPuzzle(ECampaignLesson Lesson);

	/** Re-read progress for the shown lesson */
	UFUNCTION(BlueprintCallable, Category = "Lesson Popup")
	void Refresh();

	UFUNCTION(BlueprintCallable, Category = "Lesson Popup")
	void Close();

	UFUNCTION(BlueprintCallable, Category = "Lesson Popup")
	void ChooseStage(int32 Stage);

	UFUNCTION(BlueprintPure, Category = "Lesson Popup")
	ECampaignLesson GetLesson() const { return Lesson; }

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void ResetMasterCollapse();
	void TickMasterCollapse(float DeltaTime);
	/** While the completed Master popup's reward waits to go to the sun (Return to Campaign), fireworks over it, on and on */
	void TickMasterFireworks(float DeltaTime);
	bool QueueMasterFireworks();
	/** The menu's badge, holding this clue's Master reward back for the popup to send it (null if it isn't) */
	UPlayerLevelBadge* GetPendingRewardBadge() const;
	UPROPERTY(Transient) TObjectPtr<UFireworksWidget> MasterFireworks;
	mutable TWeakObjectPtr<UPlayerLevelBadge> RewardBadge;
	float CollapseElapsed = -1.f;
	TWeakObjectPtr<UPlayerLevelBadge> CollapseBadge;
	int32 CollapseColumn = INDEX_NONE;
	UPROPERTY(Transient) TObjectPtr<UNativeWidgetHost> CollapseHost;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> CollapseTexture;
	TSharedPtr<SMasterCollapseMesh> CollapseMesh;
	UFUNCTION()
	void HandlePlayClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleLearnMoreClicked();

	UFUNCTION()
	void HandleProgressChanged();

	/** The Normal / Master switch (left page, under the diagram, once the clue's Master Mode is shown): toggles which track the popup shows */
	UFUNCTION()
	void HandleViewSwitchClicked();
	/** The switch, made in BuildNotebookLayout; its label names the track it switches to: "Normal" on Master, "Master" on Normal (Refresh) */
	UPROPERTY(Transient) TObjectPtr<UButton> ViewSwitchButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ViewSwitchLabel;
	/** The Tutorial button, made in BuildNotebookLayout in the switch's place; shown in Lessons for a lesson that has one (HasTutorial) */
	UFUNCTION()
	void HandleTutorialClicked();
	UPROPERTY(Transient) TObjectPtr<UButton> TutorialButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TutorialLabel;
	/** The player switched a Master Mode clue back to its normal (Campaign) stages. Back to Master when a clue is
	 *  opened from the tree (ShowLesson); kept when the popup comes back after a puzzle (ShowLessonAfterPuzzle). */
	bool bNormalView = false;

	UCampaignSubsystem* GetCampaign() const;
	void BuildStageButtons();
	void BuildNotebookLayout();
	void UpdateNotebookLayout();
	void StyleStage(UButton* Button, int32 Stage, bool bUnlocked, bool bCurrent, bool bCompleted);
	FButtonStyle NotebookButtonStyle(bool bPrimary) const;
	void AddActionContent(UButton* Button, UTextBlock* Label, int32 Symbol, bool bPrimary);
	UButton* AddStageButton(UPanelWidget* Box, int32 Stage, const FText& Name, float Width, float Spacing);

	/** Master Mode is open and revealed for the shown clue, and the switch is on Master: the bar, text and Play button follow it */
	bool IsShowingMaster() const;

	FText GetMasterProgressText() const;

	enum class ERevealPhase : uint8
	{
		None,
		Draw,
		Drain,	// wait for layout before capturing the controls
		Erase,	// erase control rows from right to left
		Text,	// turn the pencil around before drawing
	};
	ERevealPhase RevealPhase = ERevealPhase::None;
	float RevealElapsed = 0.f;
	bool bRevealMasterControls = false;
	bool StartRevealSheet();
	UTextureRenderTarget2D* CaptureNotebook();
	void SetRevealControlsVisible(bool bVisible);
	UPROPERTY(Transient) TObjectPtr<UNativeWidgetHost> RevealHost;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> RevealOldTexture;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> RevealBaseTexture;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> RevealMasterTexture;
	TSharedPtr<SMasterRevealSheet> RevealSheet;

	void TickReveal(float DeltaTime);
	/** Play one of the reveal's sounds (EraseSound, DrawSound) over the next RevealEraseTime */
	void PlayRevealSound(USoundBase* Sound);
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> RevealAudio;
	/** 0: nothing erased, 1: the whole line covered */
	void SetEraseProgress(float Alpha);
	void HideEraser();

	ECampaignLesson Lesson = ECampaignLesson::VerticalTwo;

	UPROPERTY()
	TObjectPtr<UTexture2D> NotebookTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> NotebookButtonTexture;

	UPROPERTY()
	TObjectPtr<UTexture2D> NotebookLockTexture;

	UPROPERTY()
	TObjectPtr<UFont> NotebookFont;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> NotebookCanvas;

	UPROPERTY(Transient)
	TObjectPtr<USizeBox> NotebookSize;

	UPROPERTY(Transient)
	TObjectPtr<ULessonClueDiagram> NotebookDiagram;

	/** Time spent on the lesson so far, all stages (UCampaignSubsystem::GetLessonPlaySeconds), left of CloseButton */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PlayTimeText;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> StageLabels;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWidget>> StageChecks;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UImage>> StageLocks;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> StageButtons;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> MasterButtons;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULessonStageClick>> StageClicks;
};
