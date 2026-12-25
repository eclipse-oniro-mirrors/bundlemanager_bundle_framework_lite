/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

#include "oh_bundle.h"
#include "oh_bundle_errors.h"
#include "bundle_manager.h"
#include "bundle_self_info.h"
#include "bundle_info.h"

#include <cstdlib>
#include <cstring>

namespace {

// Helper: duplicate a C string via malloc (caller frees).
static char *CloneString(const char *src)
{
    if (src == nullptr) {
        return nullptr;
    }
    size_t len = std::strlen(src);
    char *dst = static_cast<char *>(malloc(len + 1));
    if (dst == nullptr) {
        return nullptr;
    }
    if (len > 0) {
        (void)memcpy(dst, src, len + 1);
    } else {
        dst[0] = '\0';
    }
    return dst;
}

// Helper: free a malloc'd string and null the pointer.
static void FreeString(char **ptr)
{
    if (ptr != nullptr && *ptr != nullptr) {
        free(*ptr);
        *ptr = nullptr;
    }
}

// Helper: copy relevant fields from the internal BundleInfo to the public
// OH_BundleInfo. Strings are cloned so the caller can independently free
// the internal BundleInfo via ClearBundleInfo().
static bool CopyBundleInfoToOH(const BundleInfo &src, OH_BundleInfo &dst)
{
    dst.name = CloneString(src.bundleName);
    dst.versionCode = src.versionCode;
    dst.versionName = CloneString(src.versionName);
    dst.dataPath = CloneString(src.dataPath);
    dst.compatibleApi = src.compatibleApi;
    dst.targetApi = src.targetApi;
    dst.isSystemApp = src.isSystemApp;
    return (src.bundleName == nullptr || dst.name != nullptr) &&
        (src.versionName == nullptr || dst.versionName != nullptr) &&
        (src.dataPath == nullptr || dst.dataPath != nullptr);
}

// Helper: free strings inside OH_BundleInfo.
static void ClearOHBundleInfo(OH_BundleInfo *info)
{
    if (info == nullptr) {
        return;
    }
    FreeString(&info->name);
    FreeString(&info->versionName);
    FreeString(&info->dataPath);
    info->versionCode = 0;
    info->compatibleApi = 0;
    info->targetApi = 0;
    info->isSystemApp = false;
}

} // anonymous namespace

#ifdef __cplusplus
extern "C" {
#endif

// ---------------------------------------------------------------------------
// Bundle info queries (SDD-aligned signatures)
// ---------------------------------------------------------------------------

OH_BundleManager_ErrorCode OH_NativeBundle_GetBundleInfo(const char *bundleName, int32_t flags,
    OH_BundleInfo *info)
{
    if (info == nullptr) {
        return OH_BUNDLE_MANAGER_ERROR_CODE_PARAM_INVALID;
    }
    *info = {};
    if (bundleName == nullptr || bundleName[0] == '\0' || flags != OH_BUNDLE_FLAG_DEFAULT) {
        return OH_BUNDLE_MANAGER_ERROR_CODE_PARAM_INVALID;
    }

    BundleInfo internalInfo = {};
    uint8_t ret = GetNativeBundleInfo(bundleName, &internalInfo);
    if (ret != 0) {
        ClearBundleInfo(&internalInfo);
        return MapQueryError(ret);
    }

    const bool copied = CopyBundleInfoToOH(internalInfo, *info);
    ClearBundleInfo(&internalInfo);
    if (!copied) {
        ClearOHBundleInfo(info);
        return OH_BUNDLE_MANAGER_ERROR_CODE_SERVICE_EXCEPTION;
    }
    return OH_BUNDLE_MANAGER_ERROR_CODE_NO_ERROR;
}

OH_NativeBundle_ApplicationInfo OH_NativeBundle_GetCurrentApplicationInfo()
{
    OH_NativeBundle_ApplicationInfo info {};
    info.bundleName = CopyBmsCallingBundleName();
    return info;
}

#ifdef __cplusplus
}
#endif
