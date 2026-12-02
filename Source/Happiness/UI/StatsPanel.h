#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "StatsPanel.generated.h"

class UFont;
class UTexture2D;
class UVerticalBox;
class UScrollBox;

/** Circular sample of Player Info's painted close disc, without copying its texture. */
UCLASS()
class HAPPINESS_API UStatsCloseArt : public UWidget
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UTexture2D> Texture;
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
};

/** Scrollable text statistics. Add future rows in Refresh; layout grows automatically. */
UCLASS()
class HAPPINESS_API UStatsPanel : public UUserWidget
{
	GENERATED_BODY()
public:
	UStatsPanel(const FObjectInitializer& Initializer);
	void Show();
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
private:
	void BuildLayout();
	void Refresh();
	void AddStat(const FText& Label, const FText& Value, bool bGroupStart = false);
	UFUNCTION() void HandleClose();
	UPROPERTY() TObjectPtr<UFont> StatsFont;
	UPROPERTY() TObjectPtr<UTexture2D> PanelTexture;
	UPROPERTY() TObjectPtr<UTexture2D> CloseTexture;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> Rows;
	UPROPERTY(Transient) TObjectPtr<UScrollBox> Scroll;
};
