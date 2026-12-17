// iOS's folder picker for the game's folder (ios_picked_folder.h).
//
// UIDocumentPickerViewController in folder mode gives a security-scoped URL:
// while Engstrom "accesses" it, the folder and everything in it can be read
// by path, with the ordinary file calls core::storage makes. The grant is
// kept as bookmark data in Engstrom's private folder (Library/Application
// Support/Engstrom/, not the Documents folder the Files app shows), and
// opened again at the next start. Access is held for the program's life.
//
// iCloud Drive: files not downloaded yet are placeholders (".<name>.icloud");
// they are asked for (downloaded in the background) when the folder is
// opened, and the game's check names what is still missing meanwhile.

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "ios_picked_folder.h"

#include <SDL3/SDL.h>

namespace {

int state = 0;                       // as ios_picked::pickState
NSURL* opened = nil;                 // the folder being accessed now
id pickerDelegate = nil;             // kept while the picker is up

// The bookmark's file, in Engstrom's private folder.
NSString* bookmarkPath() {
    char* pref = SDL_GetPrefPath("", "Engstrom");
    if (!pref) return nil;
    NSString* path = [[NSString stringWithUTF8String:pref] stringByAppendingPathComponent:@"picked-folder.bookmark"];
    SDL_free(pref);
    return path;
}

// Starts reading `url` (the one before let go).
bool beginReading(NSURL* url) {
    if (opened) [opened stopAccessingSecurityScopedResource];
    opened = nil;
    if (![url startAccessingSecurityScopedResource]) return false;
    opened = url;
    return true;
}

// Asks iCloud Drive for the placeholders' files, all the folder down.
void downloadPlaceholders(NSURL* folder) {
    NSFileManager* files = [NSFileManager defaultManager];
    NSDirectoryEnumerator* all = [files enumeratorAtURL:folder includingPropertiesForKeys:nil options:0 errorHandler:nil];
    int asked = 0;
    for (NSURL* item in all) {
        NSString* name = item.lastPathComponent;
        if (![name hasPrefix:@"."] || ![name hasSuffix:@".icloud"]) continue;
        NSString* real = [[name substringFromIndex:1] stringByDeletingPathExtension];
        NSURL* realUrl = [item.URLByDeletingLastPathComponent URLByAppendingPathComponent:real];
        if ([files startDownloadingUbiquitousItemAtURL:realUrl error:nil]) ++asked;
    }
    if (asked > 0) SDL_Log("picked folder: %d files asked of iCloud Drive (not downloaded yet)", asked);
}

bool keep(NSURL* url) {
    NSError* error = nil;
    NSData* bookmark = [url bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil relativeToURL:nil error:&error];
    NSString* path = bookmarkPath();
    if (!bookmark || !path || ![bookmark writeToFile:path atomically:YES]) {
        SDL_Log("picked folder: not kept (%s)", error ? error.localizedDescription.UTF8String : "no folder");
        return false;
    }
    return true;
}

// The window the picker goes over: SDL's (the game's), else the key window;
// over whatever that one shows already.
UIViewController* topController() {
    int count = 0;
    if (SDL_Window** windows = SDL_GetWindows(&count)) {
        UIWindow* window = count > 0 ? (__bridge UIWindow*)SDL_GetPointerProperty(
                                           SDL_GetWindowProperties(windows[0]), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr)
                                     : nil;
        SDL_free(windows);
        UIViewController* top = window.rootViewController;
        while (top.presentedViewController) top = top.presentedViewController;
        if (top) return top;
    }
    for (UIScene* scene in [UIApplication sharedApplication].connectedScenes) {
        if (![scene isKindOfClass:[UIWindowScene class]]) continue;
        for (UIWindow* window in ((UIWindowScene*)scene).windows) {
            if (!window.isKeyWindow) continue;
            UIViewController* top = window.rootViewController;
            while (top.presentedViewController) top = top.presentedViewController;
            return top;
        }
    }
    return nil;
}

} // namespace

@interface EngstromFolderPickerDelegate : NSObject <UIDocumentPickerDelegate>
@end

@implementation EngstromFolderPickerDelegate
- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    NSURL* url = urls.firstObject;
    if (url && beginReading(url) && keep(url)) {
        SDL_Log("picked folder: %s", url.path.UTF8String);
        downloadPlaceholders(url);
        state = 1;
    } else {
        state = 2;
    }
    pickerDelegate = nil;
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
    state = 2;
    pickerDelegate = nil;
}
@end

namespace platform::ios_picked {

std::string folder(bool& readable) {
    readable = true;
    @autoreleasepool {
        if (opened) return opened.path.UTF8String;
        NSString* path = bookmarkPath();
        NSData* bookmark = path ? [NSData dataWithContentsOfFile:path] : nil;
        if (!bookmark) return {};
        BOOL stale = NO;
        NSError* error = nil;
        NSURL* url = [NSURL URLByResolvingBookmarkData:bookmark options:0 relativeToURL:nil bookmarkDataIsStale:&stale
                                                 error:&error];
        if (!url || !beginReading(url)) {
            SDL_Log("picked folder: no longer readable (%s)", error ? error.localizedDescription.UTF8String : "no access");
            readable = false;
            return "(the folder chosen before)";
        }
        if (stale) keep(url);  // (moved or renamed: kept again as it is now)
        downloadPlaceholders(url);
        return url.path.UTF8String;
    }
}

void pick() {
    @autoreleasepool {
        UIViewController* top = topController();
        if (!top) {
            state = 2;
            return;
        }
        UIDocumentPickerViewController* picker =
            [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeFolder ]];
        picker.allowsMultipleSelection = NO;
        // On the whole screen, as a sheet would leave the game's view half
        // shown (it is not drawn while the picker is up).
        picker.modalPresentationStyle = UIModalPresentationFullScreen;
        pickerDelegate = [EngstromFolderPickerDelegate new];
        picker.delegate = pickerDelegate;
        state = 0;
        SDL_Log("picked folder: the picker over %s", NSStringFromClass([top class]).UTF8String);
        [top presentViewController:picker animated:YES completion:nil];
    }
}

int pickState() {
    return state;
}

void runFor(float seconds) {
    // The run loop may return early (a source stopped it, or it had none):
    // the rest of the time is waited out so the caller keeps its pace.
    const CFAbsoluteTime until = CFAbsoluteTimeGetCurrent() + seconds;
    for (CFTimeInterval left = seconds; left > 0; left = until - CFAbsoluteTimeGetCurrent()) {
        CFRunLoopRunResult result;
        @autoreleasepool {
            result = CFRunLoopRunInMode(kCFRunLoopDefaultMode, left, false);
        }
        if (result == kCFRunLoopRunFinished) {
            SDL_DelayNS(Uint64(left * 1e9));
            break;
        }
    }
}

} // namespace platform::ios_picked
