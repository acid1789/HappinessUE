#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "IconSetTokenPopup.generated.h"

class UButton;
class UFireworksWidget;
class UFont;
class UIconSetsPanel;
class USoundBase;
class UTextBlock;
class UTexture2D;
class UWidget;

/**
 * A rare reward for finishing a puzzle: an icon set token (UIconSetSubsystem::RollForToken). Shown over the end screen
 * once its score has been tallied (the end screens call Offer), with fireworks over it. Redeem Later closes it, back to
 * the end screen (the token is already the player's, saved when it was won). Redeem Now opens the icon sets screen
 * over the end screen (no interstitial), on the first set the token can unlock; closing that goes back to the end screen.
 * Built in code, in the confirm dialog's garden plaque style.
 */
UCLASS()
class HAPPINESS_API UIconSetTokenPopup : public UUserWidget
{
	GENERATED_BODY()

public:
	UIconSetTokenPopup(const FObjectInitializer& ObjectInitializer);

	/**
	 * A solved puzzle of this size and difficulty (bMaster: a Master Mode stage) has had its score tallied on EndScreen:
	 * roll for a token, and if one is won show this popup over everything. True if it was.
	 */
	static bool Offer(UUserWidget* EndScreen, int32 Size, int32 Difficulty, bool bMaster = false);

	/** Seconds the popup takes to fade in */
	UPROPERTY(EditAnywhere, Category = "Icon Set Token")
	float FadeInTime = 0.35f;

	/** Seconds after it opens before the fireworks start */
	UPROPERTY(EditAnywhere, Category = "Icon Set Token")
	float FireworksDelay = 0.3f;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void BuildLayout();
	bool StartFireworks();
	void Close();

	UFUNCTION()
	void HandleRedeemNowClicked();

	UFUNCTION()
	void HandleRedeemLaterClicked();

	void HandleSetsClosed();

	UPROPERTY() TObjectPtr<UTexture2D> PlaqueTexture;
	UPROPERTY() TObjectPtr<UTexture2D> ConfirmTexture;
	UPROPERTY() TObjectPtr<UTexture2D> ButtonTexture;
	UPROPERTY() TObjectPtr<UTexture2D> GemTexture;
	UPROPERTY() TObjectPtr<UFont> PlaqueFont;
	UPROPERTY() TObjectPtr<USoundBase> RewardSound;
	UPROPERTY() TObjectPtr<USoundBase> AcceptSound;

	UPROPERTY(Transient) TObjectPtr<UWidget> Window;
	UPROPERTY(Transient) TObjectPtr<UWidget> Popup;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CountText;
	UPROPERTY(Transient) TObjectPtr<UFireworksWidget> Fireworks;
	UPROPERTY(Transient) TObjectPtr<UIconSetsPanel> SetsPanel;

	float OpenTime = 0.f;
	bool bFireworksStarted = false;
	float FirstBurstAt = -1.f;
};
