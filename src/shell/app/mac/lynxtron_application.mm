// Copyright (c) 2013 GitHub, Inc.
// Use of this source code is governed by the MIT license that can be
// found in the LICENSE file.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#import "shell/app/mac/lynxtron_application.h"

#include <limits>
#include <memory>
#include <string>
#include <utility>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/observer_list.h"
#include "base/strings/sys_string_conversions.h"
#include "base/time/time.h"
#include "shell/app/application.h"
#include "shell/app/mac/dict_util.h"
#import "shell/app/mac/lynxtron_application_delegate.h"

@interface LynxtronApplication ()
- (void)cancelDeferredDefaultMenu;
- (void)installDefaultApplicationMenuIfUnset;
- (void)scheduleDeferredDefaultMenuOnIdle;
@end

namespace {

// Delay installing the minimal fallback macOS menu until after initial startup
// work settles, then wait for the main run loop to become idle in
// kCFRunLoopDefaultMode (NSDefaultRunLoopMode). sendEvent: still installs it
// immediately on Command shortcuts.
constexpr base::TimeDelta kDeferredDefaultMenuDelay = base::Seconds(1);

void DeferredDefaultMenuIdleCallback(CFRunLoopObserverRef observer,
                                     CFRunLoopActivity activity,
                                     void* info) {
  [[LynxtronApplication sharedApplication]
      installDefaultApplicationMenuIfUnset];
}

NSMenu* BuildDefaultApplicationMenu() {
  NSMenu* main_menu = [[NSMenu alloc] initWithTitle:@"Main Menu"];
  NSString* app_name =
      base::SysUTF8ToNSString(lynxtron::Application::Get()->GetName());
  if (app_name.length == 0) {
    app_name = [[NSProcessInfo processInfo] processName] ?: @"";
  }

  NSMenuItem* app_menu_item = [[NSMenuItem alloc] initWithTitle:app_name
                                                         action:nil
                                                  keyEquivalent:@""];
  NSMenu* app_menu = [[NSMenu alloc] initWithTitle:app_name];
  NSMenuItem* quit_item =
      [[NSMenuItem alloc] initWithTitle:@"Quit"
                                 action:@selector(terminate:)
                          keyEquivalent:@"q"];
  quit_item.keyEquivalentModifierMask = NSEventModifierFlagCommand;
  [app_menu addItem:quit_item];
  app_menu_item.submenu = app_menu;
  [main_menu addItem:app_menu_item];
  return main_menu;
}

}  // namespace

@implementation LynxtronApplication

+ (LynxtronApplication*)sharedApplication {
  return (LynxtronApplication*)[super sharedApplication];
}

- (void)setMainMenu:(NSMenu*)menu {
  // AppKit calls this during finishLaunching to install its fallback menu.
  // Leave menu creation and its initialization cost under Lynxtron/app control.
  if (!installingApplicationMenu_) {
    return;
  }
  [super setMainMenu:menu];
}

- (void)cancelDeferredDefaultMenu {
  deferredDefaultMenuTimer_.Stop();
  if (deferredDefaultMenuIdleObserver_) {
    CFRunLoopObserverInvalidate(deferredDefaultMenuIdleObserver_.get());
    deferredDefaultMenuIdleObserver_.reset();
  }
}

- (void)markApplicationMenuControlled {
  applicationMenuState_ = LynxtronApplicationMenuStateAppControlled;
  [self cancelDeferredDefaultMenu];
}

- (void)installDefaultApplicationMenuIfUnset {
  [self cancelDeferredDefaultMenu];
  if (applicationMenuState_ != LynxtronApplicationMenuStateUnset) {
    return;
  }
  applicationMenuState_ = LynxtronApplicationMenuStateDefaultInstalled;
  base::AutoReset<BOOL> installing(&installingApplicationMenu_, YES);
  [super setMainMenu:BuildDefaultApplicationMenu()];
}

- (void)scheduleDeferredDefaultMenuOnIdle {
  if (applicationMenuState_ != LynxtronApplicationMenuStateUnset ||
      deferredDefaultMenuIdleObserver_) {
    return;
  }
  // Use the highest order so Core Animation / AppKit BeforeWaiting observers
  // commit first, and attach only to kCFRunLoopDefaultMode
  // (NSDefaultRunLoopMode) so tracking/modal loops are not interrupted.
  base::apple::ScopedCFTypeRef<CFRunLoopObserverRef> observer(
      CFRunLoopObserverCreate(kCFAllocatorDefault, kCFRunLoopBeforeWaiting,
                              /*repeats=*/false,
                              std::numeric_limits<CFIndex>::max(),
                              &DeferredDefaultMenuIdleCallback, nullptr));
  if (!observer) {
    [self installDefaultApplicationMenuIfUnset];
    return;
  }
  deferredDefaultMenuIdleObserver_ = std::move(observer);
  CFRunLoopAddObserver(CFRunLoopGetMain(),
                       deferredDefaultMenuIdleObserver_.get(),
                       kCFRunLoopDefaultMode);
}

- (void)scheduleDeferredDefaultMenu {
  if (applicationMenuState_ != LynxtronApplicationMenuStateUnset ||
      deferredDefaultMenuTimer_.IsRunning() ||
      deferredDefaultMenuIdleObserver_) {
    return;
  }
  deferredDefaultMenuTimer_.Start(FROM_HERE, kDeferredDefaultMenuDelay,
                                  base::BindOnce([] {
                                    [[LynxtronApplication sharedApplication]
                                        scheduleDeferredDefaultMenuOnIdle];
                                  }));
}

- (void)installLynxtronApplicationMenu:(NSMenu*)menu {
  if (!menu) {
    // Keep an installed menu-bar root alive. Setting it to nil makes AppKit
    // create a fallback menu, defeating the application's request to clear it.
    if (NSMenu* main_menu = [self mainMenu]) {
      [main_menu setDelegate:nil];
      [main_menu removeAllItems];
    }
    // Always clear standard menu registrations even if mainMenu is still nil:
    // LynxtronMenuController registers services/window/help submenus eagerly
    // when constructed before a queued install runs.
    if ([self windowsMenu]) {
      [self setWindowsMenu:nil];
    }
    if ([self servicesMenu]) {
      [self setServicesMenu:nil];
    }
    if ([self helpMenu]) {
      [self setHelpMenu:nil];
    }
    return;
  }
  // AppKit makes nested assignments while initializing the first menu bar.
  base::AutoReset<BOOL> installing(&installingApplicationMenu_, YES);
  [super setMainMenu:menu];
}

- (void)willPowerOff:(NSNotification*)notify {
  userStoppedShutdown_ = shouldShutdown_ && !shouldShutdown_.Run();
}

- (void)terminate:(id)sender {
  // User will call Quit later.
  if (userStoppedShutdown_) {
    return;
  }

  // We simply try to close the browser, which in turn will try to close the
  // windows. Termination can proceed if all windows are closed or window close
  // can be cancelled which will abort termination.
  lynxtron::Application::Get()->Quit();
}

- (void)setShutdownHandler:(base::RepeatingCallback<bool()>)handler {
  shouldShutdown_ = std::move(handler);
}

- (BOOL)isHandlingSendEvent {
  return handlingSendEvent_;
}

- (void)sendEvent:(NSEvent*)event {
  if (applicationMenuState_ == LynxtronApplicationMenuStateUnset &&
      event.type == NSEventTypeKeyDown &&
      (event.modifierFlags & NSEventModifierFlagCommand) != 0) {
    [self installDefaultApplicationMenuIfUnset];
  }
  base::AutoReset<BOOL> scoper(&handlingSendEvent_, YES);
  [super sendEvent:event];
}

- (void)setHandlingSendEvent:(BOOL)handlingSendEvent {
  handlingSendEvent_ = handlingSendEvent;
}

- (void)setCurrentActivity:(NSString*)type
              withUserInfo:(NSDictionary*)userInfo
            withWebpageURL:(NSURL*)webpageURL {
  currentActivity_ = [[NSUserActivity alloc] initWithActivityType:type];
  [currentActivity_ setUserInfo:userInfo];
  [currentActivity_ setWebpageURL:webpageURL];
  [currentActivity_ setDelegate:self];
  [currentActivity_ becomeCurrent];
  [currentActivity_ setNeedsSave:YES];
}

- (NSUserActivity*)getCurrentActivity {
  return currentActivity_;
}

- (void)invalidateCurrentActivity {
  if (currentActivity_) {
    [currentActivity_ invalidate];
    currentActivity_ = nil;
  }
}

- (void)resignCurrentActivity {
  if (currentActivity_) {
    [currentActivity_ resignCurrent];
  }
}

- (void)updateCurrentActivity:(NSString*)type
                 withUserInfo:(NSDictionary*)userInfo {
  if (currentActivity_) {
    [currentActivity_ addUserInfoEntriesFromDictionary:userInfo];
  }

  [handoffLock_ lock];
  updateReceived_ = YES;
  [handoffLock_ signal];
  [handoffLock_ unlock];
}

- (void)userActivityWillSave:(NSUserActivity*)userActivity {
  __block BOOL shouldWait = NO;

  if (shouldWait) {
    [handoffLock_ lock];
    updateReceived_ = NO;
    while (!updateReceived_) {
      BOOL isSignaled =
          [handoffLock_ waitUntilDate:[NSDate dateWithTimeIntervalSinceNow:1]];
      if (!isSignaled) {
        break;
      }
    }
    [handoffLock_ unlock];
  }

  [userActivity setNeedsSave:YES];
}

- (void)userActivityWasContinued:(NSUserActivity*)userActivity {
  [userActivity setNeedsSave:YES];
}

- (void)registerURLHandler {
  [[NSAppleEventManager sharedAppleEventManager]
      setEventHandler:self
          andSelector:@selector(handleURLEvent:withReplyEvent:)
        forEventClass:kInternetEventClass
           andEventID:kAEGetURL];

  handoffLock_ = [NSCondition new];
}

- (void)handleURLEvent:(NSAppleEventDescriptor*)event
        withReplyEvent:(NSAppleEventDescriptor*)replyEvent {
  NSString* url =
      [[event paramDescriptorForKeyword:keyDirectObject] stringValue];
  lynxtron::Application::Get()->OpenURL(base::SysNSStringToUTF8(url));
}

- (void)accessibilitySetValue:(id)value forAttribute:(NSString*)attribute {
  // Undocumented attribute that screen reader related functionality
  // sets when running.

  return [super accessibilitySetValue:value forAttribute:attribute];
}

- (void)orderFrontStandardAboutPanel:(id)sender {
  lynxtron::Application::Get()->ShowAboutPanel();
}

@end
