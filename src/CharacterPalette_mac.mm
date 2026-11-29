#include "CharacterPalette.h"
#import <AppKit/AppKit.h>

namespace halftrack
{
void showMacCharacterPalette()
{
    [[NSApplication sharedApplication] orderFrontCharacterPalette:nil];
}
}
