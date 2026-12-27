#import <AppKit/AppKit.h>

#include <QEvent>
#include <QGuiApplication>
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>

// AppKit does not retain menu targets. The custom commands retain one shared
// dispatcher, which only observes the QML window and never owns the editor.
@interface AureonMenuActions : NSObject <NSMenuItemValidation> {
  @public
    QPointer<QQuickWindow> window;
}
@end

@implementation AureonMenuActions
- (BOOL)validateMenuItem:(NSMenuItem*)sender {
    Q_UNUSED(sender);
    return window && window->property("appMenuReady").toBool();
}
- (void)perform:(NSMenuItem*)sender {
    if (window)
        QMetaObject::invokeMethod(window, sender.identifier.UTF8String, Qt::QueuedConnection);
}
@end

namespace aureon::desktop {
namespace {
void applyWindowChrome(QQuickWindow* window, bool unifiedToolbar) {
    if (!window || QGuiApplication::platformName() != "cocoa")
        return;
    auto* view = (__bridge NSView*)(reinterpret_cast<void*>(window->winId()));
    NSWindow* nsWindow = view ? view.window : nil;
    if (!nsWindow)
        return;
    nsWindow.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    nsWindow.styleMask |= NSWindowStyleMaskFullSizeContentView;
    nsWindow.titlebarAppearsTransparent = YES;
    nsWindow.titleVisibility = NSWindowTitleHidden;
    if (@available(macOS 11.0, *))
        nsWindow.titlebarSeparatorStyle = NSTitlebarSeparatorStyleNone;
    nsWindow.backgroundColor = [NSColor colorWithSRGBRed:9.0 / 255.0
                                                   green:10.0 / 255.0
                                                    blue:12.0 / 255.0
                                                   alpha:1.0];
    nsWindow.movableByWindowBackground = NO;
    if (unifiedToolbar) {
        if (!nsWindow.toolbar) {
            auto* toolbar = [[NSToolbar alloc] initWithIdentifier:@"AureonUnifiedTitlebar"];
            toolbar.allowsUserCustomization = NO;
            toolbar.displayMode = NSToolbarDisplayModeIconOnly;
            nsWindow.toolbar = toolbar;
        }
        if (@available(macOS 11.0, *))
            nsWindow.toolbarStyle = NSWindowToolbarStyleUnified;
    }
    double inset = unifiedToolbar ? 84.0 : 74.0;
    if (NSButton* zoom = [nsWindow standardWindowButton:NSWindowZoomButton]) {
        const NSRect frameInWindow = [zoom convertRect:zoom.bounds toView:nil];
        const double rightEdge = NSMaxX(frameInWindow);
        if (rightEdge > 40.0 && rightEdge < 140.0)
            inset = rightEdge + 14.0;
    }
    window->setProperty("macTrafficLightWidth", inset);
    window->setProperty("macUnifiedTitlebar", true);
}

class MacChromeFilter final : public QObject {
  public:
    explicit MacChromeFilter(QObject* parent = nullptr) : QObject(parent) {}
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Show || event->type() == QEvent::Expose) {
            if (auto* win = qobject_cast<QQuickWindow*>(watched)) {
                if (win->objectName().startsWith("floating-") &&
                    !win->property("macUnifiedTitlebar").toBool())
                    applyWindowChrome(win, false);
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

void ensureChromeFilter() {
    static bool installed = false;
    if (!installed && qGuiApp) {
        installed = true;
        qGuiApp->installEventFilter(new MacChromeFilter(qGuiApp));
    }
}

void configureMenu(QQuickWindow* window) {
    NSMenu* application = NSApp.mainMenu.itemArray.firstObject.submenu;
    if (!application)
        return;
    auto actions = [[AureonMenuActions alloc] init];
    actions->window = window;
    if ([application itemWithTitle:@"Check for Updates…"]) {
        for (NSMenuItem* item in application.itemArray)
            if ([item.representedObject isKindOfClass:[AureonMenuActions class]]) {
                item.target = actions;
                item.representedObject = actions;
            }
        return;
    }
    auto* system = [[NSMenu alloc] initWithTitle:@"Services & Visibility"];
    for (NSMenuItem* item in application.itemArray) {
        // Leave Qt's hidden merge targets in place when the active window changes.
        // AppKit otherwise reserves Command-comma for Qt’s hidden Settings item.
        if (item.hidden && [item.keyEquivalent isEqualToString:@","])
            item.keyEquivalent = @"";
        if (item.isSeparatorItem)
            item.hidden = YES;
        if ((item.submenu && item.submenu == NSApp.servicesMenu) || item.action == @selector(hide:) ||
            item.action == @selector(hideOtherApplications:) ||
            item.action == @selector(unhideAllApplications:)) {
            [application removeItem:item];
            [system addItem:item];
        }
    }
    auto add = [&](NSString* title, NSString* name, NSString* key, NSString* tip, NSInteger index) {
        auto* item = [application insertItemWithTitle:title
                                               action:@selector(perform:)
                                        keyEquivalent:key
                                              atIndex:index];
        item.target = actions;
        item.representedObject = actions;
        item.identifier = name;
        item.keyEquivalent = key;
        item.toolTip = tip;
    };
    add(@"About Aureon.video", @"nativeAbout", @"", @"See the installed version and licenses.", 0);
    add(@"Check for Updates…", @"nativeUpdates", @"", @"Check GitHub for a newer release.", 1);
    add(@"Connections…", @"nativeConnections", @",", @"Manage accounts, models and project spending.",
        2);
    if (system.numberOfItems) {
        [application insertItem:[NSMenuItem separatorItem] atIndex:3];
        auto* item = [application insertItemWithTitle:system.title
                                               action:nil
                                        keyEquivalent:@""
                                              atIndex:4];
        item.submenu = system;
        [application insertItem:[NSMenuItem separatorItem] atIndex:5];
    }
}
} // namespace

void installMacWindowChrome(QQuickWindow* window, bool unifiedToolbar) {
    if (!window || QGuiApplication::platformName() != "cocoa")
        return;
    ensureChromeFilter();
    applyWindowChrome(window, unifiedToolbar);
    QPointer<QQuickWindow> guarded(window);
    QTimer::singleShot(0, window, [guarded, unifiedToolbar] {
        if (guarded)
            applyWindowChrome(guarded, unifiedToolbar);
    });
}

void installMacMenu(QQuickWindow* window) {
    if (window && QGuiApplication::platformName() == "cocoa") {
        installMacWindowChrome(window, true);
        QPointer<QQuickWindow> guarded(window);
        QTimer::singleShot(0, window, [guarded] {
            if (guarded)
                configureMenu(guarded);
        });
    }
}
} // namespace aureon::desktop
