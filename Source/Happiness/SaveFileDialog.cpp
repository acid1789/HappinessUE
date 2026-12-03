#include "SaveFileDialog.h"
#include "HappinessClassic/SaveTransfer.h"
#include "Misc/Base64.h"

#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <Windows.h>
#include <commdlg.h>
#include "Windows/HideWindowsPlatformTypes.h"
#elif PLATFORM_ANDROID
#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#include "Android/AndroidJavaEnv.h"
#elif PLATFORM_IOS
void HappinessOpenIOSSaveDocument(bool bExport, const TArray<uint8>& Bytes, HappinessSaveFiles::FResult Result);
#endif

#if PLATFORM_ANDROID
namespace
{
	HappinessSaveFiles::FResult SaveDocumentResult;
}

extern "C" JNIEXPORT void JNICALL Java_com_epicgames_unreal_GameActivity_nativeHappinessSaveDocument(
	JNIEnv* Env, jobject Activity, jboolean bSuccess, jstring Json, jstring Error)
{
	FString Text = FJavaHelper::FStringFromParam(Env, Json);
	FString Message = FJavaHelper::FStringFromParam(Env, Error);
	AsyncTask(ENamedThreads::GameThread, [bSuccess, Text = MoveTemp(Text), Message = MoveTemp(Message)]() mutable
	{
		auto Result = MoveTemp(SaveDocumentResult);
		bool Success = bSuccess;
		if (Success && !Text.IsEmpty())
		{
			TArray<uint8> Bytes;
			Success = FBase64::Decode(Text, Bytes) && FSaveTransfer::DecodeFile(Bytes, Text, Message);
			if (!Success && Message.IsEmpty()) Message = TEXT("The backup could not be decoded.");
		}
		if (Result) Result(Success, MoveTemp(Text), MoveTemp(Message));
	});
}
#endif

void HappinessSaveFiles::Open(bool bExport, const FString& Json, FResult Result)
{
	TArray<uint8> Bytes;
	FString CompressionError;
	if (bExport && !FSaveTransfer::EncodeFile(Json, Bytes, CompressionError))
	{
		Result(false, {}, MoveTemp(CompressionError)); return;
	}
#if PLATFORM_WINDOWS
	// The native modal file picker runs separately, keeping the game's UI responsive.
	Async(EAsyncExecution::Thread, [bExport, Bytes = MoveTemp(Bytes), Result = MoveTemp(Result)]() mutable
	{
		wchar_t File[MAX_PATH] = L"Happiness-save.happiness";
		OPENFILENAMEW Dialog = {};
		Dialog.lStructSize = sizeof(Dialog);
		Dialog.lpstrFilter = L"Happiness backup\0*.happiness\0\0";
		Dialog.lpstrFile = File;
		Dialog.nMaxFile = MAX_PATH;
		Dialog.lpstrDefExt = L"happiness";
		Dialog.lpstrTitle = bExport ? L"Export Happiness Save" : L"Import Happiness Save";
		Dialog.Flags = OFN_NOCHANGEDIR | OFN_EXPLORER | (bExport ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
		bool bSuccess = bExport ? GetSaveFileNameW(&Dialog) != 0 : GetOpenFileNameW(&Dialog) != 0;
		FString Text, Error;
		if (bSuccess)
		{
			if (bExport) bSuccess = FFileHelper::SaveArrayToFile(Bytes, File);
			else
			{
				TArray<uint8> Imported;
				bSuccess = IFileManager::Get().FileSize(File) <= 8 * 1024 * 1024 && FFileHelper::LoadFileToArray(Imported, File)
					&& FSaveTransfer::DecodeFile(Imported, Text, Error);
			}
			if (!bSuccess && Error.IsEmpty()) Error = TEXT("The backup could not be read or written (maximum size 8 MB).");
		}
		else if (CommDlgExtendedError()) Error = TEXT("The file dialog could not be opened.");
		AsyncTask(ENamedThreads::GameThread, [Result = MoveTemp(Result), bSuccess, Text = MoveTemp(Text), Error = MoveTemp(Error)]() mutable
		{
			Result(bSuccess, MoveTemp(Text), MoveTemp(Error));
		});
	});
#elif PLATFORM_ANDROID
	if (SaveDocumentResult) { Result(false, {}, TEXT("Another file dialog is already open.")); return; }
	JNIEnv* Env = FAndroidApplication::GetJavaEnv();
	if (!Env) { Result(false, {}, TEXT("The Android document picker is unavailable.")); return; }
	static jmethodID Method = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID,
		"AndroidThunkJava_Happiness_SaveDocument", "(ZLjava/lang/String;)V", true);
	if (!Method) { Result(false, {}, TEXT("The Android document picker is unavailable.")); return; }
	SaveDocumentResult = MoveTemp(Result);
	const FString Encoded = bExport ? FBase64::Encode(Bytes) : FString();
	jstring Text = Env->NewStringUTF(TCHAR_TO_UTF8(*Encoded));
	FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, bExport, Text);
	Env->DeleteLocalRef(Text);
#elif PLATFORM_IOS
	HappinessOpenIOSSaveDocument(bExport, Bytes, MoveTemp(Result));
#else
	Result(false, {}, TEXT("Save file dialogs are not available on this platform."));
#endif
}
