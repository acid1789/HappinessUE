#include "SaveFileDialog.h"
#include "HappinessClassic/SaveTransfer.h"
#include "Async/Async.h"

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

// UIKit holds a weak document delegate; keep it until selection or cancellation finishes.
@interface HappinessSaveDocumentDelegate : NSObject<UIDocumentPickerDelegate>
{
@public
    HappinessSaveFiles::FResult Callback;
    BOOL Exporting;
}
- (void)finish:(BOOL)success data:(NSData*)data error:(NSString*)error;
@end

static HappinessSaveDocumentDelegate* HappinessDocumentDelegate = nil;

@implementation HappinessSaveDocumentDelegate
- (void)finish:(BOOL)success data:(NSData*)data error:(NSString*)error
{
    FString Error(error ? UTF8_TO_TCHAR([error UTF8String]) : TEXT(""));
    TArray<uint8> Bytes;
    if (data && data.length <= 8 * 1024 * 1024) Bytes.Append((const uint8*)data.bytes, (int32)data.length);
    const bool bExport = Exporting;
    auto Completion = MoveTemp(Callback);
    AsyncTask(ENamedThreads::GameThread, [Completion = MoveTemp(Completion), success, bExport,
        Bytes = MoveTemp(Bytes), Error = MoveTemp(Error)]() mutable
    {
        FString Json;
        bool Success = success;
        if (Success && !bExport) Success = FSaveTransfer::DecodeFile(Bytes, Json, Error);
        if (Completion) Completion(Success, MoveTemp(Json), MoveTemp(Error));
    });
    [HappinessDocumentDelegate autorelease]; HappinessDocumentDelegate = nil;
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller
{
    [self finish:NO data:nil error:nil];
}
- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls
{
    NSURL* URL = urls.firstObject;
    BOOL Access = [URL startAccessingSecurityScopedResource];
    __block NSData* Imported = nil;
    NSFileCoordinator* Coordinator = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    [Coordinator coordinateReadingItemAtURL:URL options:0 error:nil byAccessor:^(NSURL* LocalURL) {
        NSNumber* Size = nil;
        [LocalURL getResourceValue:&Size forKey:NSURLFileSizeKey error:nil];
        if (Size && Size.unsignedLongLongValue <= 8 * 1024 * 1024)
            Imported = [[NSData dataWithContentsOfURL:LocalURL] retain];
    }];
    [Coordinator release];
    if (Access) [URL stopAccessingSecurityScopedResource];
    [self finish:Imported != nil data:Imported error:Imported ? nil : @"The backup could not be read (maximum size 8 MB)."];
    [Imported release];
}
@end

static UIViewController* HappinessSavePresentingController()
{
    UIViewController* Controller = nil;
    for (UIScene* Scene in UIApplication.sharedApplication.connectedScenes)
        if ([Scene isKindOfClass:[UIWindowScene class]] && Scene.activationState == UISceneActivationStateForegroundActive)
            for (UIWindow* Window in ((UIWindowScene*)Scene).windows)
                if (Window.isKeyWindow) Controller = Window.rootViewController;
    while (Controller.presentedViewController) Controller = Controller.presentedViewController;
    return Controller;
}

void HappinessOpenIOSSaveDocument(bool bExport, const TArray<uint8>& Bytes, HappinessSaveFiles::FResult Result)
{
    auto Completion = MakeShared<HappinessSaveFiles::FResult, ESPMode::ThreadSafe>(MoveTemp(Result));
    auto ExportBytes = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>(Bytes);
    dispatch_async(dispatch_get_main_queue(), ^{
        if (HappinessDocumentDelegate)
        {
            AsyncTask(ENamedThreads::GameThread, [Completion]() { (*Completion)(false, {}, TEXT("Another file dialog is already open.")); });
            return;
        }
        HappinessDocumentDelegate = [[HappinessSaveDocumentDelegate alloc] init];
        HappinessDocumentDelegate->Callback = MoveTemp(*Completion);
        HappinessDocumentDelegate->Exporting = bExport;
        UIViewController* Controller = HappinessSavePresentingController();
        if (!Controller)
        {
            [HappinessDocumentDelegate finish:NO data:nil error:@"The file dialog could not be opened."]; return;
        }
        if (bExport)
        {
            NSString* Directory = [NSTemporaryDirectory() stringByAppendingPathComponent:
                [@"HappinessSave-" stringByAppendingString:NSUUID.UUID.UUIDString]];
            [[NSFileManager defaultManager] createDirectoryAtPath:Directory withIntermediateDirectories:YES attributes:nil error:nil];
            NSString* Path = [Directory stringByAppendingPathComponent:@"Happiness-save.happiness"];
            NSData* Data = [NSData dataWithBytes:ExportBytes->GetData() length:ExportBytes->Num()];
            if (![Data writeToFile:Path atomically:YES])
            {
                [HappinessDocumentDelegate finish:NO data:nil error:@"Could not create the export file."]; return;
            }
            UIActivityViewController* Share = [[UIActivityViewController alloc]
                initWithActivityItems:@[[NSURL fileURLWithPath:Path]] applicationActivities:nil];
            HappinessSaveDocumentDelegate* Owner = HappinessDocumentDelegate;
            Share.completionWithItemsHandler = ^(UIActivityType Type, BOOL Completed, NSArray* Items, NSError* Error) {
                [Owner finish:Completed data:nil error:Error ? Error.localizedDescription : nil];
            };
            // iPad requires a popover anchor, even when there is no native UIButton behind the UMG button.
            if (Share.popoverPresentationController)
            {
                Share.popoverPresentationController.sourceView = Controller.view;
                CGRect Bounds = Controller.view.bounds;
                Share.popoverPresentationController.sourceRect = CGRectMake(CGRectGetMidX(Bounds), CGRectGetMidY(Bounds), 1, 1);
                Share.popoverPresentationController.permittedArrowDirections = 0;
            }
            [Controller presentViewController:Share animated:YES completion:nil];
            [Share release];
            // Keep the temporary file: the receiving extension may still be reading after its UI closes.
        }
        else
        {
            // Data includes our binary backups and files from third-party providers with a generic MIME type.
            UIDocumentPickerViewController* Picker = [[UIDocumentPickerViewController alloc]
                initForOpeningContentTypes:@[UTTypeData] asCopy:YES];
            Picker.delegate = HappinessDocumentDelegate;
            Picker.allowsMultipleSelection = NO;
            [Controller presentViewController:Picker animated:YES completion:nil];
            [Picker release];
        }
    });
}
