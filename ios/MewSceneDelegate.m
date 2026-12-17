#import <UIKit/UIKit.h>

extern void mew_boot_log(const char *fmt, ...);

@interface MewSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property (strong, nonatomic) UIWindow *window;
@end

@implementation MewSceneDelegate

- (void)attachSDLWindowIfPresent:(UIWindowScene *)ws
{
    if (!ws) return;
    id appDel = [UIApplication sharedApplication].delegate;
    UIWindow *sdlWin = nil;
    if ([appDel respondsToSelector:@selector(window)]) {
        sdlWin = [appDel performSelector:@selector(window)];
    }
    if (sdlWin) {
        mew_boot_log("[scene] binding SDL UIWindow=%p to UIWindowScene=%p", (__bridge void *)sdlWin, (__bridge void *)ws);
        if (sdlWin.windowScene != ws) sdlWin.windowScene = ws;
        sdlWin.frame = ws.coordinateSpace.bounds;
        sdlWin.hidden = NO;
        [sdlWin makeKeyAndVisible];
        self.window = sdlWin;
    }
}

- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)connectionOptions
{
    (void)session; (void)connectionOptions;
    mew_boot_log("[scene] willConnectToSession");
    if ([scene isKindOfClass:[UIWindowScene class]]) {
        [self attachSDLWindowIfPresent:(UIWindowScene *)scene];
    }
}

- (void)sceneDidBecomeActive:(UIScene *)scene
{
    mew_boot_log("[scene] sceneDidBecomeActive");
    if ([scene isKindOfClass:[UIWindowScene class]]) {
        [self attachSDLWindowIfPresent:(UIWindowScene *)scene];
    }
}

- (void)sceneWillResignActive:(UIScene *)scene { (void)scene; mew_boot_log("[scene] sceneWillResignActive"); }
- (void)sceneDidEnterBackground:(UIScene *)scene { (void)scene; mew_boot_log("[scene] sceneDidEnterBackground"); }

@end
