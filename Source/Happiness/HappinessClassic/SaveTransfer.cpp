#include "SaveTransfer.h"

#include "HappinessSaveGame.h"
#include "CampaignTree.h"
#include "Ads/AdsSubsystem.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/StrongObjectPtr.h"

THIRD_PARTY_INCLUDES_START
#include "zlib.h"
THIRD_PARTY_INCLUDES_END

namespace
{
	const TCHAR* TransferSlots[] = {TEXT("HappinessSave"), TEXT("HappinessPuzzle_Daily"),
		TEXT("HappinessPuzzle_FreePlay"), TEXT("HappinessPuzzle_Lessons"), TEXT("HappinessPuzzle_Campaign")};
	constexpr int32 TransferMaxCharacters = 8 * 1024 * 1024;
	using FTransferSaves = TArray<TStrongObjectPtr<UHappinessSaveGame>>;

	bool TransferCheckJson(const TSharedPtr<FJsonValue>& Value, int32 Depth = 0)
	{
		if (!Value || Depth > 40) return false;
		if (Value->Type == EJson::Number)
			return FMath::IsFinite(Value->AsNumber()) && FMath::Abs(Value->AsNumber()) <= MAX_int32;
		if (Value->Type == EJson::Object)
		{
			for (const auto& Field : Value->AsObject()->Values)
			{
				// Backups reference cooked assets; they must never instantiate arbitrary UObject classes.
				if (Field.Key == TEXT("_ClassName") || !TransferCheckJson(Field.Value, Depth + 1)) return false;
			}
		}
		if (Value->Type == EJson::Array)
		{
			if (Value->AsArray().Num() > 65536) return false;
			for (const auto& Child : Value->AsArray())
				if (!TransferCheckJson(Child, Depth + 1)) return false;
		}
		return true;
	}

	bool TransferCheckSave(const UHappinessSaveGame& Save)
	{
		if (Save.DataVersion != UHappinessSaveGame::CurrentDataVersion ||
			Save.Campaign.Mode > ECampaignMode::Campaign || Save.FreePlay.PlaySeconds < 0 || Save.Daily.PlaySeconds < 0 ||
			Save.IconSetChoices.Tokens < 0 || Save.Daily.Streak < 0 || Save.Daily.BestStreak < 0 || Save.Daily.SaverDays < 0 ||
			Save.Statistics.Version < 0 || Save.Statistics.Version > 1 || Save.Statistics.PuzzlesCompleted < 0 ||
			Save.Statistics.TokensCollected < 0 || Save.Statistics.InterstitialsViewed < 0 ||
			!FMath::IsFinite(Save.Statistics.BannerSeconds) || Save.Statistics.BannerSeconds < 0)
			return false;
		for (const TCHAR* Name : {TEXT("Level"), TEXT("Experience")})
			if (const FIntProperty* Property = FindFProperty<FIntProperty>(Save.GetClass(), Name))
				if (Property->GetPropertyValue_InContainer(&Save) < 0) return false;
		for (bool bCampaign : {false, true})
		{
			const auto& Lessons = bCampaign ? Save.Campaign.CampaignLessons : Save.Campaign.Lessons;
			for (const auto& Entry : Lessons)
			{
				if (UCampaignTree::GetLessonColumn(Entry.Key) < 0 || Entry.Value.Points < 0 ||
					Entry.Value.Points > (bCampaign ? 15 : 36) || Entry.Value.MasterPoints < 0 ||
					Entry.Value.MasterPoints > 8 || Entry.Value.PlaySeconds < 0 || Entry.Value.NextSeed.Num() > 32)
					return false;
				for (int32 Seed : Entry.Value.NextSeed) if (Seed < 0) return false;
			}
		}
		const FArrayProperty* Rows = FindFProperty<FArrayProperty>(Save.GetClass(), TEXT("Rows"));
		if (Rows)
		{
			const TArray<FPuzzleRow>& Board = *Rows->ContainerPtrToValuePtr<TArray<FPuzzleRow>>(&Save);
			const FBoolProperty* Active = FindFProperty<FBoolProperty>(Save.GetClass(), TEXT("ActivePuzzle"));
			if (Active && Active->GetPropertyValue_InContainer(&Save) && Board.IsEmpty()) return false;
			if (!Board.IsEmpty() && (Board.Num() < 3 || Board.Num() > 8)) return false;
			for (const FPuzzleRow& Row : Board)
			{
				if (Row.m_Cells.Num() != Board.Num()) return false;
				for (const FPuzzleCell& Cell : Row.m_Cells)
					if (Cell.m_bValues.Num() != Board.Num() || Cell.m_iFinalIcon < -1 || Cell.m_iFinalIcon >= Board.Num()) return false;
			}
		}
		return true;
	}

	bool TransferParse(const FString& Json, FTransferSaves& Saves, FString& Error)
	{
		TSharedPtr<FJsonObject> Root;
		if (Json.Len() > TransferMaxCharacters || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root)
		{
			Error = TEXT("This is not a valid Happiness JSON backup (maximum size 8 MB)."); return false;
		}
		FString Format;
		int32 Version = 0;
		const TSharedPtr<FJsonObject>* Slots = nullptr;
		if (!Root->TryGetStringField(TEXT("format"), Format) || Format != TEXT("HappinessSave") ||
			!Root->TryGetNumberField(TEXT("version"), Version) || Version != 1 || !Root->TryGetObjectField(TEXT("saves"), Slots) ||
			!TransferCheckJson(MakeShared<FJsonValueObject>(Root)))
		{
			Error = TEXT("This backup has an unsupported format or invalid data."); return false;
		}
		UClass* SaveClass = LoadClass<UHappinessSaveGame>(nullptr, TEXT("/Game/General/Blueprints/SG_Happiness.SG_Happiness_C"));
		if (!SaveClass) { Error = TEXT("The game's save class could not be loaded."); return false; }
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(TransferSlots); ++Index)
		{
			const TSharedPtr<FJsonValue>* Value = (*Slots)->Values.Find(TransferSlots[Index]);
			if (!Value || ((*Value)->IsNull() && Index == 0))
			{
				Error = TEXT("The backup is missing a required save entry."); return false;
			}
			if ((*Value)->IsNull()) { Saves.Emplace(); continue; }
			if ((*Value)->Type != EJson::Object) { Error = TEXT("Invalid save entry."); return false; }
			TSharedPtr<FJsonObject> Object = (*Value)->AsObject();
			TStrongObjectPtr<UHappinessSaveGame> Save(NewObject<UHappinessSaveGame>(GetTransientPackage(), SaveClass));
			for (TFieldIterator<FProperty> It(SaveClass); It; ++It)
			{
				FProperty* Property = *It;
				if (Property->HasAnyPropertyFlags(CPF_Transient | CPF_Deprecated)) continue;
				const TSharedPtr<FJsonValue> Field = Object->TryGetField(Property->GetName());
				// Statistics was added after the first portable backup format; missing history defaults safely.
				if (!Field && Property->GetFName() == GET_MEMBER_NAME_CHECKED(UHappinessSaveGame, Statistics)) continue;
				if (!Field || !FJsonObjectConverter::JsonValueToUProperty(Field, Property,
					Property->ContainerPtrToValuePtr<void>(Save.Get()), 0, CPF_Transient | CPF_Deprecated))
				{
					Error = FString::Printf(TEXT("Missing or invalid save field: %s."), *Property->GetName()); return false;
				}
			}
			if (!TransferCheckSave(*Save)) { Error = TEXT("The backup contains invalid progress or puzzle data."); return false; }
			if (Index > 0 && Save->PuzzleSlot.Slot != static_cast<EPuzzleSlot>(Index))
			{
				Error = TEXT("A saved puzzle belongs to the wrong mode."); return false;
			}
			Saves.Add(MoveTemp(Save));
		}
		return true;
	}

	bool TransferEncode(const FTransferSaves& Saves, FString& Json, FString& Error)
	{
		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("format"), TEXT("HappinessSave"));
		Root->SetNumberField(TEXT("version"), 1);
		Root->SetStringField(TEXT("createdUtc"), FDateTime::UtcNow().ToIso8601());
		TSharedRef<FJsonObject> Slots = MakeShared<FJsonObject>();
		for (int32 Index = 0; Index < Saves.Num(); ++Index)
		{
			UHappinessSaveGame* Save = Saves[Index].Get();
			if (!Save) { Slots->SetField(TransferSlots[Index], MakeShared<FJsonValueNull>()); continue; }
			TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
			for (TFieldIterator<FProperty> It(Save->GetClass()); It; ++It)
			{
				if (It->HasAnyPropertyFlags(CPF_Transient | CPF_Deprecated)) continue;
				TSharedPtr<FJsonValue> Value = FJsonObjectConverter::UPropertyToJsonValue(*It,
					It->ContainerPtrToValuePtr<void>(Save), 0, CPF_Transient | CPF_Deprecated, nullptr, nullptr,
					EJsonObjectConversionFlags::SkipStandardizeCase | EJsonObjectConversionFlags::WriteTextAsComplexString);
				if (!Value) { Error = TEXT("A save field could not be exported."); return false; }
				Object->SetField(It->GetName(), Value);
			}
			Slots->SetObjectField(TransferSlots[Index], Object);
		}
		Root->SetObjectField(TEXT("saves"), Slots);
		Json.Reset();
		return FJsonSerializer::Serialize(Root, TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Json));
	}
}

bool FSaveTransfer::ExportJson(FString& Json, FString& Error)
{
	UHappinessSaveGame::SaveCurrentSettings();
	TGuardValue<bool> Guard(UHappinessSaveGame::bTransferIO, true);
	FTransferSaves Saves;
	for (const TCHAR* Slot : TransferSlots)
	{
		UHappinessSaveGame* Save = Cast<UHappinessSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
		if (!Save && FString(Slot) == TransferSlots[0])
		{
			Error = TEXT("There is no saved game to export yet. Play a puzzle first."); return false;
		}
		Saves.Emplace(Save);
	}
	return TransferEncode(Saves, Json, Error);
}

bool FSaveTransfer::ValidateJson(const FString& Json, FString& Error)
{
	FTransferSaves Saves;
	return TransferParse(Json, Saves, Error);
}

bool FSaveTransfer::EncodeFile(const FString& Json, TArray<uint8>& Bytes, FString& Error)
{
	FTCHARToUTF8 Utf8(*Json, Json.Len());
	Bytes.Reset();
	if (Utf8.Length() == 0 || Utf8.Length() > TransferMaxCharacters)
	{
		Error = TEXT("The save exceeds the 8 MB export limit."); return false;
	}
	z_stream Stream = {};
	if (deflateInit2(&Stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
	{
		Error = TEXT("Could not initialize save compression."); return false;
	}
	Bytes.SetNumUninitialized(deflateBound(&Stream, Utf8.Length()));
	Stream.next_in = reinterpret_cast<Bytef*>(const_cast<ANSICHAR*>(Utf8.Get()));
	Stream.avail_in = Utf8.Length();
	Stream.next_out = Bytes.GetData();
	Stream.avail_out = Bytes.Num();
	const int32 Status = deflate(&Stream, Z_FINISH);
	const int32 Size = Stream.total_out;
	deflateEnd(&Stream);
	if (Status != Z_STREAM_END || Size > TransferMaxCharacters)
	{
		Bytes.Reset(); Error = TEXT("Could not compress the save within the 8 MB limit."); return false;
	}
	Bytes.SetNum(Size);
	return true;
}

bool FSaveTransfer::DecodeFile(const TArray<uint8>& Bytes, FString& Json, FString& Error)
{
	Json.Reset();
	if (Bytes.IsEmpty() || Bytes.Num() > TransferMaxCharacters)
	{
		Error = TEXT("The backup is empty or exceeds the 8 MB limit."); return false;
	}
	z_stream Stream = {};
	if (inflateInit2(&Stream, -MAX_WBITS) != Z_OK)
	{
		Error = TEXT("Could not initialize save decompression."); return false;
	}
	Stream.next_in = const_cast<Bytef*>(Bytes.GetData());
	Stream.avail_in = Bytes.Num();
	TArray<uint8> Expanded;
	int32 Status = Z_OK;
	do
	{
		const int32 Start = Expanded.Num();
		const int32 Chunk = FMath::Min(32768, TransferMaxCharacters - Start);
		if (Chunk == 0) break;
		Expanded.AddUninitialized(Chunk);
		Stream.next_out = Expanded.GetData() + Start;
		Stream.avail_out = Chunk;
		Status = inflate(&Stream, Z_NO_FLUSH);
		Expanded.SetNum(Start + Chunk - Stream.avail_out, EAllowShrinking::No);
	} while (Status == Z_OK);
	const bool bValid = Status == Z_STREAM_END && Stream.avail_in == 0 && !Expanded.IsEmpty();
	inflateEnd(&Stream);
	if (!bValid)
	{
		Error = TEXT("This is not a valid Happiness backup, or its expanded size exceeds 8 MB."); return false;
	}
	FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Expanded.GetData()), Expanded.Num());
	Json = FString(Text.Length(), Text.Get());
	return true;
}

bool FSaveTransfer::ImportJson(const FString& Json, FString& Error)
{
	FTransferSaves Saves;
	if (!TransferParse(Json, Saves, Error)) return false;
	Saves[0]->Statistics.Upgrade(Saves[0]->FreePlay, Saves[0]->IconSetChoices);
	// Ads removal and purchased saver inventory come from this installation/store, never an editable backup.
	if (const UAdsSubsystem* Ads = UAdsSubsystem::GetInstance()) Saves[0]->bAdsDisabled = Ads->GetAdsDisabledSaveData();
	if (const UDailySubsystem* Daily = UDailySubsystem::GetInstance())
	{
		Saves[0]->Daily.SaverDays = Daily->GetSaveData().SaverDays;
		Saves[0]->Daily.SaverTransactions = Daily->GetSaveData().SaverTransactions;
	}
	TArray<TArray<uint8>> OldBytes, NewBytes;
	OldBytes.SetNum(UE_ARRAY_COUNT(TransferSlots));
	NewBytes.SetNum(UE_ARRAY_COUNT(TransferSlots));
	TGuardValue<bool> Guard(UHappinessSaveGame::bTransferIO, true);
	const FString BackupDir = FPaths::ProjectSavedDir() / TEXT("SaveBackups") /
		(FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S-")) + FGuid::NewGuid().ToString(EGuidFormats::Digits));
	if (!IFileManager::Get().MakeDirectory(*BackupDir, true)) { Error = TEXT("Could not create the safety backup."); return false; }
	for (int32 Index = 0; Index < Saves.Num(); ++Index)
	{
		if (UGameplayStatics::DoesSaveGameExist(TransferSlots[Index], 0))
		{
			if (!UGameplayStatics::LoadDataFromSlot(OldBytes[Index], TransferSlots[Index], 0) ||
				!FFileHelper::SaveArrayToFile(OldBytes[Index], *(BackupDir / (FString(TransferSlots[Index]) + TEXT(".sav")))))
			{
				Error = TEXT("Could not back up the current save. Nothing was imported."); return false;
			}
		}
		if (Saves[Index] && !UGameplayStatics::SaveGameToMemory(Saves[Index].Get(), NewBytes[Index]))
		{
			Error = TEXT("Could not prepare the restored save. Nothing was imported."); return false;
		}
	}
	for (int32 Index = 0; Index < Saves.Num(); ++Index)
	{
		const bool bWritten = Saves[Index] ? UGameplayStatics::SaveDataToSlot(NewBytes[Index], TransferSlots[Index], 0)
			: (!UGameplayStatics::DoesSaveGameExist(TransferSlots[Index], 0) || UGameplayStatics::DeleteGameInSlot(TransferSlots[Index], 0));
		if (!bWritten)
		{
			bool bRestored = true;
			for (int32 Undo = 0; Undo <= Index; ++Undo)
			{
				if (!OldBytes[Undo].IsEmpty()) bRestored &= UGameplayStatics::SaveDataToSlot(OldBytes[Undo], TransferSlots[Undo], 0);
				else if (UGameplayStatics::DoesSaveGameExist(TransferSlots[Undo], 0)) bRestored &= UGameplayStatics::DeleteGameInSlot(TransferSlots[Undo], 0);
			}
			Error = bRestored ? TEXT("Import failed. Your original save was restored.")
				: FString::Printf(TEXT("Import failed. Your original files are backed up in %s."), *BackupDir);
			return false;
		}
	}
	const UHappinessSaveGame& Main = *Saves[0];
	if (UPlayerStatsSubsystem* Stats = UPlayerStatsSubsystem::GetInstance()) Stats->Restore(Main);
	if (UCampaignSubsystem* Campaign = UCampaignSubsystem::GetInstance())
	{
		Campaign->Data = Main.Campaign;
		Campaign->LastResult = FLessonPuzzleResult();
		Campaign->UncelebratedLesson.Reset();
		Campaign->bLessonsCompletionPending = Campaign->bCampaignCompletionPending = false;
		Campaign->bTutorialPending = Campaign->bPlayingTutorial = false;
		Campaign->TutorialLesson.Reset();
	}
	if (UFreePlaySubsystem* Free = UFreePlaySubsystem::GetInstance())
	{
		Free->Data = Main.FreePlay; Free->LastScoredPuzzle.Reset(); Free->LastScore = FFreePlayScore();
	}
	if (UDailySubsystem* Daily = UDailySubsystem::GetInstance()) Daily->Data = Main.Daily;
	if (UIconSetSubsystem* Icons = UIconSetSubsystem::GetInstance())
	{
		Icons->Data = Main.IconSetChoices;
		Icons->BorrowedSets.Reset();
		Icons->Refresh();
	}
	if (UPuzzleSlotSubsystem* Slots = UPuzzleSlotSubsystem::GetInstance()) Slots->PlayingSlot = Slots->ResumeSlot = EPuzzleSlot::None;
	UHappinessSaveGame::LastLoaded.Reset();
	return true;
}

#if WITH_EDITOR
bool FSaveTransfer::TestJson(FString& Report)
{
	int32 Failures = 0;
	auto Check = [&](bool Passed, const TCHAR* Name)
	{
		Report += FString::Printf(TEXT("%s: %s\n"), Passed ? TEXT("PASS") : TEXT("FAIL"), Name);
		if (!Passed) ++Failures;
	};
	TGuardValue<bool> Guard(UHappinessSaveGame::bTransferIO, true);
	UClass* SaveClass = LoadClass<UHappinessSaveGame>(nullptr, TEXT("/Game/General/Blueprints/SG_Happiness.SG_Happiness_C"));
	if (!SaveClass) { Report = TEXT("FAIL: save class unavailable\n"); return false; }
	FTransferSaves Saves;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TransferSlots); ++Index)
	{
		Saves.Emplace(NewObject<UHappinessSaveGame>(GetTransientPackage(), SaveClass));
		UHappinessSaveGame& Save = *Saves.Last();
		Save.DataVersion = UHappinessSaveGame::CurrentDataVersion;
		Save.PuzzleSlot.Slot = static_cast<EPuzzleSlot>(Index);
		Save.Campaign.Lessons.FindOrAdd(ECampaignLesson::VerticalTwo).Points = 21;
		Save.Campaign.Lessons.FindOrAdd(ECampaignLesson::VerticalTwo).PlaySeconds = 1234.5f;
		Save.Campaign.CampaignLessons.FindOrAdd(ECampaignLesson::VerticalTwo).MasterPoints = 3;
		Save.FreePlay.PlaySeconds = 9876.25;
		Save.Statistics.Version = 1;
		Save.Statistics.PuzzlesCompleted = 42;
		Save.Statistics.TokensCollected = 12;
		Save.Statistics.InterstitialsViewed = 28;
		Save.Statistics.BannerSeconds = 5432.25;
		Save.Daily.PlaySeconds = 4567.5;
		Save.IconSetChoices.DisabledSets.Add(TEXT("Flowers"));
		if (FIntProperty* Level = FindFProperty<FIntProperty>(SaveClass, TEXT("Level"))) Level->SetPropertyValue_InContainer(&Save, 17);
		if (FArrayProperty* Rows = FindFProperty<FArrayProperty>(SaveClass, TEXT("Rows")))
		{
			TArray<FPuzzleRow>& Board = *Rows->ContainerPtrToValuePtr<TArray<FPuzzleRow>>(&Save);
			Board.Init(FPuzzleRow(3), 3);
			Board[0].m_Cells[1].m_iFinalIcon = 2;
			Board[2].m_Cells[0].m_bValues[1] = false;
		}
	}
	FString Json, Error;
	Check(TransferEncode(Saves, Json, Error), TEXT("encode all five saves as JSON"));
	TArray<uint8> Packed;
	FString Expanded;
	Check(EncodeFile(Json, Packed, Error) && DecodeFile(Packed, Expanded, Error) && Expanded == Json,
		TEXT("compressed backup preserves JSON exactly"));
	Check(Packed.Num() < Json.Len(), TEXT("backup is compressed binary rather than plain JSON"));
	const TArray<uint8> KnownRawDeflate = {0xab, 0xae, 0x05, 0x00};
	Check(DecodeFile(KnownRawDeflate, Expanded, Error) && Expanded == TEXT("{}"), TEXT("decode standard headerless DEFLATE"));
	TArray<uint8> EncodedEmptyObject;
	Check(EncodeFile(TEXT("{}"), EncodedEmptyObject, Error) && EncodedEmptyObject == KnownRawDeflate,
		TEXT("export uses raw DEFLATE without ZIP or zlib headers"));
	const FString Unicode = TEXT("{\"name\":\"Caf\u00e9 \u2600\"}");
	Check(EncodeFile(Unicode, Packed, Error) && DecodeFile(Packed, Expanded, Error) && Expanded == Unicode,
		TEXT("compressed UTF-8 preserves non-ASCII characters"));
	Packed.Pop();
	Check(!DecodeFile(Packed, Expanded, Error), TEXT("reject truncated compressed backup"));
	EncodeFile(Json, Packed, Error);
	Packed.Add(0);
	Check(!DecodeFile(Packed, Expanded, Error), TEXT("reject trailing compressed data"));
	Check(!DecodeFile({}, Expanded, Error), TEXT("reject empty backup"));
	Check(!DecodeFile({1, 2, 3, 4, 5}, Expanded, Error), TEXT("reject invalid compressed backup"));
	// A small hostile file must not expand beyond the import limit.
	TArray<uint8> BombText, BombFile;
	BombText.Init('x', TransferMaxCharacters + 1);
	z_stream Bomb = {};
	if (deflateInit2(&Bomb, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK)
	{
		BombFile.SetNumUninitialized(deflateBound(&Bomb, BombText.Num()));
		Bomb.next_in = BombText.GetData(); Bomb.avail_in = BombText.Num();
		Bomb.next_out = BombFile.GetData(); Bomb.avail_out = BombFile.Num();
		const int32 BombStatus = deflate(&Bomb, Z_FINISH);
		BombFile.SetNum(Bomb.total_out);
		deflateEnd(&Bomb);
		Check(BombStatus == Z_STREAM_END && !DecodeFile(BombFile, Expanded, Error), TEXT("reject decompression beyond 8 MB"));
	}
	else Check(false, TEXT("construct decompression-limit regression"));
	FTransferSaves Restored;
	Check(TransferParse(Json, Restored, Error), TEXT("parse exported JSON"));
	if (Restored.Num() == Saves.Num())
	{
		bool bIdentical = true;
		for (int32 Index = 0; Index < Saves.Num(); ++Index)
			for (TFieldIterator<FProperty> It(SaveClass); It; ++It)
				if (!It->HasAnyPropertyFlags(CPF_Transient | CPF_Deprecated) && !It->Identical_InContainer(Saves[Index].Get(), Restored[Index].Get()))
				{
					bIdentical = false;
					Report += FString::Printf(TEXT("DIFFERENT: slot %d %s\n"), Index, *It->GetName());
				}
		Check(bIdentical, TEXT("every saved property survives round trip, including mode time and puzzle cells"));
	}
	TSharedPtr<FJsonObject> Legacy;
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Legacy);
	for (const TCHAR* Slot : TransferSlots)
	{
		TSharedPtr<FJsonValue> Entry = Legacy->GetObjectField(TEXT("saves"))->TryGetField(Slot);
		if (Entry && Entry->Type == EJson::Object) Entry->AsObject()->RemoveField(TEXT("Statistics"));
	}
	FString LegacyJson;
	FJsonSerializer::Serialize(Legacy.ToSharedRef(), TJsonWriterFactory<>::Create(&LegacyJson));
	Check(ValidateJson(LegacyJson, Error), TEXT("backups made before statistics remain importable"));
	Check(!ValidateJson(TEXT("{broken json"), Error), TEXT("reject malformed JSON"));
	FString BadVersion = Json.Replace(TEXT("\"version\": 1"), TEXT("\"version\": 99"));
	Check(!ValidateJson(BadVersion, Error), TEXT("reject unsupported version"));
	Saves[0]->Campaign.Lessons.FindOrAdd(ECampaignLesson::VerticalTwo).Points = -1;
	TransferEncode(Saves, Json, Error);
	Check(!ValidateJson(Json, Error), TEXT("reject negative progress without touching saves"));
	Saves[0]->Campaign.Lessons.FindOrAdd(ECampaignLesson::VerticalTwo).Points = 21;
	Saves[1]->PuzzleSlot.Slot = EPuzzleSlot::Campaign;
	TransferEncode(Saves, Json, Error);
	Check(!ValidateJson(Json, Error), TEXT("reject a puzzle in the wrong mode slot"));
	Saves[1].Reset();
	Saves[2].Reset();
	Saves[3].Reset();
	Saves[4].Reset();
	TransferEncode(Saves, Json, Error);
	Check(ValidateJson(Json, Error), TEXT("allow empty puzzle slots"));
	FString Injected = Json.Replace(TEXT("\"format\":"), TEXT("\"_ClassName\":\"/Script/Engine.Actor\",\"format\":"));
	Check(!ValidateJson(Injected, Error), TEXT("reject object-class injection"));
	Report += FString::Printf(TEXT("Save transfer regression: %d failures\n"), Failures);
	return Failures == 0;
}
#endif
