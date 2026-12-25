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

#include "ability_manager_inner.h"
#include "oh_bundle_errors.h"
#include "bundle_common.h"
#include "bundle_self_info.h"
#ifdef _MINI_BMS_PERMISSION_
#include "hals/hal_pms.h"
#include "pms_interface.h"
#endif

#include <cstdlib>
#include <cstring>

namespace {

bool ValidText(const char *value)
{
    return value != nullptr && value[0] != '\0';
}

bool CopyString(const char *src, char *&dst)
{
    if (src == nullptr) {
        return true;
    }
    dst = strdup(src);
    return dst != nullptr;
}

OH_BundleManager_ErrorCode CopyInfo(const BundleInfo &src, OH_BundleInfo &out)
{
    OH_BundleInfo result {};
    if (!CopyString(src.bundleName, result.name) || !CopyString(src.versionName, result.versionName) ||
        !CopyString(src.dataPath, result.dataPath)) {
        free(result.name);
        free(result.versionName);
        free(result.dataPath);
        return OH_BUNDLE_MANAGER_ERROR_CODE_SERVICE_EXCEPTION;
    }
    result.versionCode = src.versionCode;
    result.compatibleApi = src.compatibleApi;
    result.targetApi = src.targetApi;
    result.isSystemApp = src.isSystemApp;
    out = result;
    return OH_BUNDLE_MANAGER_ERROR_CODE_NO_ERROR;
}

#ifdef _MINI_BMS_PERMISSION_
bool IsSystemCaller(const char *caller)
{
    if (!ValidText(caller)) {
        return false;
    }
    BundleInfo info {};
    if (GetSliteBundleSnapshot(caller, &info) != ERR_OK) {
        return false;
    }
    const bool system = info.isSystemApp;
    ClearBundleInfo(&info);
    return system;
}

#endif

bool CanQueryOtherBundles(const char *caller)
{
#ifdef _MINI_BMS_PERMISSION_
    PermissionSaved *permissions = nullptr;
    int count = 0;
    if (QueryPermission(caller, &permissions, &count) != PERM_ERRORCODE_SUCCESS || permissions == nullptr) {
        return false;
    }
    bool privileged = false;
    bool regular = false;
    for (int i = 0; i < count; ++i) {
        if (permissions[i].granted != GRANTED) {
            continue;
        }
        if (strcmp(permissions[i].name, "ohos.permission.GET_BUNDLE_INFO_PRIVILEGED") == 0) {
            privileged = true;
            break;
        }
        if (strcmp(permissions[i].name, "ohos.permission.GET_BUNDLE_INFO") == 0) {
            regular = true;
        }
    }
    HalFree(permissions);
    return privileged || (regular && IsSystemCaller(caller));
#else
    (void)caller;
    return false;
#endif
}

} // namespace

OH_BundleManager_ErrorCode OH_NativeBundle_GetBundleInfo(const char *bundleName, int32_t flags, OH_BundleInfo *info)
{
    if (info == nullptr) {
        return OH_BUNDLE_MANAGER_ERROR_CODE_PARAM_INVALID;
    }
    *info = {};
    if (!ValidText(bundleName) || strlen(bundleName) > OHOS::MAX_BUNDLE_NAME_LEN || flags != OH_BUNDLE_FLAG_DEFAULT) {
        return OH_BUNDLE_MANAGER_ERROR_CODE_PARAM_INVALID;
    }
    char *caller = CopySliteCallingBundleName();
    const bool allowed = ValidText(caller) &&
        (strcmp(caller, bundleName) == 0 || CanQueryOtherBundles(caller));
    free(caller);
    if (!allowed) {
        return OH_BUNDLE_MANAGER_ERROR_CODE_PERMISSION_DENIED;
    }

    BundleInfo bundle {};
    const auto result = MapQueryError(GetSliteBundleSnapshot(bundleName, &bundle));
    if (result != OH_BUNDLE_MANAGER_ERROR_CODE_NO_ERROR) {
        return result;
    }
    const auto copied = CopyInfo(bundle, *info);
    ClearBundleInfo(&bundle);
    return copied;
}

OH_NativeBundle_ApplicationInfo OH_NativeBundle_GetCurrentApplicationInfo()
{
    OH_NativeBundle_ApplicationInfo info {};
    info.bundleName = CopySliteCallingBundleName();
    if (!ValidText(info.bundleName)) {
        free(info.bundleName);
        return {};
    }
    return info;
}
