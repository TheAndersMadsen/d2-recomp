/* Native picker/audio/controls; independently authored, compiled with ARC. */
#include "apple_platform.h"
#include "apple_assets.h"
#include <SDL3/SDL.h>
#include <TargetConditionals.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#import <Foundation/Foundation.h>
#import <CommonCrypto/CommonDigest.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
#import <AVFAudio/AVFAudio.h>
#import <CoreHaptics/CoreHaptics.h>
#else
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#endif

enum { D2R_INK = 0x0D0A09, D2R_GOLD = 0xD8BD7A, D2R_GOLD_LIT = 0xFFF0C0, D2R_GILT = 0xB9954A,
       D2R_PARCHMENT = 0xD9CBA6, D2R_FADED = 0x8F8266, D2R_EMBER = 0x8A2A12 };

#if TARGET_OS_IPHONE
/* ---- Look: carved stone, forged frames, gilt lettering ----------------------
 * Drawn from the app's own artwork (tools/apple_assets/make_icon.py) and system
 * fonts. Nothing here comes from the game's files. */
/* The PadGlyphs sheet has a cell for every d2r_apple_glyph, in that order
 * (GLYPHS in make_icon.py), four to a row. */
enum { D2R_GLYPH_COLUMNS = 4, D2R_GLYPH_ROWS = 6 };
_Static_assert(D2R_APPLE_GLYPH_COUNT == D2R_GLYPH_COLUMNS * D2R_GLYPH_ROWS,
               "the glyph sheet has a cell for every d2r_apple_glyph");

static UIColor *D2RColor(uint32_t rgb, CGFloat alpha) {
    return [UIColor colorWithRed:((rgb >> 16) & 0xFF) / 255.0 green:((rgb >> 8) & 0xFF) / 255.0
                            blue:(rgb & 0xFF) / 255.0 alpha:alpha];
}
/* Engraved capitals for anything that is a label. */
static UIFont *D2RCapsFont(CGFloat size) {
    return [UIFont fontWithName:@"Copperplate-Bold" size:size] ?: [UIFont systemFontOfSize:size weight:UIFontWeightBold];
}
/* A book face for running text; it follows the user's text size. */
static UIFont *D2RBodyFont(UIFontTextStyle style, CGFloat size, BOOL italic) {
    UIFont *face = [UIFont fontWithName:italic ? @"Palatino-Italic" : @"Palatino-Roman" size:size];
    return face ? [[UIFontMetrics metricsForTextStyle:style] scaledFontForFont:face]
                : [UIFont preferredFontForTextStyle:style];
}
/* Lettering with the dark edge below it that makes it sit on the stone. */
static NSDictionary<NSAttributedStringKey, id> *D2RLetters(UIFont *font, UIColor *colour, CGFloat kern) {
    NSShadow *edge = [[NSShadow alloc] init];
    edge.shadowOffset = CGSizeMake(0, 1);
    edge.shadowBlurRadius = 0;
    edge.shadowColor = [UIColor colorWithWhite:0 alpha:0.9];
    return @{NSFontAttributeName: font, NSForegroundColorAttributeName: colour,
             NSShadowAttributeName: edge, NSKernAttributeName: @(kern)};
}
/* One cell of a catalog sheet as its own image. */
static UIImage *D2RSheetCell(NSString *name, NSInteger column, NSInteger row, NSInteger columns, NSInteger rows) {
    UIImage *sheet = [UIImage imageNamed:name];
    if (!sheet.CGImage) return nil;
    size_t width = CGImageGetWidth(sheet.CGImage) / (size_t)columns, height = CGImageGetHeight(sheet.CGImage) / (size_t)rows;
    CGImageRef cell = CGImageCreateWithImageInRect(sheet.CGImage,
        CGRectMake(column * (CGFloat)width, row * (CGFloat)height, width, height));
    UIImage *image = cell ? [UIImage imageWithCGImage:cell scale:sheet.scale orientation:UIImageOrientationUp] : nil;
    CGImageRelease(cell);
    return image;
}
/* The stone the overlay is cut from, or plain ink if the catalog is missing. */
static UIColor *D2RStone(void) {
    UIImage *tile = [UIImage imageNamed:@"Stone"];
    return tile ? [UIColor colorWithPatternImage:tile] : D2RColor(D2R_INK, 1);
}
/* A glyph cast in metal. The sheet cell is only a shape; the colour is a
 * top-to-bottom gradient, with the shape again in black one point lower. */
static UIImage *D2RMetalGlyph(UIImage *shape, CGFloat side, int tone, BOOL lit) {
    if (!shape || side < 1) return nil;
    if (tone < 0 || tone > 2) tone = D2R_APPLE_TONE_GOLD;
    /* gold, ruby, sapphire: D2R_APPLE_TONE_* */
    static const uint32_t metal[3][2] = {{0xF6E6AE, 0xA57C2E}, {0xFFB9A0, 0xB3261A}, {0xD6E4FF, 0x4A74D8}};
    uint32_t top = lit ? 0xFFFBEA : metal[tone][0], bottom = lit ? 0xFFD98A : metal[tone][1];
    CGRect body = CGRectMake(0, 0, side, side);
    UIGraphicsImageRendererFormat *format = [UIGraphicsImageRendererFormat preferredFormat];
    format.opaque = NO;
    UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc]
        initWithSize:CGSizeMake(side, side + 1) format:format];
    return [renderer imageWithActions:^(UIGraphicsImageRendererContext *context) {
        CGContextRef cg = context.CGContext;
        for (int pass = 0; pass < 2; ++pass) { /* the dark edge, then the metal */
            CGContextSaveGState(cg);
            CGContextBeginTransparencyLayer(cg, NULL);
            [shape drawInRect:pass ? body : CGRectOffset(body, 0, 1)];
            CGContextSetBlendMode(cg, kCGBlendModeSourceIn);
            if (pass) {
                CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
                NSArray *colours = @[(__bridge id)D2RColor(top, 1).CGColor, (__bridge id)D2RColor(bottom, 1).CGColor];
                CGGradientRef gradient = CGGradientCreateWithColors(space, (__bridge CFArrayRef)colours, NULL);
                CGContextDrawLinearGradient(cg, gradient, CGPointMake(0, 0), CGPointMake(0, side),
                    kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
                CGGradientRelease(gradient);
                CGColorSpaceRelease(space);
            } else {
                CGContextSetFillColorWithColor(cg, [UIColor colorWithWhite:0 alpha:0.85].CGColor);
                CGContextFillRect(cg, CGRectMake(0, 0, side, side + 1));
            }
            CGContextEndTransparencyLayer(cg);
            CGContextRestoreGState(cg);
        }
    }];
}
static UIImage *D2RGlyphShape(int glyph) {
    static UIImage *shapes[D2R_APPLE_GLYPH_COUNT];
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        for (int i = 0; i < D2R_APPLE_GLYPH_COUNT; ++i)
            shapes[i] = D2RSheetCell(@"PadGlyphs", i % D2R_GLYPH_COLUMNS, i / D2R_GLYPH_COLUMNS,
                                     D2R_GLYPH_COLUMNS, D2R_GLYPH_ROWS);
    });
    return glyph >= 0 && glyph < D2R_APPLE_GLYPH_COUNT ? shapes[glyph] : nil;
}
/* The square plate, 0 idle, 1 pressed, 2 latched. Its frame is in the caps,
 * so a key of any shape keeps square corners. */
static UIImage *D2RPadPlate(NSInteger state) {
    static UIImage *plates[3];
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        for (NSInteger i = 0; i < 3; ++i)
            plates[i] = [D2RSheetCell(@"PadPlaques", i, 0, 3, 1)
                resizableImageWithCapInsets:UIEdgeInsetsMake(16, 16, 16, 16) resizingMode:UIImageResizingModeStretch];
    });
    return plates[state];
}
/* The round plate in the same three states. */
static UIImage *D2RRoundPlate(NSInteger state) {
    static UIImage *plates[3];
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        for (NSInteger i = 0; i < 3; ++i) plates[i] = D2RSheetCell(@"RoundPlaques", i, 0, 3, 1);
    });
    return plates[state];
}
static UIImage *D2RSlab(BOOL pressed) {
    static UIImage *slabs[2];
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        for (NSInteger i = 0; i < 2; ++i)
            slabs[i] = [D2RSheetCell(@"Slab", 0, i, 1, 2)
                resizableImageWithCapInsets:UIEdgeInsetsMake(12, 34, 12, 34) resizingMode:UIImageResizingModeStretch];
    });
    return slabs[pressed ? 1 : 0];
}

/* A stretchable plate in `rect`. Its frame keeps its width down to a 44 pt
 * key and thins with the key below that. */
static void D2RDrawPlate(UIImage *plate, CGRect rect) {
    CGFloat side = MIN(CGRectGetWidth(rect), CGRectGetHeight(rect));
    if (!plate || side < 1) return;
    CGFloat k = side < 44 ? side / 44 : 1;
    CGContextRef cg = UIGraphicsGetCurrentContext();
    CGContextSaveGState(cg);
    CGContextTranslateCTM(cg, CGRectGetMinX(rect), CGRectGetMinY(rect));
    CGContextScaleCTM(cg, k, k);
    [plate drawInRect:CGRectMake(0, 0, CGRectGetWidth(rect) / k, CGRectGetHeight(rect) / k)];
    CGContextRestoreGState(cg);
}
/* `text` centred on a point, in engraved capitals that shrink until they fit
 * in `room`. Returns the width it took. */
static CGFloat D2RDrawCaption(NSString *text, CGFloat x, CGFloat y, CGFloat size, CGFloat room,
                              UIColor *colour, CGFloat kern) {
    if (!text.length) return 0;
    NSDictionary<NSAttributedStringKey, id> *letters = nil;
    CGSize box = CGSizeZero;
    for (;; size -= 0.5) {
        letters = D2RLetters(D2RCapsFont(size), colour, kern);
        box = [text sizeWithAttributes:letters];
        if (box.width <= room || size <= 6) break;
    }
    [text drawAtPoint:CGPointMake(round(x - box.width / 2), round(y - box.height / 2)) withAttributes:letters];
    return box.width;
}
/* What VoiceOver calls a control. */
static NSString *D2RControlName(const d2r_apple_hud_item *item) {
    int which = item->id;
    if (which >= D2R_APPLE_HUD_CAST1 && which <= D2R_APPLE_HUD_CAST8)
        return [NSString stringWithFormat:@"Skill %d", which - D2R_APPLE_HUD_CAST1 + 1];
    if (which >= D2R_APPLE_HUD_POTION1 && which <= D2R_APPLE_HUD_POTION4)
        return [NSString stringWithFormat:@"Belt slot %d", which - D2R_APPLE_HUD_POTION1 + 1];
    switch (which) {
    case D2R_APPLE_HUD_STICK: return @"Move";
    case D2R_APPLE_HUD_PICKUP: return @"Pick up";
    case D2R_APPLE_HUD_CASTS: return @"Other skills";
    case D2R_APPLE_HUD_MENU: return @"Game menu";
    case D2R_APPLE_HUD_ITEMS: return @"Inventory";
    case D2R_APPLE_HUD_HERO: return @"Character";
    case D2R_APPLE_HUD_SKILLS: return @"Skill tree";
    case D2R_APPLE_HUD_QUESTS: return @"Quest log";
    case D2R_APPLE_HUD_MAP: return @"Automap";
    case D2R_APPLE_HUD_MORE: return @"More keys";
    case D2R_APPLE_HUD_KEYS: return @"Keyboard";
    case D2R_APPLE_HUD_SWAP: return @"Swap weapons";
    case D2R_APPLE_HUD_RUN: return @"Run or walk";
    case D2R_APPLE_HUD_LOOT: return @"Show items on the ground";
    case D2R_APPLE_HUD_STAND: return @"Stand still";
    case D2R_APPLE_HUD_BIND: return @"Choose a skill";
    default: return item->label[0] ? @(item->label) : @(d2r_apple_hud_name(which));
    }
}

/* One control of the control layer's HUD (apple_play.h): a forged key, a round
 * button, the wide pick-up key or the stick's ring. It only shows. Touches
 * fall through to the game view, and the layer that placed the control decides
 * what was hit; VoiceOver and switch control press it through `activate`. */
@interface D2RHudView : UIView
@property(nonatomic, copy) BOOL (^activate)(int control);
- (void)show:(const d2r_apple_hud_item *)item;
@end
@implementation D2RHudView {
    d2r_apple_hud_item _item;
    BOOL _has;
    UIImage *_metal;                 /* the glyph as it was last cast */
    CGFloat _metalSide;
    int _metalGlyph, _metalTone;
    BOOL _metalLit;
}
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
        self.opaque = NO;
        self.backgroundColor = UIColor.clearColor;
        self.contentMode = UIViewContentModeRedraw;
        self.userInteractionEnabled = NO;
        self.isAccessibilityElement = YES;
        self.hidden = YES;
    }
    return self;
}
- (void)show:(const d2r_apple_hud_item *)item {
    BOOL changed = !_has || item->shape != _item.shape || item->glyph != _item.glyph ||
                   item->tone != _item.tone || item->pressed != _item.pressed || item->lit != _item.lit ||
                   item->dim != _item.dim || item->hollow != _item.hollow || item->icon != _item.icon ||
                   item->faint != _item.faint || strncmp(item->label, _item.label, sizeof _item.label);
    BOOL renamed = !_has || item->id != _item.id || strncmp(item->label, _item.label, sizeof _item.label);
    _item = *item;
    _item.label[sizeof _item.label - 1] = '\0';
    _has = YES;
    CGRect frame = CGRectMake(item->rect.x, item->rect.y, item->rect.w, item->rect.h);
    if (!CGRectEqualToRect(frame, self.frame)) self.frame = frame;
    if (renamed) {
        self.accessibilityIdentifier = @(d2r_apple_hud_name(_item.id));
        self.accessibilityLabel = D2RControlName(&_item);
    }
    if (changed) [self setNeedsDisplay];
    /* What lies on the picture lets it show through until it is touched or
     * lit. A round control there is drawn as glass and a hollow one as a rim:
     * those are light enough as they are. */
    BOOL glass = item->hollow || item->shape == D2R_APPLE_SHAPE_ROUND;
    CGFloat alpha = item->faint && !glass && !item->pressed && !item->lit ? 0.7 : 1.0;
    if (self.alpha != alpha) self.alpha = alpha;
    self.hidden = NO;
}
- (UIAccessibilityTraits)accessibilityTraits {
    if (_item.id == D2R_APPLE_HUD_STICK) return UIAccessibilityTraitAllowsDirectInteraction;
    return UIAccessibilityTraitButton | (_item.lit ? UIAccessibilityTraitSelected : 0) |
           (_item.dim ? UIAccessibilityTraitNotEnabled : 0);
}
- (BOOL)accessibilityActivate {
    return _has && _item.id != D2R_APPLE_HUD_STICK && self.activate && self.activate(_item.id);
}
- (UIImage *)metal:(CGFloat)side {
    BOOL lit = _item.lit != 0;
    if (!_metal || side != _metalSide || _item.glyph != _metalGlyph || _item.tone != _metalTone || lit != _metalLit) {
        _metalSide = side;
        _metalGlyph = _item.glyph;
        _metalTone = _item.tone;
        _metalLit = lit;
        _metal = D2RMetalGlyph(D2RGlyphShape(_item.glyph), side, _item.tone, lit);
    }
    return _metal;
}
/* A square plate: the picture over its caption. The numbered keys are read
 * by their number, the rest by their picture. */
- (void)drawKey:(CGRect)bounds {
    CGFloat width = CGRectGetWidth(bounds), side = MIN(width, CGRectGetHeight(bounds));
    BOOL lit = _item.lit, down = _item.pressed;
    UIImage *plate = D2RPadPlate(lit ? 2 : down ? 1 : 0);
    if (plate) {
        D2RDrawPlate(plate, bounds);
    } else {
        [D2RColor(lit ? D2R_EMBER : D2R_INK, 0.9) setFill];
        [[UIBezierPath bezierPathWithRoundedRect:CGRectInset(bounds, 1, 1) cornerRadius:6] fill];
    }
    CGFloat midX = CGRectGetMidX(bounds), top = CGRectGetMidY(bounds) - side / 2 + (down ? 1 : 0);
    NSString *caption = @(_item.label);
    UIColor *gold = D2RColor(lit ? D2R_GOLD_LIT : D2R_GOLD, 1);
    BOOL numbered = caption.length && caption.length <= 2;
    if (!D2RGlyphShape(_item.glyph)) {
        D2RDrawCaption(caption, midX, top + side / 2, MAX(9, round(side * 0.3)), width - 10, gold, 0.3);
        return;
    }
    if (!caption.length) {
        CGFloat only = round(side * 0.56);
        [[self metal:only] drawAtPoint:CGPointMake(round(midX - only / 2), round(top + (side - only) / 2))];
        return;
    }
    CGFloat glyph = round(side * (numbered ? 0.40 : 0.46));
    [[self metal:glyph] drawAtPoint:CGPointMake(round(midX - glyph / 2),
                                                round(top + side * (numbered ? 0.14 : 0.15)))];
    D2RDrawCaption(caption, midX, top + side * (numbered ? 0.745 : 0.775),
                   MAX(8, round(side * (numbered ? 0.25 : 0.18) * 2) / 2), width - 10, gold, numbered ? 0 : 0.3);
}
/* A round button: Attack and the skill keys under the right thumb. */
- (void)drawRound:(CGRect)bounds {
    CGFloat side = MIN(CGRectGetWidth(bounds), CGRectGetHeight(bounds));
    CGRect disc = CGRectMake(CGRectGetMidX(bounds) - side / 2, CGRectGetMidY(bounds) - side / 2, side, side);
    BOOL lit = _item.lit, down = _item.pressed;
    UIImage *plate = D2RRoundPlate(lit ? 2 : down ? 1 : 0);
    if (plate) {
        [plate drawInRect:disc];
    } else {
        [D2RColor(lit ? D2R_EMBER : D2R_INK, 0.9) setFill];
        [[UIBezierPath bezierPathWithOvalInRect:CGRectInset(disc, 1, 1)] fill];
    }
    CGFloat midX = CGRectGetMidX(disc), top = CGRectGetMinY(disc) + (down ? 1 : 0);
    NSString *caption = @(_item.label);
    UIColor *gold = D2RColor(lit ? D2R_GOLD_LIT : D2R_GOLD, 1);
    BOOL numbered = caption.length && caption.length <= 2;
    if (!caption.length || !D2RGlyphShape(_item.glyph) || _item.icon) {
        CGFloat only = round(side * 0.5);
        if (D2RGlyphShape(_item.glyph))
            [[self metal:only] drawAtPoint:CGPointMake(round(midX - only / 2), round(top + (side - only) / 2))];
        else
            D2RDrawCaption(caption, midX, top + side / 2, MAX(9, round(side * 0.24)), side * 0.62, gold, 0.3);
        return;
    }
    CGFloat glyph = round(side * (numbered ? 0.32 : 0.40));
    [[self metal:glyph] drawAtPoint:CGPointMake(round(midX - glyph / 2),
                                                round(top + side * (numbered ? 0.19 : 0.19)))];
    D2RDrawCaption(caption, midX, top + side * (numbered ? 0.69 : 0.72),
                   MAX(8, round(side * (numbered ? 0.23 : 0.125) * 2) / 2), side * 0.62, gold, numbered ? 0 : 0.5);
}
/* The pick-up key of the deck: a slab that says what it does. */
- (void)drawWide:(CGRect)bounds {
    CGFloat width = CGRectGetWidth(bounds), height = CGRectGetHeight(bounds);
    BOOL down = _item.pressed;
    UIImage *slab = D2RSlab(down);
    if (slab) {
        D2RDrawPlate(slab, bounds);
    } else {
        [D2RColor(D2R_INK, 0.92) setFill];
        [[UIBezierPath bezierPathWithRoundedRect:bounds cornerRadius:6] fill];
    }
    CGFloat midX = CGRectGetMidX(bounds), midY = CGRectGetMidY(bounds) + (down ? 1 : 0);
    NSString *caption = @(_item.label);
    UIColor *gold = D2RColor(0xE6CF92, 1);
    CGFloat glyph = round(height * 0.5), size = MAX(9, round(height * 0.36));
    /* Between the two rubies. */
    CGFloat room = width - 2 * 27 * MIN(1, height / 44);
    UIImage *hand = [self metal:glyph];
    if (!caption.length) {
        [hand drawAtPoint:CGPointMake(round(midX - glyph / 2), round(midY - glyph / 2))];
        return;
    }
    CGFloat text = [caption sizeWithAttributes:D2RLetters(D2RCapsFont(size), gold, 0.6)].width;
    if (!hand || glyph + 6 + text > room) {
        D2RDrawCaption(caption, midX, midY, size, MAX(room, 20), gold, 0.6);
        return;
    }
    CGFloat left = round(midX - (glyph + 6 + text) / 2);
    [hand drawAtPoint:CGPointMake(left, round(midY - glyph / 2))];
    D2RDrawCaption(caption, left + glyph + 6 + text / 2, midY, size, text + 1, gold, 0.6);
}
/* The stick's ring: a shallow dish with a gilt rim and a stud at each
 * quarter. Its knob is a view of its own, so that moving it draws nothing. */
- (void)drawRing:(CGRect)bounds {
    CGFloat side = MIN(CGRectGetWidth(bounds), CGRectGetHeight(bounds)), radius = side / 2;
    CGPoint centre = CGPointMake(CGRectGetMidX(bounds), CGRectGetMidY(bounds));
    UIBezierPath *(^circle)(CGFloat) = ^UIBezierPath *(CGFloat r) {
        return [UIBezierPath bezierPathWithArcCenter:centre radius:r startAngle:0 endAngle:2 * M_PI clockwise:YES];
    };
    [[UIColor colorWithWhite:0 alpha:0.34] setFill];
    [circle(radius - 1) fill];
    UIBezierPath *groove = circle(radius - 2);
    groove.lineWidth = 3.5;
    [[UIColor colorWithWhite:0 alpha:0.8] setStroke];
    [groove stroke];
    UIBezierPath *rim = circle(radius - 2);
    rim.lineWidth = 1.5;
    [D2RColor(D2R_GILT, 0.9) setStroke];
    [rim stroke];
    UIBezierPath *inner = circle(radius - 7);
    inner.lineWidth = 1;
    [D2RColor(D2R_GOLD, 0.28) setStroke];
    [inner stroke];
    for (int quarter = 0; quarter < 4; ++quarter) {
        CGFloat angle = quarter * M_PI_2;
        CGPoint at = CGPointMake(centre.x + cos(angle) * (radius - 2), centre.y + sin(angle) * (radius - 2));
        UIBezierPath *stud = [UIBezierPath bezierPath];
        [stud moveToPoint:CGPointMake(at.x, at.y - 3.5)];
        [stud addLineToPoint:CGPointMake(at.x + 3.5, at.y)];
        [stud addLineToPoint:CGPointMake(at.x, at.y + 3.5)];
        [stud addLineToPoint:CGPointMake(at.x - 3.5, at.y)];
        [stud closePath];
        [D2RColor(D2R_GOLD, 1) setFill];
        [stud fill];
        [[UIColor colorWithWhite:0 alpha:0.85] setStroke];
        stud.lineWidth = 0.7;
        [stud stroke];
    }
}
/* A control that lies on one of the game's globes: a gilt rim around it and,
 * for a button, its picture small and pale in the middle, so that the globe
 * still shows how full it is. Pressed or lit, it glows. */
- (void)drawHollow:(CGRect)bounds {
    CGFloat side = MIN(CGRectGetWidth(bounds), CGRectGetHeight(bounds)), radius = side / 2;
    CGPoint centre = CGPointMake(CGRectGetMidX(bounds), CGRectGetMidY(bounds));
    BOOL lit = _item.lit, down = _item.pressed;
    UIBezierPath *(^circle)(CGFloat) = ^UIBezierPath *(CGFloat r) {
        return [UIBezierPath bezierPathWithArcCenter:centre radius:r startAngle:0 endAngle:2 * M_PI clockwise:YES];
    };
    if (down || lit) {
        [D2RColor(D2R_GOLD_LIT, down ? 0.26 : 0.14) setFill];
        [circle(radius - 3) fill];
    }
    UIBezierPath *groove = circle(radius - 2.5);
    groove.lineWidth = 4.5;
    [[UIColor colorWithWhite:0 alpha:0.75] setStroke];
    [groove stroke];
    UIBezierPath *rim = circle(radius - 2.5);
    rim.lineWidth = 2;
    [D2RColor(down || lit ? D2R_GOLD_LIT : D2R_GILT, 0.95) setStroke];
    [rim stroke];
    if (_item.shape != D2R_APPLE_SHAPE_ROUND || !D2RGlyphShape(_item.glyph)) return;
    /* The sword is always there and stays pale; anything else is news. */
    BOOL plain = _item.glyph == D2R_APPLE_GLYPH_ATTACK && !down && !lit;
    CGFloat glyph = round(side * 0.36);
    [[self metal:glyph] drawAtPoint:CGPointMake(round(centre.x - glyph / 2), round(centre.y - glyph / 2))
                          blendMode:kCGBlendModeNormal alpha:plain ? 0.55 : 1.0];
}
/* A round control that floats on the picture: a disc of dark glass with a
 * gilt rim, its picture in metal and, where it has a number, that under it.
 * The game shows through it until it is pressed or lit. */
- (void)drawFloat:(CGRect)bounds {
    CGFloat side = MIN(CGRectGetWidth(bounds), CGRectGetHeight(bounds)), radius = side / 2;
    CGPoint centre = CGPointMake(CGRectGetMidX(bounds), CGRectGetMidY(bounds));
    BOOL lit = _item.lit, down = _item.pressed;
    UIBezierPath *(^circle)(CGFloat) = ^UIBezierPath *(CGFloat r) {
        return [UIBezierPath bezierPathWithArcCenter:centre radius:r startAngle:0 endAngle:2 * M_PI clockwise:YES];
    };
    [(lit ? D2RColor(D2R_EMBER, 0.6) : down ? D2RColor(0x4E3C22, 0.88) : D2RColor(D2R_INK, 0.5)) setFill];
    [circle(radius - 1) fill];
    UIBezierPath *edge = circle(radius - 0.5);
    edge.lineWidth = 1;
    [[UIColor colorWithWhite:0 alpha:0.55] setStroke];
    [edge stroke];
    UIBezierPath *rim = circle(radius - 1.75);
    rim.lineWidth = lit ? 2 : 1.5;
    [D2RColor(lit || down ? D2R_GOLD_LIT : D2R_GILT, 0.92) setStroke];
    [rim stroke];
    NSString *caption = @(_item.label);
    UIColor *gold = D2RColor(lit ? D2R_GOLD_LIT : D2R_GOLD, 1);
    CGFloat top = centre.y - radius + (down ? 1 : 0);
    if (!D2RGlyphShape(_item.glyph)) {
        D2RDrawCaption(caption, centre.x, top + radius, MAX(9, round(side * 0.3)), side * 0.7, gold, 0.3);
        return;
    }
    if (_item.icon || !caption.length) {
        CGFloat only = round(side * 0.52);
        [[self metal:only] drawAtPoint:CGPointMake(round(centre.x - only / 2), round(top + (side - only) / 2))];
        return;
    }
    CGFloat glyph = round(side * 0.40);
    [[self metal:glyph] drawAtPoint:CGPointMake(round(centre.x - glyph / 2), round(top + side * 0.17))];
    D2RDrawCaption(caption, centre.x, top + side * 0.72, MAX(8, round(side * 0.21 * 2) / 2), side * 0.66, gold, 0);
}
- (void)drawRect:(CGRect)dirty {
    (void)dirty;
    CGRect bounds = self.bounds;
    if (!_has || MIN(CGRectGetWidth(bounds), CGRectGetHeight(bounds)) < 12) return;
    /* A key with nothing to do right now stays where it is, faded. */
    if (_item.dim) CGContextSetAlpha(UIGraphicsGetCurrentContext(), _item.icon ? 0.28 : 0.45);
    if (_item.hollow) { [self drawHollow:bounds]; return; }
    if (_item.faint && _item.shape == D2R_APPLE_SHAPE_ROUND) { [self drawFloat:bounds]; return; }
    switch (_item.shape) {
    case D2R_APPLE_SHAPE_RING: [self drawRing:bounds]; break;
    case D2R_APPLE_SHAPE_ROUND: [self drawRound:bounds]; break;
    case D2R_APPLE_SHAPE_WIDE: [self drawWide:bounds]; break;
    default: [self drawKey:bounds]; break;
    }
}
@end

/* A wide stone button with a ruby at each end: Import, Done and Resume Sound. */
@interface D2RSlabButton : UIControl
- (instancetype)initWithTitle:(NSString *)title size:(CGFloat)size height:(CGFloat)height;
@end
@implementation D2RSlabButton {
    NSString *_title;
    CGFloat _size, _height;
}
- (instancetype)initWithTitle:(NSString *)title size:(CGFloat)size height:(CGFloat)height {
    if ((self = [super initWithFrame:CGRectZero])) {
        _title = [title copy];
        _size = size;
        _height = height;
        self.opaque = NO;
        self.backgroundColor = UIColor.clearColor;
        self.contentMode = UIViewContentModeRedraw;
        self.isAccessibilityElement = YES;
        self.accessibilityLabel = title;
    }
    return self;
}
- (UIAccessibilityTraits)accessibilityTraits {
    return UIAccessibilityTraitButton | (self.enabled ? 0 : UIAccessibilityTraitNotEnabled);
}
- (NSDictionary<NSAttributedStringKey, id> *)letters {
    return D2RLetters(D2RCapsFont(_size), D2RColor(0xE6CF92, 1), 0.6);
}
- (CGSize)intrinsicContentSize {
    return CGSizeMake(ceil([_title sizeWithAttributes:[self letters]].width) + 80, _height);
}
- (CGSize)sizeThatFits:(CGSize)size { (void)size; return self.intrinsicContentSize; }
- (void)setHighlighted:(BOOL)highlighted {
    BOOL changed = highlighted != self.highlighted;
    [super setHighlighted:highlighted];
    if (changed) [self setNeedsDisplay];
}
- (void)setEnabled:(BOOL)enabled {
    BOOL changed = enabled != self.enabled;
    [super setEnabled:enabled];
    if (changed) [self setNeedsDisplay];
}
- (void)drawRect:(CGRect)dirty {
    (void)dirty;
    CGRect bounds = self.bounds;
    CGContextRef cg = UIGraphicsGetCurrentContext();
    if (!self.enabled) CGContextSetAlpha(cg, 0.45);
    BOOL down = self.highlighted && self.enabled;
    UIImage *slab = D2RSlab(down);
    if (slab) {
        [slab drawInRect:bounds];
    } else {
        [D2RColor(D2R_INK, 0.92) setFill];
        [[UIBezierPath bezierPathWithRoundedRect:bounds cornerRadius:6] fill];
    }
    NSDictionary<NSAttributedStringKey, id> *letters = [self letters];
    CGSize text = [_title sizeWithAttributes:letters];
    [_title drawAtPoint:CGPointMake(round(CGRectGetMidX(bounds) - text.width / 2),
        round(CGRectGetMidY(bounds) - text.height / 2) + (down ? 1 : 0)) withAttributes:letters];
}
@end

/* Everything around the game image: stone, darker toward the screen edges,
 * with a gilt line framing the picture. It takes no touches -- a tap beside
 * the image still reaches the game view underneath. */
@interface D2RBackdropView : UIView
- (void)frameGame:(CGRect)game;
/* Where the picture has the screen there is no stone to carve: what little
 * lies beside it is left black, and nothing frames it. */
- (void)setBare:(BOOL)bare;
@end
@implementation D2RBackdropView {
    CAGradientLayer *_shade;
    CAShapeLayer *_hole, *_groove, *_gilt;
    CGRect _game;
    BOOL _bare;
}
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
        self.userInteractionEnabled = NO;
        self.isAccessibilityElement = NO;
        self.backgroundColor = D2RStone();
        _shade = [CAGradientLayer layer];
        _shade.colors = @[(__bridge id)[UIColor colorWithWhite:0 alpha:0.50].CGColor,
                          (__bridge id)[UIColor colorWithWhite:0 alpha:0.0].CGColor,
                          (__bridge id)[UIColor colorWithWhite:0 alpha:0.0].CGColor,
                          (__bridge id)[UIColor colorWithWhite:0 alpha:0.55].CGColor];
        _shade.locations = @[@0.0, @0.14, @0.80, @1.0];
        [self.layer addSublayer:_shade];
        _groove = [CAShapeLayer layer];
        _groove.fillColor = nil;
        _groove.strokeColor = [UIColor colorWithWhite:0 alpha:0.85].CGColor;
        _groove.lineWidth = 2;
        [self.layer addSublayer:_groove];
        _gilt = [CAShapeLayer layer];
        _gilt.fillColor = nil;
        _gilt.strokeColor = D2RColor(D2R_GILT, 1).CGColor;
        _gilt.lineWidth = 1.5;
        [self.layer addSublayer:_gilt];
        _hole = [CAShapeLayer layer];
        _hole.fillRule = kCAFillRuleEvenOdd;
        self.layer.mask = _hole;
    }
    return self;
}
- (void)frameGame:(CGRect)game {
    if (CGRectEqualToRect(game, _game)) return;
    _game = game;
    [self setNeedsLayout];
}
- (void)setBare:(BOOL)bare {
    if (bare == _bare) return;
    _bare = bare;
    self.backgroundColor = bare ? UIColor.blackColor : D2RStone();
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _shade.hidden = _groove.hidden = _gilt.hidden = bare;
    [CATransaction commit];
}
- (void)layoutSubviews {
    [super layoutSubviews];
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    CGRect bounds = self.bounds;
    _shade.frame = bounds;
    UIBezierPath *around = [UIBezierPath bezierPathWithRect:bounds];
    if (!CGRectIsEmpty(_game)) [around appendPath:[UIBezierPath bezierPathWithRect:_game]];
    _hole.frame = bounds;
    _hole.path = around.CGPath;
    BOOL framed = !CGRectIsEmpty(_game);
    _gilt.path = framed ? [UIBezierPath bezierPathWithRect:CGRectInset(_game, -0.75, -0.75)].CGPath : NULL;
    _groove.path = framed ? [UIBezierPath bezierPathWithRect:CGRectInset(_game, -2.5, -2.5)].CGPath : NULL;
    [CATransaction commit];
}
@end

/* A rule with a ruby in the middle, under the title. */
@interface D2ROrnamentView : UIView
@end
@implementation D2ROrnamentView
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
        self.opaque = NO;
        self.backgroundColor = UIColor.clearColor;
        self.contentMode = UIViewContentModeRedraw;
        self.isAccessibilityElement = NO;
    }
    return self;
}
- (CGSize)intrinsicContentSize { return CGSizeMake(230, 14); }
- (void)drawRect:(CGRect)dirty {
    (void)dirty;
    CGContextRef cg = UIGraphicsGetCurrentContext();
    CGRect bounds = self.bounds;
    CGFloat midX = CGRectGetMidX(bounds), midY = CGRectGetMidY(bounds);
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    NSArray *colours = @[(__bridge id)D2RColor(D2R_GILT, 0).CGColor, (__bridge id)D2RColor(D2R_GILT, 1).CGColor];
    CGGradientRef fade = CGGradientCreateWithColors(space, (__bridge CFArrayRef)colours, NULL);
    for (int right = 0; right < 2; ++right) { /* each line fades toward its outer end */
        CGFloat inner = right ? midX + 11 : midX - 11, outer = right ? CGRectGetMaxX(bounds) : CGRectGetMinX(bounds);
        CGContextSaveGState(cg);
        CGContextClipToRect(cg, CGRectMake(MIN(inner, outer), midY - 0.5, fabs(outer - inner), 1));
        CGContextDrawLinearGradient(cg, fade, CGPointMake(outer, midY), CGPointMake(inner, midY), 0);
        CGContextRestoreGState(cg);
    }
    CGGradientRelease(fade);
    CGColorSpaceRelease(space);
    UIBezierPath *gem = [UIBezierPath bezierPath];
    [gem moveToPoint:CGPointMake(midX, midY - 6)];
    [gem addLineToPoint:CGPointMake(midX + 6, midY)];
    [gem addLineToPoint:CGPointMake(midX, midY + 6)];
    [gem addLineToPoint:CGPointMake(midX - 6, midY)];
    [gem closePath];
    [D2RColor(0xC2301C, 1) setFill];
    [gem fill];
    [D2RColor(0xE6CF92, 1) setStroke];
    gem.lineWidth = 1;
    [gem stroke];
}
@end

/* A view that is a gradient: the ember glow behind the emblem. */
@interface D2RGlowView : UIView
@end
@implementation D2RGlowView
+ (Class)layerClass { return CAGradientLayer.class; }
@end
#endif

@interface D2RApplePlatformState : NSObject
#if TARGET_OS_IPHONE
    <UIDocumentPickerDelegate>
#endif
{
@public
    d2r_apple_platform_hooks hooks;
    BOOL live, busy, playing, background, interrupted, sessionEnded;
#if TARGET_OS_IPHONE
    UIBackgroundTaskIdentifier bgTask;
    BOOL keyboardVisible;                           /* the control layer has the keyboard up */
    BOOL keyboardOnScreen;                          /* and the system shows one */
    CGFloat keyboardTop;                            /* its top edge, in the window */
    d2r_apple_hud hud;                              /* what the control layer wants shown */
    D2RHudView *controls[D2R_APPLE_HUD_COUNT];      /* one view per control, made when first shown */
    uint8_t held[D2R_APPLE_HUD_COUNT];              /* a finger was on it at the last update */
    BOOL hapticsEnabled;
    BOOL hapticEngineRunning;
    BOOL hasPrevSnap;
    uint32_t prevHeroMode;
    uint16_t prevLevel;
    uint64_t prevUiBits;
    uint64_t lastAttackHapticMs;
    uint64_t lastHitHapticMs;
    uint64_t lastTransitionHapticMs;
#endif
    NSUInteger toastSeq;
    /* The header promises paths that stay valid until destroy. NSString's
     * fileSystemRepresentation is autoreleased storage, so own the bytes. */
    char gameRootPath[1024], saveRootPath[1024];
}
@property(nonatomic, copy) NSString *gameRoot;
@property(nonatomic, copy) NSString *saveRoot;
@property(nonatomic, copy) NSString *expectedHash;
@property(nonatomic, strong) NSMutableArray *observers;
#if TARGET_OS_IPHONE
@property(nonatomic, weak) UIWindow *window;
@property(nonatomic, strong) D2RBackdropView *backdrop;      /* stone around the game image */
@property(nonatomic, strong) UIImageView *knob;              /* the stick's knob, above every control */
@property(nonatomic, strong) UIView *home;                   /* start panel */
@property(nonatomic, strong) UILabel *statusLabel;
@property(nonatomic, strong) UIActivityIndicatorView *spinner;
@property(nonatomic, strong) D2RSlabButton *importButton;
@property(nonatomic, strong) D2RSlabButton *resumeButton;
@property(nonatomic, strong) D2RSlabButton *doneButton;      /* above the keyboard */
@property(nonatomic, strong) UIImpactFeedbackGenerator *haptics;
@property(nonatomic, strong) CHHapticEngine *hapticEngine;
@property(nonatomic, strong) UITapGestureRecognizer *presetTap;
@property(nonatomic, strong) UILabel *toastLabel;
@property(nonatomic, strong) UIDocumentPickerViewController *picker;
#else
@property(nonatomic, weak) NSWindow *window;
@property(nonatomic, strong) NSMenuItem *importItem;
@property(nonatomic, strong) NSMenuItem *presetItem;
@property(nonatomic, strong) NSView *home;
@property(nonatomic, strong) NSTextField *statusLabel;
@property(nonatomic, strong) NSButton *importButton;
@property(nonatomic, strong) NSTextField *toastLabel;
#endif
- (void)beginImport;
- (void)consumeURLs:(NSArray<NSURL *> *)urls;
- (void)setSessionPlaying:(BOOL)value;
- (void)setBackground:(BOOL)value;
#if TARGET_OS_IPHONE
- (void)applyHud:(const d2r_apple_hud *)value;
#endif
- (void)showStatus:(NSString *)message;
@end

struct d2r_apple_platform { void *retained; };
static D2RApplePlatformState *state(d2r_apple_platform *p) {
    return p ? (__bridge D2RApplePlatformState *)p->retained : nil;
}
static int verify_pe(const char *path, const char *name, void *user, char *error, size_t n) {
    if (strcmp(name, "Game.exe")) return 1;
    D2RApplePlatformState *s = (__bridge D2RApplePlatformState *)user;
    if (!s.expectedHash.length) return 1; /* display/import check has no game library */
    FILE *file = fopen(path, "rb");
    if (!file) { snprintf(error, n, "Cannot verify Game.exe"); return 0; }
    CC_SHA256_CTX context;
    CC_SHA256_Init(&context);
    unsigned char buffer[65536], digest[CC_SHA256_DIGEST_LENGTH];
    size_t got;
    while ((got = fread(buffer, 1, sizeof buffer, file)))
        CC_SHA256_Update(&context, buffer, (CC_LONG)got);
    int ok = !ferror(file);
    fclose(file);
    CC_SHA256_Final(digest, &context);
    char hex[CC_SHA256_DIGEST_LENGTH * 2 + 1];
    for (size_t i = 0; i < sizeof digest; ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
    ok = ok && !strcmp(hex, s.expectedHash.UTF8String);
    if (!ok) snprintf(error, n, "Game.exe is not the version this app was built for");
    return ok;
}

@implementation D2RApplePlatformState
- (void)finishImport:(BOOL)complete message:(NSString *)message {
    busy = NO;
#if TARGET_OS_IPHONE
    self.importButton.enabled = !playing;
    [self.spinner stopAnimating];
#else
    self.importItem.enabled = !playing;
    self.importButton.enabled = !playing;
    [self showStatus:message];
#endif
    if (live && hooks.import_finished)
        hooks.import_finished(hooks.user, complete, message.UTF8String);
}
- (void)consumeURLs:(NSArray<NSURL *> *)urls {
    if (!live || playing) return;
    busy = YES;
#if TARGET_OS_IPHONE
    self.importButton.enabled = NO;
    [self.spinner startAnimating];
#else
    self.importItem.enabled = NO;
    self.importButton.enabled = NO;
#endif
    [self showStatus:urls.count ? @"Copying and checking your game files…" : @"Checking game files…"];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        @autoreleasepool {
            NSMutableArray<NSString *> *failures = [NSMutableArray array];
            NSUInteger imported = 0;
            for (NSURL *url in urls) {
                BOOL scoped = [url startAccessingSecurityScopedResource];
                NSFileCoordinator *coordinator = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
                NSError *coordinateError = nil;
                [coordinator coordinateReadingItemAtURL:url options:0 error:&coordinateError
                    byAccessor:^(NSURL *readURL) {
                        NSNumber *directory = nil;
                        [readURL getResourceValue:&directory forKey:NSURLIsDirectoryKey error:nil];
                        NSError *listingError = nil;
                        NSArray<NSURL *> *files = directory.boolValue ?
                            [[NSFileManager defaultManager] contentsOfDirectoryAtURL:readURL
                                includingPropertiesForKeys:@[NSURLIsRegularFileKey]
                                options:NSDirectoryEnumerationSkipsHiddenFiles error:&listingError] : @[readURL];
                        if (listingError) [failures addObject:listingError.localizedDescription];
                        for (NSURL *file in files) {
                            if (d2r_apple_asset_index(file.lastPathComponent.UTF8String) < 0) continue;
                            char error[256] = {0};
                            if (!d2r_apple_asset_import(file.fileSystemRepresentation,
                                self.gameRoot.fileSystemRepresentation, verify_pe,
                                (__bridge void *)self, error, sizeof error)) {
                                [failures addObject:[NSString stringWithFormat:@"%@: %s", file.lastPathComponent, error]];
                            }
                        }
                    }];
                if (coordinateError) [failures addObject:coordinateError.localizedDescription];
                if (scoped) [url stopAccessingSecurityScopedResource];
                ++imported;
            }
            char error[256] = {0};
            d2r_apple_asset_report report;
            BOOL complete = d2r_apple_assets_scan(self.gameRoot.fileSystemRepresentation, &report, error, sizeof error);
            if (complete && self.expectedHash.length) {
                NSString *pe = [self.gameRoot stringByAppendingPathComponent:@"Game.exe"];
                complete = verify_pe(pe.fileSystemRepresentation, "Game.exe", (__bridge void *)self, error, sizeof error);
            }
            /* First launch, nothing imported yet: say how to begin instead
             * of reporting which file the scan missed first. */
#if TARGET_OS_IPHONE
            NSString *welcome = @"Add your own game files to begin. Tap Import and choose the folder that holds Game.exe and the .mpq archives.";
#else
            NSString *welcome = @"Add your own game files to begin: choose Game Files > Import Game Folder and pick the folder that holds Game.exe and the .mpq archives.";
#endif
            NSString *message = failures.count ? [failures componentsJoinedByString:@"\n"] :
                complete ? @"Game files are ready." :
                (!imported && !report.present && !report.invalid) ? welcome :
                [NSString stringWithFormat:@"Some game files are still missing or unusable (%d usable so far). %s",
                    __builtin_popcount(report.present), error];
            dispatch_async(dispatch_get_main_queue(), ^{
                if (self->live) [self finishImport:complete && !failures.count message:message];
            });
        }
    });
}
- (void)beginImport {
    if (!live || busy || playing) return;
    busy = YES;
#if TARGET_OS_IPHONE
    self.importButton.enabled = NO;
    self.picker = [[UIDocumentPickerViewController alloc]
        initForOpeningContentTypes:@[UTTypeFolder, UTTypeData] asCopy:NO];
    self.picker.allowsMultipleSelection = YES;
    self.picker.delegate = self;
    UIViewController *controller = self.window.rootViewController;
    while (controller.presentedViewController) controller = controller.presentedViewController;
    if (!controller) { [self finishImport:NO message:@"No active window for import."]; return; }
    [controller presentViewController:self.picker animated:YES completion:nil];
#else
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    panel.canChooseFiles = NO;
    panel.canChooseDirectories = YES;
    panel.allowsMultipleSelection = NO;
    panel.message = @"Choose your installed game folder. MPQs and Game.exe will be copied into this app's storage.";
    [panel beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse response) {
        if (!self->live) return;
        if (response == NSModalResponseOK) [self consumeURLs:panel.URLs];
        else [self finishImport:NO message:@"Import cancelled."];
    }];
#endif
}
#if TARGET_OS_IPHONE
- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    (void)controller;
    self.picker = nil;
    [self consumeURLs:urls];
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller {
    (void)controller;
    self.picker = nil;
    [self finishImport:NO message:@"Import cancelled."];
}
/* VoiceOver and switch control: press and let go, as a short tap would. */
- (void)initHaptics {
    hapticsEnabled = YES;
    self.haptics = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
    if (![CHHapticEngine capabilitiesForHardware].supportsHaptics) return;
    NSError *err = nil;
    CHHapticEngine *eng = [[CHHapticEngine alloc] initAndReturnError:&err];
    if (!eng) return;
    __weak D2RApplePlatformState *weakSelf = self;
    eng.stoppedHandler = ^(CHHapticEngineStoppedReason reason) {
        (void)reason;
        D2RApplePlatformState *s = weakSelf;
        if (s) s->hapticEngineRunning = NO;
    };
    eng.resetHandler = ^{
        D2RApplePlatformState *s = weakSelf;
        if (!s || !s->live || s->background || !s.hapticEngine) return;
        s->hapticEngineRunning = [s.hapticEngine startAndReturnError:nil];
    };
    self.hapticEngine = eng;
}
- (void)playHapticIntensity:(float)intensity sharpness:(float)sharpness duration:(double)duration {
    if (!live || !hapticsEnabled || background || [NSProcessInfo processInfo].lowPowerModeEnabled) return;
    if (intensity < 0.05f) return;
    if (intensity > 1.0f) intensity = 1.0f;
    if (sharpness < 0.0f) sharpness = 0.0f;
    if (sharpness > 1.0f) sharpness = 1.0f;
    if (self.hapticEngine) {
        NSError *err = nil;
        if (!hapticEngineRunning) {
            hapticEngineRunning = [self.hapticEngine startAndReturnError:&err];
            if (!hapticEngineRunning) {
                [self.haptics impactOccurredWithIntensity:intensity];
                return;
            }
        }
        CHHapticEventParameter *pInt = [[CHHapticEventParameter alloc]
            initWithParameterID:CHHapticEventParameterIDHapticIntensity value:intensity];
        CHHapticEventParameter *pShp = [[CHHapticEventParameter alloc]
            initWithParameterID:CHHapticEventParameterIDHapticSharpness value:sharpness];
        CHHapticEvent *ev = (duration > 0.05)
            ? [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticContinuous
                                            parameters:@[pInt, pShp]
                                          relativeTime:0.0
                                              duration:duration]
            : [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticTransient
                                            parameters:@[pInt, pShp]
                                          relativeTime:0.0];
        CHHapticPattern *pat = ev ? [[CHHapticPattern alloc] initWithEvents:@[ev] parameters:@[] error:&err] : nil;
        id<CHHapticPatternPlayer> player = pat ? [self.hapticEngine createPlayerWithPattern:pat error:&err] : nil;
        if (!player || ![player startAtTime:CHHapticTimeImmediate error:&err]) {
            hapticEngineRunning = NO;
            [self.haptics impactOccurredWithIntensity:intensity];
        }
        return;
    }
    if (intensity >= 0.35f) [self.haptics impactOccurredWithIntensity:intensity];
}
#else
static NSColor *D2RMacColor(uint32_t rgb, CGFloat alpha) {
    return [NSColor colorWithSRGBRed:((rgb >> 16) & 0xFF) / 255.0
                               green:((rgb >> 8) & 0xFF) / 255.0
                                blue:(rgb & 0xFF) / 255.0
                               alpha:alpha];
}
#endif
- (void)showToast:(NSString *)message {
    if (!live || !self.toastLabel || !message.length) return;
    NSUInteger seq = ++toastSeq;
#if TARGET_OS_IPHONE
    self.toastLabel.text = [NSString stringWithFormat:@"    %@    ", message];
    self.toastLabel.hidden = NO;
    self.toastLabel.alpha = 0.0;
    [UIView animateWithDuration:0.15 animations:^{
        self.toastLabel.alpha = 1.0;
    }];
    __weak D2RApplePlatformState *weakSelf = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.6 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        D2RApplePlatformState *s = weakSelf;
        if (!s || !s->live || s->toastSeq != seq) return;
        [UIView animateWithDuration:0.25 animations:^{
            s.toastLabel.alpha = 0.0;
        } completion:^(BOOL finished) {
            (void)finished;
            if (s->toastSeq == seq) s.toastLabel.hidden = YES;
        }];
    });
#else
    self.toastLabel.stringValue = [NSString stringWithFormat:@"  %@  ", message];
    self.toastLabel.hidden = NO;
    self.toastLabel.alphaValue = 1.0;
    __weak D2RApplePlatformState *weakSelf = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.6 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        D2RApplePlatformState *s = weakSelf;
        if (!s || !s->live || s->toastSeq != seq) return;
        [NSAnimationContext runAnimationGroup:^(NSAnimationContext *ctx) {
            ctx.duration = 0.25;
            s.toastLabel.animator.alphaValue = 0.0;
        } completionHandler:^{
            if (s->toastSeq == seq) s.toastLabel.hidden = YES;
        }];
    });
#endif
}
- (void)handlePresetTap {
    if (!live || !playing || !hooks.cycle_visual_preset) return;
    const char *next = hooks.cycle_visual_preset(hooks.user);
    if (!next || !next[0]) return;
    NSString *presetStr = @(next);
    [[NSUserDefaults standardUserDefaults] setObject:presetStr forKey:@"d2r_metal_preset"];
#if TARGET_OS_IPHONE
    [self playHapticIntensity:0.55f sharpness:0.80f duration:0.0];
#endif
    [self showToast:[NSString stringWithFormat:@"Display: %@", [presetStr uppercaseString]]];
}
#if TARGET_OS_IPHONE
- (void)updateIdleTimer {
    UIApplication.sharedApplication.idleTimerDisabled = (live && playing && !background);
}
- (BOOL)activateControl:(int)control {
    if (!live || !playing || !hooks.control) return NO;
    [self playHapticIntensity:0.50f sharpness:0.85f duration:0.0];
    hooks.control(hooks.user, (d2r_apple_hud_id)control, 1);
    __weak D2RApplePlatformState *weakSelf = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.12 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        D2RApplePlatformState *s = weakSelf;
        if (s && s->live && s->hooks.control) s->hooks.control(s->hooks.user, (d2r_apple_hud_id)control, 0);
    });
    return YES;
}
/* Done, or the system took the keyboard away. The control layer owns the
 * keyboard; what it decides comes back with the next HUD. */
- (void)dismissKeyboard {
    self.doneButton.hidden = YES;
    if (live && hooks.keyboard) hooks.keyboard(hooks.user, 0);
}
/* Done sits on the keyboard's top edge while the control layer's keyboard is
 * on screen. The system's notice and the HUD arrive in either order. */
- (void)placeDone {
    UIWindow *window = self.window;
    BOOL wanted = playing && keyboardVisible && keyboardOnScreen && window;
    if (wanted) {
        CGSize size = [self.doneButton sizeThatFits:CGSizeMake(200, 44)];
        self.doneButton.frame = CGRectMake(
            CGRectGetWidth(window.bounds) - window.safeAreaInsets.right - size.width - 12,
            keyboardTop - size.height - 8, size.width, size.height);
    }
    self.doneButton.hidden = !wanted;
}
- (void)pauseAudio {
    interrupted = YES;
    self.resumeButton.hidden = NO;
    if (live && hooks.audio_pause) hooks.audio_pause(hooks.user, 1);
}
- (void)resumeAudio {
    if (background) return;
    NSError *error = nil;
    if (![[AVAudioSession sharedInstance] setActive:YES error:&error]) {
        SDL_Log("audio session activation: %s", error.localizedDescription.UTF8String);
        [self pauseAudio];
        return;
    }
    interrupted = NO;
    self.resumeButton.hidden = YES;
    if (live && hooks.audio_pause) hooks.audio_pause(hooks.user, 0);
}
static void D2RConfigureTextFields(UIView *root) {
    for (UIView *sub in root.subviews) {
        if ([sub isKindOfClass:[UITextField class]]) {
            UITextField *tf = (UITextField *)sub;
            tf.autocorrectionType = UITextAutocorrectionTypeNo;
            tf.spellCheckingType = UITextSpellCheckingTypeNo;
            tf.autocapitalizationType = UITextAutocapitalizationTypeNone;
            tf.smartQuotesType = UITextSmartQuotesTypeNo;
            tf.smartDashesType = UITextSmartDashesTypeNo;
            tf.smartInsertDeleteType = UITextSmartInsertDeleteTypeNo;
        }
        D2RConfigureTextFields(sub);
    }
}

- (void)beginBackgroundTask {
    if (bgTask != UIBackgroundTaskInvalid) return;
    __weak D2RApplePlatformState *weakSelf = self;
    bgTask = [[UIApplication sharedApplication] beginBackgroundTaskWithName:@"D2RQuiesce"
        expirationHandler:^{
            D2RApplePlatformState *s = weakSelf;
            if (!s) return;
            UIBackgroundTaskIdentifier tid = s->bgTask;
            s->bgTask = UIBackgroundTaskInvalid;
            if (tid != UIBackgroundTaskInvalid)
                [[UIApplication sharedApplication] endBackgroundTask:tid];
        }];
}
- (void)endBackgroundTask {
    UIBackgroundTaskIdentifier tid = bgTask;
    bgTask = UIBackgroundTaskInvalid;
    if (tid != UIBackgroundTaskInvalid)
        [[UIApplication sharedApplication] endBackgroundTask:tid];
}

- (void)installControls {
    UIView *view = self.window.rootViewController.view;
    [self initHaptics];
    self.backdrop = [[D2RBackdropView alloc] initWithFrame:view.bounds];
    self.backdrop.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    self.backdrop.hidden = YES;
    [view addSubview:self.backdrop];
    /* The controls go between the stone and the knob as they are first shown. */
    self.knob = [[UIImageView alloc] initWithImage:D2RRoundPlate(0)];
    self.knob.userInteractionEnabled = NO;
    self.knob.isAccessibilityElement = NO;
    self.knob.hidden = YES;
    if (!self.knob.image) { /* no catalog: a plain gilt disc */
        self.knob.backgroundColor = D2RColor(D2R_GILT, 0.85);
        self.knob.layer.masksToBounds = YES;
    }
    [view addSubview:self.knob];

    /* Start panel: what the app shows until a game is running. */
    self.home = [[UIView alloc] initWithFrame:view.bounds];
    self.home.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    self.home.backgroundColor = D2RStone();
    D2RGlowView *glow = [[D2RGlowView alloc] initWithFrame:self.home.bounds];
    glow.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    glow.userInteractionEnabled = NO;
    CAGradientLayer *embers = (CAGradientLayer *)glow.layer;
    embers.type = kCAGradientLayerRadial;
    embers.colors = @[(__bridge id)D2RColor(D2R_EMBER, 0.55).CGColor, (__bridge id)D2RColor(D2R_EMBER, 0.14).CGColor,
                      (__bridge id)[UIColor colorWithWhite:0 alpha:0.45].CGColor];
    embers.locations = @[@0.0, @0.55, @1.0];
    embers.startPoint = CGPointMake(0.5, 0.40);
    embers.endPoint = CGPointMake(1.25, 1.05);
    [self.home addSubview:glow];
    UIImageView *emblem = [[UIImageView alloc] initWithImage:[UIImage imageNamed:@"Emblem"]];
    emblem.contentMode = UIViewContentModeScaleAspectFit;
    emblem.isAccessibilityElement = NO;
    UILabel *title = [[UILabel alloc] init];
    NSString *name = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleDisplayName"] ?: @"D2 Recomp";
    title.attributedText = [[NSAttributedString alloc] initWithString:name
        attributes:D2RLetters(D2RCapsFont(32), D2RColor(D2R_GOLD, 1), 2.5)];
    title.accessibilityTraits = UIAccessibilityTraitHeader;
    D2ROrnamentView *rule = [[D2ROrnamentView alloc] initWithFrame:CGRectZero];
    self.statusLabel = [[UILabel alloc] init];
    self.statusLabel.numberOfLines = 0;
    self.statusLabel.textAlignment = NSTextAlignmentCenter;
    self.statusLabel.font = D2RBodyFont(UIFontTextStyleCallout, 17, NO);
    self.statusLabel.adjustsFontForContentSizeCategory = YES;
    self.statusLabel.textColor = D2RColor(D2R_PARCHMENT, 1);
    self.spinner = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleMedium];
    self.spinner.color = D2RColor(D2R_GOLD, 1);
    self.spinner.hidesWhenStopped = YES;
    self.importButton = [[D2RSlabButton alloc] initWithTitle:@"Import Game Files" size:16 height:50];
    [self.importButton addTarget:self action:@selector(beginImport) forControlEvents:UIControlEventTouchUpInside];
    UILabel *hint = [[UILabel alloc] init];
    hint.numberOfLines = 0;
    hint.textAlignment = NSTextAlignmentCenter;
    hint.font = D2RBodyFont(UIFontTextStyleFootnote, 14, YES);
    hint.adjustsFontForContentSizeCategory = YES;
    hint.textColor = D2RColor(D2R_FADED, 1);
    hint.text = @"This app contains no game data. Your files stay on this device, in the app’s GameData folder (also visible in Files).";
    UIStackView *stack = [[UIStackView alloc] initWithArrangedSubviews:
        @[emblem, title, rule, self.statusLabel, self.spinner, self.importButton, hint]];
    stack.axis = UILayoutConstraintAxisVertical;
    stack.alignment = UIStackViewAlignmentCenter;
    stack.spacing = 14;
    [stack setCustomSpacing:6 afterView:emblem];
    [stack setCustomSpacing:8 afterView:title];
    [stack setCustomSpacing:22 afterView:self.importButton];
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    [self.home addSubview:stack];
    [view addSubview:self.home];
    UILayoutGuide *safe = self.home.safeAreaLayoutGuide;
    NSLayoutConstraint *wide = [stack.widthAnchor constraintEqualToConstant:420];
    wide.priority = UILayoutPriorityDefaultHigh;
    [NSLayoutConstraint activateConstraints:@[
        [emblem.widthAnchor constraintEqualToConstant:150],
        [emblem.heightAnchor constraintEqualToConstant:150],
        [stack.centerXAnchor constraintEqualToAnchor:safe.centerXAnchor],
        [stack.centerYAnchor constraintEqualToAnchor:safe.centerYAnchor],
        [stack.leadingAnchor constraintGreaterThanOrEqualToAnchor:safe.leadingAnchor constant:24],
        [stack.trailingAnchor constraintLessThanOrEqualToAnchor:safe.trailingAnchor constant:-24],
        [stack.topAnchor constraintGreaterThanOrEqualToAnchor:safe.topAnchor constant:12],
        [stack.bottomAnchor constraintLessThanOrEqualToAnchor:safe.bottomAnchor constant:-12],
        wide
    ]];

    /* Floating controls that are only present when they are needed. */
    self.doneButton = [[D2RSlabButton alloc] initWithTitle:@"Done" size:14 height:38];
    self.doneButton.accessibilityLabel = @"Hide keyboard";
    self.doneButton.hidden = YES;
    [self.doneButton addTarget:self action:@selector(dismissKeyboard) forControlEvents:UIControlEventTouchUpInside];
    /* On the window, not the SDL view: that view slides up under the keyboard. */
    [self.window addSubview:self.doneButton];
    self.resumeButton = [[D2RSlabButton alloc] initWithTitle:@"Resume Sound" size:14 height:38];
    self.resumeButton.hidden = YES;
    self.resumeButton.translatesAutoresizingMaskIntoConstraints = NO;
    [self.resumeButton addTarget:self action:@selector(resumeAudio) forControlEvents:UIControlEventTouchUpInside];
    [view addSubview:self.resumeButton];
    [NSLayoutConstraint activateConstraints:@[
        [self.resumeButton.centerXAnchor constraintEqualToAnchor:view.safeAreaLayoutGuide.centerXAnchor],
        [self.resumeButton.topAnchor constraintEqualToAnchor:view.safeAreaLayoutGuide.topAnchor constant:8]
    ]];

    self.toastLabel = [[UILabel alloc] init];
    self.toastLabel.translatesAutoresizingMaskIntoConstraints = NO;
    self.toastLabel.font = D2RCapsFont(13);
    self.toastLabel.textColor = D2RColor(D2R_GOLD_LIT, 1);
    self.toastLabel.backgroundColor = D2RColor(D2R_INK, 0.90);
    self.toastLabel.layer.cornerRadius = 16;
    self.toastLabel.layer.masksToBounds = YES;
    self.toastLabel.layer.borderColor = D2RColor(D2R_GILT, 0.95).CGColor;
    self.toastLabel.layer.borderWidth = 1.25;
    self.toastLabel.textAlignment = NSTextAlignmentCenter;
    self.toastLabel.userInteractionEnabled = NO;
    self.toastLabel.isAccessibilityElement = NO;
    self.toastLabel.hidden = YES;
    [view addSubview:self.toastLabel];
    [NSLayoutConstraint activateConstraints:@[
        [self.toastLabel.centerXAnchor constraintEqualToAnchor:view.safeAreaLayoutGuide.centerXAnchor],
        [self.toastLabel.topAnchor constraintEqualToAnchor:view.safeAreaLayoutGuide.topAnchor constant:12],
        [self.toastLabel.heightAnchor constraintGreaterThanOrEqualToConstant:32]
    ]];

    self.presetTap = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(handlePresetTap)];
    self.presetTap.numberOfTouchesRequired = 3;
    self.presetTap.cancelsTouchesInView = NO;
    self.presetTap.delaysTouchesBegan = NO;
    [view addGestureRecognizer:self.presetTap];

    __weak D2RApplePlatformState *weakSelf = self;
    [self.observers addObject:[NSNotificationCenter.defaultCenter
        addObserverForName:UIKeyboardWillChangeFrameNotification object:nil
        queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *notification) {
            D2RApplePlatformState *s = weakSelf;
            UIWindow *window = s.window;
            if (!s || !s->live || !window) return;
            CGRect end = [notification.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue];
            CGRect local = [window convertRect:end fromView:nil];
            s->keyboardTop = CGRectGetMinY(local);
            s->keyboardOnScreen = s->keyboardTop < CGRectGetHeight(window.bounds) - 1;
            if (s->keyboardOnScreen) D2RConfigureTextFields(window.rootViewController.view);
            [s placeDone];
        }]];
    [self.observers addObject:[NSNotificationCenter.defaultCenter
        addObserverForName:UIKeyboardDidHideNotification object:nil
        queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *notification) {
            (void)notification;
            D2RApplePlatformState *s = weakSelf;
            /* Dismissed by the system (hardware keyboard attached, iPad
             * keyboard key): bring the toggle back in step. */
            if (s && s->live && s->keyboardVisible) [s dismissKeyboard];
        }]];
    [self refreshOverlay];
}
/* Show the HUD as the control layer last described it. Called for every
 * change, a moving stick included, so nothing is redrawn that did not change:
 * a view takes its item and decides for itself. */
- (void)refreshOverlay {
    UIView *view = self.window.rootViewController.view;
    BOOL shown = playing && hud.shown, stick = NO, ghost = NO, pressed = NO;
    BOOL seen[D2R_APPLE_HUD_COUNT] = {NO};
    for (int i = 0; shown && i < hud.count && i < D2R_APPLE_HUD_MAX; ++i) {
        const d2r_apple_hud_item *item = &hud.items[i];
        if (item->id <= D2R_APPLE_HUD_NONE || item->id >= D2R_APPLE_HUD_COUNT) continue;
        D2RHudView *control = controls[item->id];
        if (!control) {
            control = controls[item->id] = [[D2RHudView alloc] initWithFrame:CGRectZero];
            __weak D2RApplePlatformState *weakSelf = self;
            control.activate = ^BOOL(int which) { return [weakSelf activateControl:which]; };
            [view insertSubview:control belowSubview:self.knob];
        }
        [control show:item];
        seen[item->id] = YES;
        if (item->id == D2R_APPLE_HUD_STICK) { stick = YES; ghost = item->faint != 0; }
        else if (item->pressed && !held[item->id]) pressed = YES;
        held[item->id] = item->pressed;
    }
    for (int which = 0; which < D2R_APPLE_HUD_COUNT; ++which) {
        if (seen[which]) continue;
        controls[which].hidden = YES;
        held[which] = 0;
    }
    /* No knob while the ring rests around the game's life globe. */
    stick = stick && hud.knob_r > 0;
    self.knob.hidden = !stick;
    if (stick) {
        CGFloat alpha = ghost ? 0.7 : 1.0;
        if (self.knob.alpha != alpha) self.knob.alpha = alpha;
        CGFloat r = hud.knob_r;
        CGRect frame = CGRectMake(hud.knob_x - r, hud.knob_y - r, 2 * r, 2 * r);
        if (!CGRectEqualToRect(frame, self.knob.frame)) {
            self.knob.frame = frame;
            if (!self.knob.image) self.knob.layer.cornerRadius = r;
        }
    }
    if (pressed) [self playHapticIntensity:0.50f sharpness:0.85f duration:0.0];
    /* The keyboard is the control layer's; Done follows it. */
    keyboardVisible = shown && hud.keyboard;
    if (keyboardVisible) D2RConfigureTextFields(view);
    [self placeDone];
    /* The game image sits in a window cut out of the stone, where there is
     * stone: an upright screen, with the controls in a deck under it. */
    const d2r_apple_rect *game = &hud.layout.game;
    self.backdrop.hidden = !shown;
    [self.backdrop setBare:hud.layout.mode != D2R_APPLE_LAYOUT_DECK];
    [self.backdrop frameGame:shown ? CGRectMake(game->x, game->y, game->w, game->h) : CGRectZero];
    self.presetTap.enabled = shown;
    self.home.hidden = playing;
    self.importButton.enabled = !playing && !busy;
}
- (void)installAudio {
    AVAudioSession *session = [AVAudioSession sharedInstance];
    NSError *error = nil;
    if (![session setCategory:AVAudioSessionCategoryPlayback mode:AVAudioSessionModeDefault options:0 error:&error])
        SDL_Log("audio session category: %s", error.localizedDescription.UTF8String);
    [session setPreferredIOBufferDuration:0.005 error:nil];
    __weak D2RApplePlatformState *weakSelf = self;
    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    [self.observers addObject:[center addObserverForName:AVAudioSessionInterruptionNotification object:session
        queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *notification) {
            D2RApplePlatformState *s = weakSelf;
            if (!s || !s->live) return;
            if ([notification.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue] == AVAudioSessionInterruptionTypeBegan)
                [s pauseAudio];
            else if ([notification.userInfo[AVAudioSessionInterruptionOptionKey] unsignedIntegerValue] & AVAudioSessionInterruptionOptionShouldResume)
                [s resumeAudio];
            /* Otherwise explicit Resume audio is required. */
        }]];
    [self.observers addObject:[center addObserverForName:AVAudioSessionRouteChangeNotification object:session
        queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *notification) {
            D2RApplePlatformState *s = weakSelf;
            if (s && s->live && [notification.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue] == AVAudioSessionRouteChangeReasonOldDeviceUnavailable)
                [s pauseAudio];
        }]];
    [self.observers addObject:[center addObserverForName:AVAudioSessionMediaServicesWereResetNotification object:session
        queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *notification) {
            (void)notification;
            D2RApplePlatformState *s = weakSelf;
            if (s && s->live) {
                [[AVAudioSession sharedInstance] setCategory:AVAudioSessionCategoryPlayback mode:AVAudioSessionModeDefault options:0 error:nil];
                [s pauseAudio];
            }
        }]];
    [self resumeAudio];
}
#else
- (void)importMenu:(id)sender { (void)sender; [self beginImport]; }
- (void)presetMenu:(id)sender { (void)sender; [self handlePresetTap]; }
- (void)installDesktopShell {
    NSView *content = self.window.contentView;
    if (!content) return;
    NSView *home = [[NSView alloc] initWithFrame:content.bounds];
    home.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    home.wantsLayer = YES;
    home.layer.backgroundColor = D2RMacColor(D2R_INK, 1).CGColor;

    NSImage *iconImg = [NSImage imageNamed:@"Emblem"] ?: [NSImage imageNamed:NSImageNameApplicationIcon];
    NSImageView *emblem = [[NSImageView alloc] initWithFrame:NSMakeRect(0, 0, 128, 128)];
    emblem.image = iconImg;
    emblem.imageScaling = NSImageScaleProportionallyUpOrDown;

    NSString *name = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleDisplayName"] ?: @"D2 Recomp";
    NSTextField *title = [NSTextField labelWithString:name];
    title.font = [NSFont fontWithName:@"Copperplate-Bold" size:30] ?: [NSFont boldSystemFontOfSize:30];
    title.textColor = D2RMacColor(D2R_GOLD, 1);
    title.alignment = NSTextAlignmentCenter;

    self.statusLabel = [NSTextField wrappingLabelWithString:@"Checking game files…"];
    self.statusLabel.font = [NSFont systemFontOfSize:14 weight:NSFontWeightRegular];
    self.statusLabel.textColor = D2RMacColor(D2R_PARCHMENT, 1);
    self.statusLabel.alignment = NSTextAlignmentCenter;

    self.importButton = [NSButton buttonWithTitle:@"Import Game Folder…" target:self action:@selector(beginImport)];
    self.importButton.bezelStyle = NSBezelStyleRounded;
    self.importButton.controlSize = NSControlSizeLarge;

    NSTextField *hint = [NSTextField wrappingLabelWithString:
        @"This app contains no game data. Files stay locally inside the app container’s GameData folder."];
    hint.font = [NSFont systemFontOfSize:12 weight:NSFontWeightRegular];
    hint.textColor = D2RMacColor(D2R_FADED, 1);
    hint.alignment = NSTextAlignmentCenter;

    NSStackView *stack = [NSStackView stackViewWithViews:@[emblem, title, self.statusLabel, self.importButton, hint]];
    stack.orientation = NSUserInterfaceLayoutOrientationVertical;
    stack.alignment = NSLayoutAttributeCenterX;
    stack.spacing = 12;
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    [home addSubview:stack];
    [content addSubview:home positioned:NSWindowAbove relativeTo:nil];
    [NSLayoutConstraint activateConstraints:@[
        [emblem.widthAnchor constraintEqualToConstant:128],
        [emblem.heightAnchor constraintEqualToConstant:128],
        [stack.widthAnchor constraintLessThanOrEqualToConstant:440],
        [stack.centerXAnchor constraintEqualToAnchor:home.centerXAnchor],
        [stack.centerYAnchor constraintEqualToAnchor:home.centerYAnchor],
        [stack.leadingAnchor constraintGreaterThanOrEqualToAnchor:home.leadingAnchor constant:24],
        [stack.trailingAnchor constraintLessThanOrEqualToAnchor:home.trailingAnchor constant:-24],
    ]];
    self.home = home;

    self.toastLabel = [NSTextField labelWithString:@""];
    self.toastLabel.font = [NSFont systemFontOfSize:13 weight:NSFontWeightSemibold];
    self.toastLabel.textColor = D2RMacColor(D2R_GOLD, 1);
    self.toastLabel.alignment = NSTextAlignmentCenter;
    self.toastLabel.wantsLayer = YES;
    self.toastLabel.layer.backgroundColor = D2RMacColor(0x0D0A09, 0.85).CGColor;
    self.toastLabel.layer.cornerRadius = 10;
    self.toastLabel.layer.borderColor = D2RMacColor(D2R_GILT, 0.5).CGColor;
    self.toastLabel.layer.borderWidth = 1;
    self.toastLabel.hidden = YES;
    self.toastLabel.translatesAutoresizingMaskIntoConstraints = NO;
    [content addSubview:self.toastLabel positioned:NSWindowAbove relativeTo:nil];
    [NSLayoutConstraint activateConstraints:@[
        [self.toastLabel.centerXAnchor constraintEqualToAnchor:content.centerXAnchor],
        [self.toastLabel.topAnchor constraintEqualToAnchor:content.topAnchor constant:16],
        [self.toastLabel.heightAnchor constraintEqualToConstant:28],
    ]];
}
#endif
- (void)setSessionPlaying:(BOOL)value {
    playing = value;
#if TARGET_OS_IPHONE
    if (!playing && keyboardVisible) [self dismissKeyboard];
    [self updateIdleTimer];
    [self refreshOverlay];
#else
    self.home.hidden = playing;
    self.importItem.enabled = !playing && !busy;
    self.importButton.enabled = !playing && !busy;
    self.presetItem.enabled = playing;
#endif
}
- (void)setBackground:(BOOL)value {
    background = value;
#if TARGET_OS_IPHONE
    [self updateIdleTimer];
    if (value) {
        /* The shell lets go of everything on the way out, the keyboard
         * included; the HUD that follows shows it. */
        self.doneButton.hidden = YES;
        hapticEngineRunning = NO;
        [self.hapticEngine stopWithCompletionHandler:nil];
        [[AVAudioSession sharedInstance] setActive:NO withOptions:AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation error:nil];
    } else {
        if (!interrupted) [self resumeAudio];
        /* Files may have been added in the Files app meanwhile. */
        if (live && !playing && !busy && !sessionEnded) [self consumeURLs:@[]];
    }
#endif
}
#if TARGET_OS_IPHONE
- (void)applyHud:(const d2r_apple_hud *)value {
    hud = *value;
    [self refreshOverlay];
}
#endif
- (void)showStatus:(NSString *)message {
#if TARGET_OS_IPHONE
    self.statusLabel.text = message ?: @"";
#else
    self.statusLabel.stringValue = message ?: @"";
#endif
}
@end

/* Logs folder (Documents/Logs on iOS; Application Support/<bundle>/Logs on macOS). */
static NSURL *D2RLogsFolder(void) {
    NSFileManager *files = NSFileManager.defaultManager;
#if TARGET_OS_IPHONE
    NSURL *base = [files URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
#else
    NSURL *base = [[files URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject
        URLByAppendingPathComponent:NSBundle.mainBundle.bundleIdentifier ?: @"com.d2recomp" isDirectory:YES];
#endif
    NSURL *logs = [base URLByAppendingPathComponent:@"Logs" isDirectory:YES];
    if (!logs || ![files createDirectoryAtURL:logs withIntermediateDirectories:YES attributes:nil error:NULL])
        return nil;
    return logs;
}
void d2r_apple_platform_keep_log(void) {
    /* Only when nobody would read it: a console or a file given at launch
     * (devicectl --console, simctl --stderr) keeps what it was given. */
    struct stat err, null;
    if (fstat(STDERR_FILENO, &err) == 0 &&
        (!S_ISCHR(err.st_mode) || stat("/dev/null", &null) != 0 || err.st_rdev != null.st_rdev))
        return;
    @autoreleasepool {
        NSURL *logs = D2RLogsFolder();
        if (!logs) return;
        const char *last = [logs URLByAppendingPathComponent:@"last-run.log"].fileSystemRepresentation;
        const char *previous = [logs URLByAppendingPathComponent:@"previous-run.log"].fileSystemRepresentation;
        if (!last || !previous) return;
        rename(last, previous);
        /* A line at a time, so that a run that ends badly leaves its last words. */
        if (freopen(last, "w", stderr)) setvbuf(stderr, NULL, _IOLBF, 0);
    }
}

d2r_apple_platform *d2r_apple_platform_create(SDL_Window *window,
    const d2r_apple_platform_hooks *hooks, const char *hash, char *error, size_t capacity) {
    @autoreleasepool {
        NSString *roots = [NSBundle.mainBundle pathForResource:@"d2r_roots" ofType:@"pem"];
        if (roots.length > 0 && roots.fileSystemRepresentation)
            setenv("D2R_BUNDLE_TRUST_ROOTS", roots.fileSystemRepresentation, 0);
        D2RApplePlatformState *s = [[D2RApplePlatformState alloc] init];
        s->hooks = *hooks;
        s->live = YES;
#if TARGET_OS_IPHONE
        s->bgTask = UIBackgroundTaskInvalid;
#endif
        s.observers = [NSMutableArray array];
        s.expectedHash = hash ? [NSString stringWithUTF8String:hash] : @"";
        NSFileManager *files = NSFileManager.defaultManager;
#if TARGET_OS_IPHONE
        NSURL *root = [files URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
        s.window = (__bridge UIWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);
#else
        NSURL *root = [[files URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject
            URLByAppendingPathComponent:NSBundle.mainBundle.bundleIdentifier ?: @"com.d2recomp" isDirectory:YES];
        s.window = (__bridge NSWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
#endif
        s.gameRoot = [root URLByAppendingPathComponent:@"GameData" isDirectory:YES].path;
        s.saveRoot = [root URLByAppendingPathComponent:@"Saves" isDirectory:YES].path;
        NSError *directoryError = nil;
        BOOL ok = s.window && s.gameRoot && s.saveRoot;
        for (NSString *path in @[s.gameRoot ?: @"", s.saveRoot ?: @""])
            ok = ok && [files createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:&directoryError];
        if (!ok) {
            snprintf(error, capacity, "%s", directoryError ? directoryError.localizedDescription.UTF8String : "No native application window");
            return NULL;
        }
        if (strlcpy(s->gameRootPath, s.gameRoot.fileSystemRepresentation, sizeof s->gameRootPath) >= sizeof s->gameRootPath ||
            strlcpy(s->saveRootPath, s.saveRoot.fileSystemRepresentation, sizeof s->saveRootPath) >= sizeof s->saveRootPath) {
            snprintf(error, capacity, "Application storage path is too long");
            return NULL;
        }
        d2r_apple_platform *p = calloc(1, sizeof *p);
        if (!p) { snprintf(error, capacity, "Out of memory"); return NULL; }
        p->retained = (__bridge_retained void *)s;
#if TARGET_OS_IPHONE
        [s installControls];
        [s installAudio];
#else
        NSMenu *menu = NSApp.mainMenu;
        if (!menu) { menu = [[NSMenu alloc] initWithTitle:@""]; NSApp.mainMenu = menu; }
        NSMenuItem *parent = [[NSMenuItem alloc] initWithTitle:@"Game Files" action:NULL keyEquivalent:@""];
        NSMenu *submenu = [[NSMenu alloc] initWithTitle:@"Game Files"];
        submenu.autoenablesItems = NO;
        s.importItem = [[NSMenuItem alloc] initWithTitle:@"Import Game Folder…" action:@selector(importMenu:) keyEquivalent:@"o"];
        s.importItem.target = s;
        [submenu addItem:s.importItem]; parent.submenu = submenu; [menu addItem:parent];
        NSMenuItem *viewParent = [[NSMenuItem alloc] initWithTitle:@"View" action:NULL keyEquivalent:@""];
        NSMenu *viewMenu = [[NSMenu alloc] initWithTitle:@"View"];
        viewMenu.autoenablesItems = NO;
        s.presetItem = [[NSMenuItem alloc] initWithTitle:@"Cycle Display Preset" action:@selector(presetMenu:) keyEquivalent:@"m"];
        s.presetItem.target = s;
        s.presetItem.enabled = NO;
        [viewMenu addItem:s.presetItem]; viewParent.submenu = viewMenu; [menu addItem:viewParent];
        [s installDesktopShell];
#endif
        [s consumeURLs:@[]]; /* Validate existing sandbox data on every launch. */
        return p;
    }
}
const char *d2r_apple_platform_game_root(d2r_apple_platform *p) { D2RApplePlatformState *s = state(p); return s ? s->gameRootPath : NULL; }
const char *d2r_apple_platform_save_root(d2r_apple_platform *p) { D2RApplePlatformState *s = state(p); return s ? s->saveRootPath : NULL; }
int d2r_apple_platform_beside(d2r_apple_platform *p, const char *relative, char *out, size_t size) {
    D2RApplePlatformState *s = state(p);
    if (!s || !relative || !relative[0] || relative[0] == '/' || strstr(relative, "..") || !out || !size) return 0;
    @autoreleasepool {
        NSString *path = [s.gameRoot.stringByDeletingLastPathComponent
            stringByAppendingPathComponent:[NSString stringWithUTF8String:relative] ?: @""];
        const char *text = path.fileSystemRepresentation;
        return text && strlcpy(out, text, size) < size;
    }
}
int d2r_apple_platform_snapshot(d2r_apple_platform *p, const char *name, const unsigned char *rgba, int w, int h) {
#if TARGET_OS_IPHONE
    D2RApplePlatformState *s = state(p);
    if (!s || !s.window || !name || !name[0]) return 0;
    @autoreleasepool {
        NSFileManager *files = NSFileManager.defaultManager;
        NSURL *shots = [D2RLogsFolder() URLByAppendingPathComponent:@"shots" isDirectory:YES];
        NSString *leaf = [[NSString stringWithUTF8String:name] ?: @"" lastPathComponent].stringByDeletingPathExtension;
        if (!shots || !leaf.length) return 0;
        static BOOL emptied; /* a run's pictures replace those of the run before */
        if (!emptied) {
            [files removeItemAtURL:shots error:NULL];
            emptied = YES;
        }
        if (![files createDirectoryAtURL:shots withIntermediateDirectories:YES attributes:nil error:NULL]) return 0;
        UIWindow *window = s.window;
        UIView *root = window.rootViewController.view;
        CGRect bounds = window.bounds;
        /* Two pixels a point: enough to judge a layout by, at under half the
         * bytes of the screen's own three. */
        UIGraphicsImageRendererFormat *format = [UIGraphicsImageRendererFormat preferredFormat];
        format.scale = 2;
        format.opaque = YES;
        UIGraphicsImageRenderer *renderer = [[UIGraphicsImageRenderer alloc] initWithSize:bounds.size format:format];
        int saved = 0;
        NSData *seen = [renderer JPEGDataWithCompressionQuality:0.85
                                                        actions:^(UIGraphicsImageRendererContext *context) {
            (void)context;
            [window drawViewHierarchyInRect:bounds afterScreenUpdates:YES];
        }];
        saved += seen && [seen writeToURL:[shots URLByAppendingPathComponent:[leaf stringByAppendingPathExtension:@"jpg"]]
                               atomically:YES];
        CGImageRef picture = NULL;
        if (rgba && w > 0 && h > 0) {
            CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
            CFDataRef bytes = CFDataCreate(NULL, rgba, (CFIndex)w * (CFIndex)h * 4);
            CGDataProviderRef provider = bytes ? CGDataProviderCreateWithCFData(bytes) : NULL;
            if (provider && space)
                picture = CGImageCreate((size_t)w, (size_t)h, 8, 32, (size_t)w * 4, space,
                                        (CGBitmapInfo)kCGImageAlphaNoneSkipLast, provider, NULL, false,
                                        kCGRenderingIntentDefault);
            if (provider) CGDataProviderRelease(provider);
            if (bytes) CFRelease(bytes);
            if (space) CGColorSpaceRelease(space);
        }
        if (picture && root) {
            NSData *composed = [renderer JPEGDataWithCompressionQuality:0.85
                                                                actions:^(UIGraphicsImageRendererContext *context) {
                CGContextRef cg = context.CGContext;
                [[UIColor blackColor] setFill];
                UIRectFill(bounds);
                [[UIImage imageWithCGImage:picture] drawInRect:bounds];
                /* The views on the picture, back to front, each where it is. */
                for (UIView *view in root.subviews) {
                    if (view.hidden || view.alpha <= 0) continue;
                    CGRect frame = [root convertRect:view.frame toView:window];
                    CGContextSaveGState(cg);
                    CGContextTranslateCTM(cg, frame.origin.x, frame.origin.y);
                    CGContextSetAlpha(cg, view.alpha);
                    [view.layer renderInContext:cg];
                    CGContextRestoreGState(cg);
                }
            }];
            NSString *file = [[leaf stringByAppendingString:@"-composed"] stringByAppendingPathExtension:@"jpg"];
            saved += composed && [composed writeToURL:[shots URLByAppendingPathComponent:file] atomically:YES];
        }
        if (picture) CGImageRelease(picture);
        return saved > 0;
    }
#else
    (void)p; (void)name; (void)rgba; (void)w; (void)h;
    return 0;
#endif
}
void d2r_apple_platform_import(d2r_apple_platform *p) { [state(p) beginImport]; }
void d2r_apple_platform_set_playing(d2r_apple_platform *p, int playing) { [state(p) setSessionPlaying:!!playing]; }
void d2r_apple_platform_set_session_ended(d2r_apple_platform *p, int ended) {
    D2RApplePlatformState *s = state(p);
    if (s) s->sessionEnded = ended != 0;
}
void d2r_apple_platform_background(d2r_apple_platform *p, int background) { [state(p) setBackground:!!background]; }
void d2r_apple_platform_begin_background_task(d2r_apple_platform *p) {
#if TARGET_OS_IPHONE
    [state(p) beginBackgroundTask];
#else
    (void)p;
#endif
}
void d2r_apple_platform_end_background_task(d2r_apple_platform *p) {
#if TARGET_OS_IPHONE
    [state(p) endBackgroundTask];
#else
    (void)p;
#endif
}
int d2r_apple_platform_hud(d2r_apple_platform *p, const d2r_apple_hud *hud) {
#if TARGET_OS_IPHONE
    if (!p || !hud) return 0;
    [state(p) applyHud:hud];
    return 1;
#else
    (void)p; (void)hud;
    return 0; /* no native overlay: the shell draws the controls when it is asked for them */
#endif
}
void d2r_apple_platform_status(d2r_apple_platform *p, const char *message) {
    @autoreleasepool { [state(p) showStatus:message ? [NSString stringWithUTF8String:message] ?: @"" : @""]; }
}
void d2r_apple_platform_game_feedback(d2r_apple_platform *p, const d2r_game_snapshot *snap) {
#if TARGET_OS_IPHONE
    D2RApplePlatformState *s = state(p);
    if (!s || !s->live) return;
    if (!snap || !snap->in_game) {
        s->hasPrevSnap = NO;
        return;
    }
    uint64_t nowMs = (uint64_t)(CACurrentMediaTime() * 1000.0);
    uint32_t mode = snap->hero.mode;
    uint16_t level = snap->level;
    uint64_t uiBits = snap->ui;
    if (!s->hasPrevSnap) {
        s->prevHeroMode = mode;
        s->prevLevel = level;
        s->prevUiBits = uiBits;
        s->hasPrevSnap = YES;
        return;
    }
    if (mode == 4u && s->prevHeroMode != 4u) {
        if (nowMs - s->lastHitHapticMs >= 180u) {
            [s playHapticIntensity:0.85f sharpness:0.30f duration:0.0];
            s->lastHitHapticMs = nowMs;
        }
    } else if (mode >= 7u && mode <= 16u && !(s->prevHeroMode >= 7u && s->prevHeroMode <= 16u)) {
        if (nowMs - s->lastAttackHapticMs >= 140u) {
            [s playHapticIntensity:0.42f sharpness:0.55f duration:0.0];
            s->lastAttackHapticMs = nowMs;
        }
    } else if ((mode == 0u || mode == 17u) && !(s->prevHeroMode == 0u || s->prevHeroMode == 17u)) {
        [s playHapticIntensity:0.95f sharpness:0.15f duration:0.25];
    }

    uint64_t levelUpMask = D2R_GAME_UI_BIT(D2R_GAME_UI_NEW_STATS) | D2R_GAME_UI_BIT(D2R_GAME_UI_NEW_SKILL);
    if (level != 0u && s->prevLevel == level &&
        (uiBits & levelUpMask) != 0 && (s->prevUiBits & levelUpMask) == 0) {
        [s playHapticIntensity:0.65f sharpness:0.75f duration:0.0];
        __weak D2RApplePlatformState *weakSelf = s;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.09 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            D2RApplePlatformState *st = weakSelf;
            if (st && st->live) [st playHapticIntensity:0.85f sharpness:0.90f duration:0.0];
        });
    } else if (level != 0u && s->prevLevel != 0u && level != s->prevLevel) {
        if (nowMs - s->lastTransitionHapticMs >= 300u) {
            [s playHapticIntensity:0.38f sharpness:0.80f duration:0.16];
            s->lastTransitionHapticMs = nowMs;
        }
    }

    s->prevHeroMode = mode;
    s->prevLevel = level;
    s->prevUiBits = uiBits;
#else
    (void)p; (void)snap;
#endif
}
void d2r_apple_platform_set_haptics_enabled(d2r_apple_platform *p, int enabled) {
#if TARGET_OS_IPHONE
    D2RApplePlatformState *s = state(p);
    if (s) s->hapticsEnabled = enabled != 0;
#else
    (void)p; (void)enabled;
#endif
}
void d2r_apple_platform_toast(d2r_apple_platform *p, const char *message) {
    @autoreleasepool {
        [state(p) showToast:message ? [NSString stringWithUTF8String:message] ?: @"" : @""];
    }
}
int d2r_apple_platform_saved_preset(d2r_apple_platform *p, char *out, size_t capacity) {
    (void)p;
    if (!out || capacity == 0) return 0;
    @autoreleasepool {
        NSString *saved = [[NSUserDefaults standardUserDefaults] stringForKey:@"d2r_metal_preset"];
        const char *utf8 = saved.UTF8String;
        if (!utf8 || !utf8[0]) return 0;
        return strlcpy(out, utf8, capacity) < capacity;
    }
}
#if TARGET_OS_IPHONE
static void D2RInvalidatePointerInteractions(UIView *view) API_AVAILABLE(ios(13.4)) {
    if (!view) return;
    for (id<UIInteraction> interaction in view.interactions) {
        if ([interaction isKindOfClass:[UIPointerInteraction class]])
            [(UIPointerInteraction *)interaction invalidate];
    }
    for (UIView *sub in view.subviews)
        D2RInvalidatePointerInteractions(sub);
}
#endif
void d2r_apple_platform_refresh_pointer(d2r_apple_platform *p) {
#if TARGET_OS_IPHONE
    @autoreleasepool {
        D2RApplePlatformState *s = state(p);
        UIView *view = s ? s.window.rootViewController.view : nil;
        if (!view) return;
        if (@available(iOS 13.4, *))
            D2RInvalidatePointerInteractions(view);
    }
#else
    (void)p;
#endif
}
void d2r_apple_platform_destroy(d2r_apple_platform *p) {
    if (!p) return;
    D2RApplePlatformState *s = (__bridge_transfer D2RApplePlatformState *)p->retained;
    s->live = NO;
    for (id observer in s.observers) [NSNotificationCenter.defaultCenter removeObserver:observer];
#if TARGET_OS_IPHONE
    UIApplication.sharedApplication.idleTimerDisabled = NO;
    [s endBackgroundTask];
    s->hapticEngineRunning = NO;
    [s.hapticEngine stopWithCompletionHandler:nil];
    s.hapticEngine = nil;
    if (s.presetTap) {
        [s.presetTap.view removeGestureRecognizer:s.presetTap];
        s.presetTap = nil;
    }
    [s.toastLabel removeFromSuperview];
    s.picker.delegate = nil;
    [s.picker dismissViewControllerAnimated:NO completion:nil];
    for (int which = 0; which < D2R_APPLE_HUD_COUNT; ++which) {
        s->controls[which].activate = nil;
        [s->controls[which] removeFromSuperview];
        s->controls[which] = nil;
    }
    [s.knob removeFromSuperview];
    [s.backdrop removeFromSuperview];
    [s.home removeFromSuperview];
    [s.doneButton removeFromSuperview];
    [s.resumeButton removeFromSuperview];
#else
    s.importItem.target = nil;
    [s.importItem.menu removeItem:s.importItem];
    s.presetItem.target = nil;
    [s.presetItem.menu removeItem:s.presetItem];
    [s.home removeFromSuperview];
    [s.toastLabel removeFromSuperview];
#endif
    free(p);
    /* An in-flight file copy retains s until its worker finishes. Its queued
     * completion checks live before dereferencing the former app hooks. */
}
