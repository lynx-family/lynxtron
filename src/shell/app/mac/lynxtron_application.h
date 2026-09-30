// Copyright (c) 2013 GitHub, Inc.
// Use of this source code is governed by the MIT license that can be
// found in the LICENSE file.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_APP_MAC_LYNXTRON_APPLICATION_H_
#define LYNXTRON_SHELL_APP_MAC_LYNXTRON_APPLICATION_H_

#import <AVFoundation/AVFoundation.h>
#include <CoreFoundation/CoreFoundation.h>
#import <LocalAuthentication/LocalAuthentication.h>

#include "base/apple/scoped_cftyperef.h"
#include "base/functional/callback.h"
#include "base/mac/scoped_sending_event.h"
#include "base/timer/timer.h"

typedef NS_ENUM(NSInteger, LynxtronApplicationMenuState) {
  LynxtronApplicationMenuStateUnset = 0,
  LynxtronApplicationMenuStateDefaultInstalled,
  LynxtronApplicationMenuStateAppControlled,
};

@interface LynxtronApplication : NSApplication <CrAppProtocol,
                                                CrAppControlProtocol,
                                                NSUserActivityDelegate> {
 @private
  BOOL handlingSendEvent_;
  NSUserActivity* __strong currentActivity_;
  NSCondition* handoffLock_;
  BOOL updateReceived_;
  BOOL userStoppedShutdown_;
  BOOL installingApplicationMenu_;
  LynxtronApplicationMenuState applicationMenuState_;
  base::OneShotTimer deferredDefaultMenuTimer_;
  base::apple::ScopedCFTypeRef<CFRunLoopObserverRef>
      deferredDefaultMenuIdleObserver_;
  base::RepeatingCallback<bool()> shouldShutdown_;
}

+ (LynxtronApplication*)sharedApplication;

// Marks the application menu as explicitly controlled by
// Menu.setApplicationMenu and cancels any pending deferred default menu
// installation.
- (void)markApplicationMenuControlled;

// Schedules a deferred minimal default menu if the application has not
// explicitly installed or cleared one via Menu.setApplicationMenu.
- (void)scheduleDeferredDefaultMenu;

// Installs only menus explicitly supplied through Menu.setApplicationMenu.
// Passing nil clears menu items and standard menu registrations.
- (void)installLynxtronApplicationMenu:(NSMenu*)menu;

- (void)setShutdownHandler:(base::RepeatingCallback<bool()>)handler;
- (void)registerURLHandler;

// Called when macOS itself is shutting down.
- (void)willPowerOff:(NSNotification*)notify;

// CrAppProtocol:
- (BOOL)isHandlingSendEvent;

// CrAppControlProtocol:
- (void)setHandlingSendEvent:(BOOL)handlingSendEvent;

- (NSUserActivity*)getCurrentActivity;
- (void)setCurrentActivity:(NSString*)type
              withUserInfo:(NSDictionary*)userInfo
            withWebpageURL:(NSURL*)webpageURL;
- (void)invalidateCurrentActivity;
- (void)resignCurrentActivity;
- (void)updateCurrentActivity:(NSString*)type
                 withUserInfo:(NSDictionary*)userInfo;

@end

#endif  // LYNXTRON_SHELL_APP_MAC_LYNXTRON_APPLICATION_H_
