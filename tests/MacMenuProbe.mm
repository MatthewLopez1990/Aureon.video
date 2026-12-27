#include "Checks.hpp"
#import <AppKit/AppKit.h>
#include <QQuickWindow>

void verifyMacChrome(QQuickWindow* window) {
    check(window != nullptr, "Main window exists for macOS chrome check");
    auto* view = reinterpret_cast<NSView*>(window->winId());
    auto* nsWindow = view ? view.window : nil;
    check(nsWindow != nil, "Native NSWindow is attached");
    check((nsWindow.styleMask & NSWindowStyleMaskFullSizeContentView) != 0,
          "Main window blends content under the macOS titlebar");
    check(nsWindow.titlebarAppearsTransparent == YES &&
              nsWindow.titleVisibility == NSWindowTitleHidden,
          "Main window uses a seamless transparent titlebar without a separate title band");
    if (@available(macOS 11.0, *))
        check(nsWindow.titlebarSeparatorStyle == NSTitlebarSeparatorStyleNone,
              "No hard separator line below the macOS titlebar");
    check(window->property("macUnifiedTitlebar").toBool(),
          "QML window exposes macUnifiedTitlebar state");
    check(window->property("macTrafficLightWidth").toDouble() >= 68.0,
          "QML window reserves horizontal clearance for macOS traffic lights");
}

void verifyMacMenu() {
    auto* menu = NSApp.mainMenu.itemArray.firstObject.submenu;
    int commands = 0;
    for (NSMenuItem* item in menu.itemArray)
        if (!item.hidden && !item.isSeparatorItem)
            ++commands;
    check(commands == 5 && [menu itemWithTitle:@"About Aureon.video"] &&
              [menu itemWithTitle:@"Check for Updates…"] &&
              [[menu itemWithTitle:@"Connections…"].keyEquivalent isEqualToString:@","] &&
              [menu itemWithTitle:@"Services & Visibility"].submenu.numberOfItems >= 3,
          "Compact app menu includes About, account settings and updates");
    check([menu indexOfItemWithTarget:nil andAction:@selector(terminate:)] != -1,
          "macOS retains its standard Quit action");
}
void verifyWindowMenu() {
    // Cocoa only installs the window-specific menubar while its window has focus.
    // A background test still checks the QML window menu and invokes real app-menu actions.
    if (NSApp.active && NSApp.keyWindow)
        check([NSApp.mainMenu itemWithTitle:@"Window"] != nil, "Window is a separate native menu");
}
void pressMacConnections() {
    // Dispatch through this process's own menu, even on a headless test host.
    auto* event = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                   location:NSZeroPoint
                              modifierFlags:NSEventModifierFlagCommand
                                  timestamp:0
                               windowNumber:NSApp.keyWindow.windowNumber
                                    context:nil
                                 characters:@","
                charactersIgnoringModifiers:@","
                                  isARepeat:NO
                                    keyCode:43];
    check([NSApp.mainMenu performKeyEquivalent:event], "Command-comma opens Connections");
}
void chooseMacItem(const char* item) {
    auto* menu = NSApp.mainMenu.itemArray.firstObject.submenu;
    NSInteger index = [menu indexOfItemWithTitle:[NSString stringWithUTF8String:item]];
    check(index >= 0, "Native application action exists");
    [menu update];
    check([menu itemAtIndex:index].enabled, "Native command is available");
    [menu performActionForItemAtIndex:index];
}
