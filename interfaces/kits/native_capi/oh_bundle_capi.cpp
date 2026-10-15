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
#include "oh_want_internal.h"
#include "bundle_manager.h"
#include "bundle_info.h"
#include "ability_info.h"
#include "install_param.h"
#include "want.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unistd.h>

#include "securec.h"

namespace {

static std::mutex g_installMutex;
static uint64_t g_installTicket = 0;
static OH_InstallerCallback g_installCallback = nullptr;
static constexpr size_t MAX_STRING_LEN = 4096;

static bool ReserveInstallCallback(OH_InstallerCallback cb, uint64_t &ticket)
{
    std::lock_guard<std::mutex> lock(g_installMutex);
    if (g_installCallback != nullptr) {
        return false;
    }
    ticket = ++g_installTicket;
    g_installCallback = cb;
    return true;
}

static void CancelInstallCallback(uint64_t ticket)
{
    std::lock_guard<std::mutex> lock(g_installMutex);
    if (ticket == g_installTicket) {
        g_installCallback = nullptr;
    }
}

static void InstallCallbackAdapter(const uint8_t resultCode, const void *resultMessage)
{
    OH_InstallerCallback cb;
    {
        std::lock_guard<std::mutex> lock(g_installMutex);
        cb = g_installCallback;
        g_installCallback = nullptr;
    }
    if (cb == nullptr) {
        return;
    }
    const char *msg = static_cast<const char *>(resultMessage);
    cb(static_cast<int32_t>(resultCode), msg ? msg : "");
}

// Helper: duplicate a C string via malloc (caller frees).
static char *CloneString(const char *src)
{
    if (src == nullptr) {
        return nullptr;
    }
    size_t len = std::strlen(src);
    if (len > MAX_STRING_LEN) {
        return nullptr;
    }
    char *dst = static_cast<char *>(malloc(len + 1));
    if (dst == nullptr) {
        return nullptr;
    }
    if (strncpy_s(dst, len + 1, src, len) != EOK) {
        free(dst);
        return nullptr;
    }
    return dst;
}

// Helper: copy relevant fields from the internal BundleInfo to the public
// OH_BundleInfo. Strings are cloned so the caller can independently free
// the internal BundleInfo via ClearBundleInfo().
static void CopyBundleInfoToOH(const BundleInfo &src, OH_BundleInfo &dst)
{
    dst.name = CloneString(src.bundleName);
    dst.versionCode = src.versionCode;
    dst.versionName = CloneString(src.versionName);
    dst.dataPath = CloneString(src.dataPath);
    dst.compatibleApi = src.compatibleApi;
    dst.targetApi = src.targetApi;
    dst.isSystemApp = src.isSystemApp;
}

static OH_BundleErrCode WriteResourceIndexPath(const BundleInfo &bundleInfo, const char *moduleName,
    char *resourceIndexPath, uint32_t pathSize)
{
    if (bundleInfo.codePath == nullptr || bundleInfo.codePath[0] == '\0' || bundleInfo.moduleInfos == nullptr) {
        return OH_BUNDLE_ERR_BUNDLE_NOT_FOUND;
    }

    for (int32_t i = 0; i < bundleInfo.numOfModule; ++i) {
        const char *installedModule = bundleInfo.moduleInfos[i].moduleName;
        if (installedModule == nullptr || std::strcmp(installedModule, moduleName) != 0) {
            continue;
        }

        // Match the Lite install layout used by BundleResTransform.
        int length = std::snprintf(resourceIndexPath, pathSize, "%s/%s/assets/%s/resources.index",
            bundleInfo.codePath, installedModule, installedModule);
        if (length < 0 || static_cast<uint32_t>(length) >= pathSize) {
            resourceIndexPath[0] = '\0';
            return OH_BUNDLE_ERR_INVALID_PARAM;
        }
        return OH_BUNDLE_ERR_OK;
    }

    return OH_BUNDLE_ERR_BUNDLE_NOT_FOUND;
}

// Helper: copy relevant fields from the internal AbilityInfo to the public
// OH_AbilityInfo. SDD specifies char *type ("page"/"service") and bool visible.
static void CopyAbilityInfoToOH(const AbilityInfo &src, OH_AbilityInfo &dst)
{
    dst.bundleName = CloneString(src.bundleName);
    dst.name = CloneString(src.name);
    // Map internal abilityType enum to string per SDD.
    // Lite AbilityType: UNKNOWN = 0, PAGE = 1, SERVICE = 2 (ability_info.h).
    switch (src.abilityType) {
        case PAGE: dst.type = CloneString("page"); break;
        case SERVICE: dst.type = CloneString("service"); break;
        default: dst.type = CloneString("unknown"); break;
    }
    dst.visible = src.isVisible;
}

} // anonymous namespace

#ifdef __cplusplus
extern "C" {
#endif

// ---------------------------------------------------------------------------
// Bundle info queries (SDD-aligned signatures)
// ---------------------------------------------------------------------------

OH_BundleErrCode OH_Bundle_GetInfo(const char *bundleName, int32_t flags,
    OH_BundleInfo *info)
{
    if (bundleName == nullptr || info == nullptr) {
        return OH_BUNDLE_ERR_INVALID_PARAM;
    }

    *info = {};

    BundleInfo internalInfo = {};
    uint8_t ret = GetBundleInfo(bundleName, flags, &internalInfo);
    if (ret != 0) {
        // Internal GetBundleInfo reports 2 for "not found"; other failures also
        // surface as not found because no generic error code is defined.
        ClearBundleInfo(&internalInfo);
        return OH_BUNDLE_ERR_BUNDLE_NOT_FOUND;
    }

    CopyBundleInfoToOH(internalInfo, *info);
    ClearBundleInfo(&internalInfo);
    return OH_BUNDLE_ERR_OK;
}

OH_BundleErrCode OH_Bundle_GetSelfInfo(int32_t flags, OH_BundleInfo *info, const char *moduleName,
    char *resourceIndexPath, uint32_t pathSize)
{
    bool queryPath = moduleName != nullptr || resourceIndexPath != nullptr || pathSize != 0;
    if (info == nullptr || (queryPath &&
        (moduleName == nullptr || moduleName[0] == '\0' || resourceIndexPath == nullptr || pathSize == 0))) {
        return OH_BUNDLE_ERR_INVALID_PARAM;
    }

    *info = {};
    if (queryPath) {
        resourceIndexPath[0] = '\0';
    }

    BundleInfo *bundleInfos = nullptr;
    int32_t len = 0;
    uint8_t ret = GetBundleInfos(flags, &bundleInfos, &len);
    if (ret != 0 || bundleInfos == nullptr || len <= 0) {
        free(bundleInfos);
        return OH_BUNDLE_ERR_BUNDLE_NOT_FOUND;
    }

    int32_t selfUid = getuid();
    OH_BundleErrCode result = OH_BUNDLE_ERR_NOT_SUPPORTED;
    for (int32_t i = 0; i < len; ++i) {
#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
        if (bundleInfos[i].uid == selfUid)
#else
        (void)selfUid;
        if (false)
#endif
        {
            result = queryPath ? WriteResourceIndexPath(bundleInfos[i], moduleName, resourceIndexPath, pathSize) :
                OH_BUNDLE_ERR_OK;
            if (result == OH_BUNDLE_ERR_OK) {
                CopyBundleInfoToOH(bundleInfos[i], *info);
            }
            break;
        }
    }

    for (int32_t i = 0; i < len; ++i) {
        ClearBundleInfo(&bundleInfos[i]);
    }
    free(bundleInfos);

    return result;
}

OH_BundleErrCode OH_Bundle_QueryAbilityInfo(const OH_Want *want,
    OH_AbilityInfo *info)
{
    if (want == nullptr || info == nullptr) {
        return OH_BUNDLE_ERR_INVALID_PARAM;
    }

    *info = {};

    const Want *internalWant = GetWantForQuery(want);
    if (internalWant == nullptr) {
        return OH_BUNDLE_ERR_INVALID_PARAM;
    }

    AbilityInfo internalAbilityInfo = {};
    uint8_t ret = QueryAbilityInfo(internalWant, &internalAbilityInfo);
    if (ret != 0) {
        // Internal QueryAbilityInfo reports 2 for "not found"; other failures also
        // surface as not found because no generic error code is defined.
        ClearAbilityInfo(&internalAbilityInfo);
        return OH_BUNDLE_ERR_ABILITY_NOT_FOUND;
    }

    CopyAbilityInfoToOH(internalAbilityInfo, *info);
    ClearAbilityInfo(&internalAbilityInfo);
    return OH_BUNDLE_ERR_OK;
}

// ---------------------------------------------------------------------------
// Install / Uninstall (SDD-aligned signatures: no userData param)
// ---------------------------------------------------------------------------

OH_BundleErrCode OH_Bundle_Install(const char *hapPath, const OH_InstallParam *param,
    OH_InstallerCallback callback)
{
    if (hapPath == nullptr || param == nullptr || callback == nullptr) {
        return OH_BUNDLE_ERR_INVALID_PARAM;
    }

    InstallParam internalParam = {};
    internalParam.installLocation = INSTALL_LOCATION_INTERNAL_ONLY;
    internalParam.keepData = param->keepData;

    uint64_t ticket;
    if (!ReserveInstallCallback(callback, ticket)) {
        return OH_BUNDLE_ERR_INSTALL_FAILED;
    }
    bool ok = Install(hapPath, &internalParam, InstallCallbackAdapter);
    if (!ok) {
        CancelInstallCallback(ticket);
        return OH_BUNDLE_ERR_INSTALL_FAILED;
    }
    return OH_BUNDLE_ERR_OK;
}

OH_BundleErrCode OH_Bundle_Uninstall(const char *bundleName, const OH_InstallParam *param,
    OH_InstallerCallback callback)
{
    if (bundleName == nullptr || param == nullptr || callback == nullptr) {
        return OH_BUNDLE_ERR_INVALID_PARAM;
    }

    InstallParam internalParam = {};
    internalParam.installLocation = INSTALL_LOCATION_INTERNAL_ONLY;
    internalParam.keepData = param->keepData;

    uint64_t ticket;
    if (!ReserveInstallCallback(callback, ticket)) {
        return OH_BUNDLE_ERR_UNINSTALL_FAILED;
    }
    bool ok = Uninstall(bundleName, &internalParam, InstallCallbackAdapter);
    if (!ok) {
        CancelInstallCallback(ticket);
        return OH_BUNDLE_ERR_UNINSTALL_FAILED;
    }
    return OH_BUNDLE_ERR_OK;
}

#ifdef __cplusplus
}
#endif
