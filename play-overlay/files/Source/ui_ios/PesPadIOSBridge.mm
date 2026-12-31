#import "PesPadIOSBridge.h"
#include "input/PesPadInjection.h"
#include "input/PesPadTouchModel.h"
#include <chrono>
#include <cstdio>

namespace
{
	int64_t NowMs()
	{
		using namespace std::chrono;
		return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
	}

	int TouchIdFor(UITouch* touch)
	{
		return static_cast<int>(touch.hash & 0x7fffffff);
	}
}

@implementation PesPadIOSBridge

+ (void)bootstrap
{
	auto& inject = CPesPadInjection::GetInstance();
	// iOS path defaults to the Mac-proven pointer/touch inject layer.
	if(inject.GetMode() == CPesPadInjection::Mode::Off)
	{
		inject.SetMode(CPesPadInjection::Mode::Pointer);
	}
	PesPadTouchModel::Reset();
	PesPadTouchModel::SetProfile(PesPadTouchModel::Profile::Match);
	PesPadTouchModel::SetActionContext(PesPadTouchModel::ActionContext::Attack);
	NSLog(@"[PES] pad-inject:%s %s/%s (iOS touch overlay)", inject.ModeName(),
	      PesPadTouchModel::ProfileName(), PesPadTouchModel::ActionContextName());
}

+ (BOOL)isActive
{
	return CPesPadInjection::GetInstance().IsActive() ? YES : NO;
}

+ (void)cycleProfile
{
	PesPadTouchModel::CycleProfile();
}

+ (void)cycleActionContext
{
	PesPadTouchModel::CycleActionContext();
}

+ (NSString*)hudText
{
	char suffix[160];
	PesPadTouchModel::FormatHudSuffix(suffix, sizeof(suffix));
	return [NSString stringWithFormat:@"pad-inject:%s %s", CPesPadInjection::GetInstance().ModeName(), suffix];
}

+ (PesPadTouchOverlayView*)attachOverlayToView:(UIView*)host
{
	PesPadTouchOverlayView* overlay = [[PesPadTouchOverlayView alloc] initWithFrame:host.bounds];
	overlay.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	[host addSubview:overlay];
	[host bringSubviewToFront:overlay];
	[overlay refreshHud];
	return overlay;
}

@end

@interface PesPadTouchOverlayView ()
@property(nonatomic, strong) CADisplayLink* displayLink;
@property(nonatomic, strong) NSMutableDictionary<NSNumber*, NSValue*>* activeTouches;
@end

@implementation PesPadTouchOverlayView

- (instancetype)initWithFrame:(CGRect)frame
{
	self = [super initWithFrame:frame];
	if(self)
	{
		self.backgroundColor = [UIColor clearColor];
		self.multipleTouchEnabled = YES;
		self.userInteractionEnabled = YES;
		self.opaque = NO;
		self.activeTouches = [NSMutableDictionary dictionary];

		self.hudLabel = [[UILabel alloc] initWithFrame:CGRectMake(8, 8, frame.size.width - 16, 22)];
		self.hudLabel.autoresizingMask = UIViewAutoresizingFlexibleWidth;
		self.hudLabel.textColor = [UIColor colorWithWhite:0.95 alpha:0.9];
		self.hudLabel.font = [UIFont monospacedDigitSystemFontOfSize:11 weight:UIFontWeightMedium];
		self.hudLabel.backgroundColor = [UIColor colorWithWhite:0.0 alpha:0.35];
		self.hudLabel.layer.cornerRadius = 4;
		self.hudLabel.clipsToBounds = YES;
		self.hudLabel.textAlignment = NSTextAlignmentLeft;
		[self addSubview:self.hudLabel];

		self.profileButton = [UIButton buttonWithType:UIButtonTypeSystem];
		self.profileButton.frame = CGRectMake(8, frame.size.height - 44, 88, 32);
		self.profileButton.autoresizingMask = UIViewAutoresizingFlexibleTopMargin | UIViewAutoresizingFlexibleRightMargin;
		[self.profileButton setTitle:@"Match/BaL" forState:UIControlStateNormal];
		self.profileButton.backgroundColor = [UIColor colorWithWhite:0.1 alpha:0.55];
		self.profileButton.tintColor = [UIColor whiteColor];
		self.profileButton.layer.cornerRadius = 6;
		[self.profileButton addTarget:self action:@selector(onProfileTap) forControlEvents:UIControlEventTouchUpInside];
		[self addSubview:self.profileButton];

		self.contextButton = [UIButton buttonWithType:UIButtonTypeSystem];
		self.contextButton.frame = CGRectMake(104, frame.size.height - 44, 88, 32);
		self.contextButton.autoresizingMask = UIViewAutoresizingFlexibleTopMargin | UIViewAutoresizingFlexibleRightMargin;
		[self.contextButton setTitle:@"Atk/Def" forState:UIControlStateNormal];
		self.contextButton.backgroundColor = [UIColor colorWithWhite:0.1 alpha:0.55];
		self.contextButton.tintColor = [UIColor whiteColor];
		self.contextButton.layer.cornerRadius = 6;
		[self.contextButton addTarget:self action:@selector(onContextTap) forControlEvents:UIControlEventTouchUpInside];
		[self addSubview:self.contextButton];

		self.displayLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(onDisplayTick)];
		[self.displayLink addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
	}
	return self;
}

- (void)dealloc
{
	[self.displayLink invalidate];
	self.displayLink = nil;
}

- (void)layoutSubviews
{
	[super layoutSubviews];
	CGRect bounds = self.bounds;
	self.hudLabel.frame = CGRectMake(8, 8, bounds.size.width - 16, 22);
	self.profileButton.frame = CGRectMake(8, bounds.size.height - 44, 88, 32);
	self.contextButton.frame = CGRectMake(104, bounds.size.height - 44, 88, 32);
}

- (UIView*)hitTest:(CGPoint)point withEvent:(UIEvent*)event
{
	// Let chrome buttons receive taps; otherwise own the full playfield for touch inject.
	UIView* hit = [super hitTest:point withEvent:event];
	if(hit == self.profileButton || hit == self.contextButton)
	{
		return hit;
	}
	return self;
}

- (void)onProfileTap
{
	[PesPadIOSBridge cycleProfile];
	[self refreshHud];
}

- (void)onContextTap
{
	[PesPadIOSBridge cycleActionContext];
	[self refreshHud];
}

- (void)onDisplayTick
{
	[self refreshHud];
	[self setNeedsDisplay];
}

- (void)refreshHud
{
	self.hudLabel.text = [NSString stringWithFormat:@"  %@  ", [PesPadIOSBridge hudText]];
	NSString* profile = [NSString stringWithUTF8String:PesPadTouchModel::ProfileName()];
	NSString* context = [NSString stringWithUTF8String:PesPadTouchModel::ActionContextName()];
	[self.profileButton setTitle:profile forState:UIControlStateNormal];
	[self.contextButton setTitle:context forState:UIControlStateNormal];
}

- (void)drawRect:(CGRect)rect
{
	if(![PesPadIOSBridge isActive])
	{
		return;
	}

	CGContextRef ctx = UIGraphicsGetCurrentContext();
	if(!ctx)
	{
		return;
	}

	const CGFloat w = self.bounds.size.width;
	const CGFloat h = self.bounds.size.height;
	const CGFloat minSide = MIN(w, h);
	const CGFloat actionR = 0.055 * minSide;

	auto drawZone = [&](CGFloat nx, CGFloat ny, NSString* label, BOOL held) {
		CGPoint c = CGPointMake(nx * w, ny * h);
		CGContextSetFillColorWithColor(ctx, (held ? [UIColor colorWithRed:1 green:0.78 blue:0.3 alpha:0.55] : [UIColor colorWithWhite:1 alpha:0.18]).CGColor);
		CGContextFillEllipseInRect(ctx, CGRectMake(c.x - actionR, c.y - actionR, actionR * 2, actionR * 2));
		NSDictionary* attrs = @{
			NSFontAttributeName : [UIFont systemFontOfSize:10 weight:UIFontWeightSemibold],
			NSForegroundColorAttributeName : [UIColor colorWithWhite:1 alpha:0.9]
		};
		CGSize ts = [label sizeWithAttributes:attrs];
		[label drawAtPoint:CGPointMake(c.x - ts.width * 0.5, c.y - ts.height * 0.5) withAttributes:attrs];
	};

	const BOOL bal = PesPadTouchModel::GetProfile() == PesPadTouchModel::Profile::BaL;
	const CGFloat cx = bal ? 0.84f : 0.78f;
	const CGFloat cy = bal ? 0.72f : 0.55f;
	const CGFloat dx = bal ? 0.10f : 0.12f;
	const CGFloat dy = bal ? 0.12f : 0.15f;
	const BOOL attack = PesPadTouchModel::GetActionContext() == PesPadTouchModel::ActionContext::Attack;

	if(attack)
	{
		drawZone(cx, cy - dy, @"Through", NO);
		drawZone(cx - dx, cy, @"Pass", NO);
		drawZone(cx + dx, cy, @"Shoot", NO);
		drawZone(cx, cy + dy, @"Cross", NO);
		if(bal)
		{
			drawZone(cx - dx, cy + dy, @"Call", NO);
		}
	}
	else
	{
		drawZone(cx - dx, cy, @"Press", NO);
		drawZone(cx + dx, cy, @"Tackle", NO);
		if(bal)
		{
			drawZone(cx, cy - dy, @"Call", NO);
			drawZone(cx, cy + dy, @"Keeper", NO);
		}
		else
		{
			drawZone(cx, cy - dy, @"Switch", NO);
			drawZone(cx, cy + dy, @"Keeper", NO);
		}
	}
	drawZone(0.96f, 0.06f, @"Pause", NO);
	drawZone(0.88f, 0.06f, @"Menu", NO);
	drawZone(0.96f, 0.94f, @"A/D", NO);

	if(PesPadTouchModel::IsStickActive())
	{
		float sx = 0.0f;
		float sy = 0.0f;
		PesPadTouchModel::CurrentStickNorm(sx, sy);
		// Origin is unknown in draw without storing it; show a left-half indicator knob near last stick mag.
		CGFloat ox = w * 0.22f;
		CGFloat oy = h * 0.62f;
		CGFloat radius = 96.0f;
		CGContextSetStrokeColorWithColor(ctx, (PesPadTouchModel::IsSprintHeld() ? [UIColor colorWithRed:0.35 green:0.85 blue:0.45 alpha:0.8] : [UIColor colorWithWhite:1 alpha:0.45]).CGColor);
		CGContextSetLineWidth(ctx, 2.0);
		CGContextStrokeEllipseInRect(ctx, CGRectMake(ox - radius, oy - radius, radius * 2, radius * 2));
		CGFloat kx = ox + sx * (radius * 0.7f);
		CGFloat ky = oy + sy * (radius * 0.7f);
		CGContextSetFillColorWithColor(ctx, [UIColor colorWithWhite:1 alpha:0.85].CGColor);
		CGContextFillEllipseInRect(ctx, CGRectMake(kx - 14, ky - 14, 28, 28));
	}
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	const int64_t now = NowMs();
	const float w = static_cast<float>(self.bounds.size.width);
	const float h = static_cast<float>(self.bounds.size.height);
	for(UITouch* touch in touches)
	{
		CGPoint p = [touch locationInView:self];
		const int tid = TouchIdFor(touch);
		PesPadTouchModel::OnPress({static_cast<float>(p.x), static_cast<float>(p.y)}, w, h, now, tid);
		self.activeTouches[@(tid)] = [NSValue valueWithCGPoint:p];
	}
	[self refreshHud];
	[self setNeedsDisplay];
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	const int64_t now = NowMs();
	for(UITouch* touch in touches)
	{
		CGPoint p = [touch locationInView:self];
		const int tid = TouchIdFor(touch);
		PesPadTouchModel::OnMove({static_cast<float>(p.x), static_cast<float>(p.y)}, now, tid);
		self.activeTouches[@(tid)] = [NSValue valueWithCGPoint:p];
	}
	[self refreshHud];
	[self setNeedsDisplay];
}

- (void)endTouches:(NSSet<UITouch*>*)touches
{
	const int64_t now = NowMs();
	for(UITouch* touch in touches)
	{
		CGPoint p = [touch locationInView:self];
		const int tid = TouchIdFor(touch);
		PesPadTouchModel::OnRelease({static_cast<float>(p.x), static_cast<float>(p.y)}, now, tid);
		[self.activeTouches removeObjectForKey:@(tid)];
	}
	[self refreshHud];
	[self setNeedsDisplay];
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self endTouches:touches];
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
	[self endTouches:touches];
}

@end
