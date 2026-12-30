/*
 * Copyright (c) 2020 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef OHOS_BUNDLE_SELF_INFO_H
#define OHOS_BUNDLE_SELF_INFO_H

#include "bundle_info.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
/* Native SDK queries have a narrower permission and flag contract than legacy framework queries. */
uint8_t GetNativeBundleInfo(const char *bundleName, BundleInfo *info);

/* Returns the calling application's bundle name, or NULL. The caller releases it with free(). */
char *CopyBmsCallingBundleName(void);
#endif

#ifdef __LITEOS_M__
/* The snapshot owns its data. Release it with ClearBundleInfo(). */
uint8_t GetSliteBundleSnapshot(const char *bundleName, BundleInfo *bundleInfo);
bool SubmitSliteBundleOperation(const char *target, bool uninstall, bool keepData,
    void (*callback)(uint8_t, const void *));
#endif

#ifdef __cplusplus
}
#endif
#endif // OHOS_BUNDLE_SELF_INFO_H
