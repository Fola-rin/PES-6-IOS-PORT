#import <UIKit/UIKit.h>

@class PesPadTouchOverlayView;

// iOS touch → shared PesPadTouchModel → CPesPadInjection.
@interface PesPadIOSBridge : NSObject

+ (void)bootstrap; // enable pointer inject + match profile by default
+ (BOOL)isActive;
+ (void)cycleProfile;
+ (void)cycleActionContext;
+ (NSString*)hudText;

+ (PesPadTouchOverlayView*)attachOverlayToView:(UIView*)host;

@end

@interface PesPadTouchOverlayView : UIView

@property(nonatomic, strong) UILabel* hudLabel;
@property(nonatomic, strong) UIButton* profileButton;
@property(nonatomic, strong) UIButton* contextButton;

- (void)refreshHud;

@end
