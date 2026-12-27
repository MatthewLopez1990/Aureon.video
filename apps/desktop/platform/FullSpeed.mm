#include "apps/desktop/SelfUpdate.hpp"
#import <Foundation/Foundation.h>

namespace aureon::desktop {
std::shared_ptr<void> fullSpeed(const QString& reason) {
    auto* info = NSProcessInfo.processInfo;
    id activity = [info beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep
                                          reason:reason.toNSString()];
    return {(void*)CFBridgingRetain(activity), [](void* held) {
                [NSProcessInfo.processInfo endActivity:CFBridgingRelease(held)];
            }};
}
} // namespace aureon::desktop
