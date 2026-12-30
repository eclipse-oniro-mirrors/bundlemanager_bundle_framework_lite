/*
 * Copyright (c) 2020-2023 Huawei Device Co., Ltd.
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

#include "bundle_map.h"
#include "bundle_self_info.h"

#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
#include <pthread.h>
#include "bundle_common.h"
#else
#include "cmsis_os2.h"
#endif
#include "adapter.h"
#include "appexecfwk_errors.h"
#include "bundle_info_utils.h"
#include "utils.h"

namespace OHOS {
const int32_t GET_BUNDLE_WITH_ABILITIES = 1;
#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
static pthread_mutex_t g_bundleListMutex = PTHREAD_MUTEX_INITIALIZER;
#else
const int32_t BUNDLELIST_MUTEX_TIMEOUT = 2000;
static osMutexId_t g_bundleListMutex;
#endif

#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
static pthread_mutex_t *BundleListMutex()
{
    return &g_bundleListMutex;
}
#else
static osMutexId_t BundleListMutex()
{
    return g_bundleListMutex;
}
#endif


BundleMap::BundleMap()
{
#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
    pthread_mutex_init(&g_bundleListMutex, nullptr);
#else
    g_bundleListMutex = osMutexNew(reinterpret_cast<osMutexAttr_t *>(NULL));
#endif
    bundleInfos_ = new (std::nothrow) List<BundleInfo *>();
}

BundleMap::~BundleMap()
{
    MutexDelete(BundleListMutex());
    delete bundleInfos_;
    bundleInfos_ = nullptr;
}

void BundleMap::Add(BundleInfo *bundleInfo)
{
    if ((bundleInfo == nullptr) || (bundleInfo->bundleName == nullptr)) {
        return;
    }
#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
    MutexAcquire(BundleListMutex(), 0);
#else
    MutexAcquire(BundleListMutex(), osWaitForever);
#endif
    for (auto node = bundleInfos_->Begin(); node != bundleInfos_->End(); node = node->next_) {
        BundleInfo *info = node->value_;
        if (info != nullptr && info->bundleName != nullptr && strcmp(info->bundleName, bundleInfo->bundleName) == 0) {
            MutexRelease(BundleListMutex());
            return;
        }
    }
    bundleInfos_->PushFront(bundleInfo);
    MutexRelease(BundleListMutex());
    return;
}

bool BundleMap::Update(BundleInfo *bundleInfo)
{
    if ((bundleInfo == nullptr) || (bundleInfo->bundleName == nullptr)) {
        return false;
    }
#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
    MutexAcquire(BundleListMutex(), 0);
#else
    MutexAcquire(BundleListMutex(), osWaitForever);
#endif
    auto newNode = new (std::nothrow) Node<BundleInfo *>(bundleInfo);
    if (newNode == nullptr) {
        MutexRelease(BundleListMutex());
        return false;
    }
    for (auto oldNode = bundleInfos_->Begin(); oldNode != bundleInfos_->End(); oldNode = oldNode->next_) {
        BundleInfo *info = oldNode->value_;
        if ((info != nullptr) && (info->bundleName != nullptr) &&
            (strcmp(info->bundleName, bundleInfo->bundleName) == 0)) {
            oldNode->prev_->next_ = newNode;
            oldNode->next_->prev_ = newNode;
            newNode->prev_ = oldNode->prev_;
            newNode->next_ = oldNode->next_;
            BundleInfoUtils::FreeBundleInfo(info);
            delete oldNode;
            MutexRelease(BundleListMutex());
            return true;
        }
    }
    delete newNode;
    bundleInfos_->PushFront(bundleInfo);
    MutexRelease(BundleListMutex());
    return true;
}

BundleInfo *BundleMap::Get(const char *bundleName) const
{
    if (bundleName == nullptr) {
        return nullptr;
    }

#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
    MutexAcquire(BundleListMutex(), 0);
#else
    MutexAcquire(BundleListMutex(), osWaitForever);
#endif
    for (auto node = bundleInfos_->Begin(); node != bundleInfos_->End(); node = node->next_) {
        BundleInfo *info = node->value_;
        if (info != nullptr && info->bundleName != nullptr && strcmp(info->bundleName, bundleName) == 0) {
            MutexRelease(BundleListMutex());
            return info;
        }
    }
    MutexRelease(BundleListMutex());
    return nullptr;
}

void BundleMap::GetCopyBundleInfo(uint32_t flags, const BundleInfo *bundleInfo, BundleInfo &newBundleInfo) const
{
    if (bundleInfo == nullptr) {
        return;
    }
    newBundleInfo.isSystemApp = bundleInfo->isSystemApp;
    newBundleInfo.versionCode = bundleInfo->versionCode;
    newBundleInfo.bundleName = bundleInfo->bundleName;
    newBundleInfo.label = bundleInfo->label;
    newBundleInfo.versionName = bundleInfo->versionName;
    newBundleInfo.codePath = bundleInfo->codePath;
    newBundleInfo.dataPath = bundleInfo->dataPath;
    newBundleInfo.compatibleApi = bundleInfo->compatibleApi;
    newBundleInfo.targetApi = bundleInfo->targetApi;
    newBundleInfo.vendor = bundleInfo->vendor;
    newBundleInfo.bigIconPath = bundleInfo->bigIconPath;
    newBundleInfo.moduleInfos = bundleInfo->moduleInfos;
    newBundleInfo.numOfModule = bundleInfo->numOfModule;
    newBundleInfo.appId = bundleInfo->appId;
#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
    newBundleInfo.isKeepAlive = bundleInfo->isKeepAlive;
    newBundleInfo.isNativeApp = bundleInfo->isNativeApp;
    newBundleInfo.uid = bundleInfo->uid;
    newBundleInfo.gid = bundleInfo->gid;
    if (flags == GET_BUNDLE_WITH_ABILITIES) {
        newBundleInfo.abilityInfos = bundleInfo->abilityInfos;
        newBundleInfo.numOfAbility = bundleInfo->numOfAbility;
    } else {
        newBundleInfo.abilityInfos = nullptr;
        newBundleInfo.numOfAbility = 0;
    }
#else
    newBundleInfo.smallIconPath = bundleInfo->smallIconPath;
    if (flags == GET_BUNDLE_WITH_ABILITIES) {
        newBundleInfo.abilityInfo = bundleInfo->abilityInfo;
    } else {
        newBundleInfo.abilityInfo = nullptr;
    }
#endif
}

uint8_t BundleMap::GetBundleInfos(int32_t flags, BundleInfo **bundleInfos, int32_t *len) const
{
    if (bundleInfos == nullptr) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
    MutexAcquire(BundleListMutex(), 0);
#else
    MutexAcquire(BundleListMutex(), osWaitForever);
#endif
    if (bundleInfos_->IsEmpty()) {
        MutexRelease(BundleListMutex());
        return ERR_APPEXECFWK_QUERY_NO_INFOS;
    }

    BundleInfo *infos = reinterpret_cast<BundleInfo *>(AdapterMalloc(sizeof(BundleInfo) * bundleInfos_->Size()));
    if (infos == nullptr || memset_s(infos, sizeof(BundleInfo) * bundleInfos_->Size(), 0,
        sizeof(BundleInfo) * bundleInfos_->Size()) != EOK) {
        AdapterFree(infos);
        MutexRelease(BundleListMutex());
        return ERR_APPEXECFWK_QUERY_INFOS_INIT_ERROR;
    }
    *bundleInfos = infos;

    for (auto node = bundleInfos_->Begin(); node != bundleInfos_->End(); node = node->next_) {
        BundleInfoUtils::CopyBundleInfo(flags, infos++, *(node->value_));
    }

    *len = bundleInfos_->Size();
    MutexRelease(BundleListMutex());
    return ERR_OK;
}

uint8_t BundleMap::GetBundleInfosInner(List<BundleInfo *> &bundleInfos) const
{
    if (bundleInfos_->IsEmpty()) {
        return ERR_APPEXECFWK_QUERY_NO_INFOS;
    }
    for (auto node = bundleInfos_->Begin(); node != bundleInfos_->End(); node = node->next_) {
        bundleInfos.PushBack(node->value_);
    }
    return ERR_OK;
}

uint8_t BundleMap::GetBundleInfosNoReplication(int32_t flags, BundleInfo **bundleInfos, int32_t *len) const
{
    if (bundleInfos == nullptr) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
    MutexAcquire(BundleListMutex(), 0);
#else
    MutexAcquire(BundleListMutex(), osWaitForever);
#endif
    if (bundleInfos_->IsEmpty()) {
        MutexRelease(BundleListMutex());
        return ERR_APPEXECFWK_QUERY_NO_INFOS;
    }

    BundleInfo *infos = reinterpret_cast<BundleInfo *>(AdapterMalloc(sizeof(BundleInfo) * bundleInfos_->Size()));
    if (infos == nullptr || memset_s(infos, sizeof(BundleInfo) * bundleInfos_->Size(), 0,
        sizeof(BundleInfo) * bundleInfos_->Size()) != EOK) {
        AdapterFree(infos);
        MutexRelease(BundleListMutex());
        return ERR_APPEXECFWK_QUERY_INFOS_INIT_ERROR;
    }
    *bundleInfos = infos;

    for (auto node = bundleInfos_->Begin(); node != bundleInfos_->End(); node = node->next_) {
        BundleInfoUtils::CopyBundleInfoNoReplication(flags, infos++, *(node->value_));
    }

    *len = bundleInfos_->Size();
    MutexRelease(BundleListMutex());
    return ERR_OK;
}

uint8_t BundleMap::GetBundleInfo(const char *bundleName, int32_t flags, BundleInfo &bundleInfo) const
{
    if (bundleName == nullptr) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }

    BundleInfo *specialBundleInfo = Get(bundleName);
    if (specialBundleInfo == nullptr) {
        return ERR_APPEXECFWK_QUERY_NO_INFOS;
    }

    GetCopyBundleInfo(flags, specialBundleInfo, bundleInfo);
    return ERR_OK;
}

#ifdef __LITEOS_M__
uint8_t BundleMap::GetBundleSnapshot(const char *bundleName, BundleInfo &out) const
{
    if (bundleName == nullptr) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    if (MutexAcquire(BundleListMutex(), BUNDLELIST_MUTEX_TIMEOUT) != osOK) {
        return ERR_APPEXECFWK_INVOKE_ERROR;
    }
    if (bundleInfos_ == nullptr) {
        MutexRelease(BundleListMutex());
        return ERR_APPEXECFWK_OBJECT_NULL;
    }
    for (auto node = bundleInfos_->Begin(); node != bundleInfos_->End(); node = node->next_) {
        const BundleInfo *info = node->value_;
        if (info == nullptr || info->bundleName == nullptr || strcmp(info->bundleName, bundleName) != 0) {
            continue;
        }
        BundleInfoUtils::CopyBundleInfo(0, &out, *info);
        bool complete = out.bundleName != nullptr && (info->versionName == nullptr || out.versionName != nullptr) &&
            (info->codePath == nullptr || out.codePath != nullptr) &&
            (info->dataPath == nullptr || out.dataPath != nullptr) &&
            (info->numOfModule == 0 || (info->moduleInfos != nullptr && out.moduleInfos != nullptr));
        for (int32_t i = 0; complete && i < info->numOfModule; ++i) {
            complete = info->moduleInfos[i].moduleName == nullptr || out.moduleInfos[i].moduleName != nullptr;
        }
        MutexRelease(BundleListMutex());
        if (!complete) {
            ClearBundleInfo(&out);
            return ERR_APPEXECFWK_QUERY_INFOS_INIT_ERROR;
        }
        return ERR_OK;
    }
    MutexRelease(BundleListMutex());
    return ERR_APPEXECFWK_QUERY_NO_INFOS;
}
#endif

#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
const BundleInfo *BundleMap::FindUniqueBundleForUidLocked(int32_t uid) const
{
    if (uid < 0 || bundleInfos_ == nullptr) {
        return nullptr;
    }
    const BundleInfo *match = nullptr;
    for (auto node = bundleInfos_->Begin(); node != bundleInfos_->End(); node = node->next_) {
        const BundleInfo *info = node->value_;
        if (info == nullptr || info->uid != uid) {
            continue;
        }
        if (match != nullptr) {
            return nullptr;
        }
        match = info;
    }
    return match;
}

uint8_t BundleMap::GetBundleInfoForCaller(int32_t uid, QueryAccess access, const char *bundleName, int32_t flags,
    BundleInfo &out) const
{
    // Resolve the caller and copy the authorized record under the same lock.
    MutexAcquire(BundleListMutex(), 0);
    const BundleInfo *caller = FindUniqueBundleForUidLocked(uid);
    if (caller == nullptr || caller->bundleName == nullptr || bundleName == nullptr) {
        MutexRelease(BundleListMutex());
        return ERR_APPEXECFWK_PERMISSION_DENIED;
    }
    const BundleInfo *match = caller;
    if (strcmp(caller->bundleName, bundleName) != 0) {
        if (access != QueryAccess::PRIVILEGED && !(access == QueryAccess::SYSTEM_APP && caller->isSystemApp)) {
            MutexRelease(BundleListMutex());
            return ERR_APPEXECFWK_PERMISSION_DENIED;
        }
        match = nullptr;
        for (auto node = bundleInfos_->Begin(); node != bundleInfos_->End(); node = node->next_) {
            const BundleInfo *info = node->value_;
            if (info != nullptr && info->bundleName != nullptr && strcmp(info->bundleName, bundleName) == 0) {
                match = info;
                break;
            }
        }
        if (match == nullptr) {
            MutexRelease(BundleListMutex());
            return ERR_APPEXECFWK_QUERY_NO_INFOS;
        }
    }
    BundleInfoUtils::CopyBundleInfo(flags, &out, *match);
    const bool complete = out.bundleName != nullptr && (match->versionName == nullptr || out.versionName != nullptr) &&
        (match->dataPath == nullptr || out.dataPath != nullptr) && (match->codePath == nullptr || out.codePath != nullptr) &&
        (match->numOfModule == 0 || out.moduleInfos != nullptr) &&
        (flags != GET_BUNDLE_WITH_ABILITIES || match->numOfAbility == 0 || out.abilityInfos != nullptr);
    MutexRelease(BundleListMutex());
    if (!complete) {
        ClearBundleInfo(&out);
        return ERR_APPEXECFWK_QUERY_INFOS_INIT_ERROR;
    }
    return ERR_OK;
}

uint8_t BundleMap::GetUniqueBundleNameForUid(int32_t uid, char *&bundleName) const
{
    bundleName = nullptr;
    MutexAcquire(BundleListMutex(), 0);
    const BundleInfo *match = FindUniqueBundleForUidLocked(uid);
    if (match != nullptr && match->bundleName != nullptr && match->bundleName[0] != '\0') {
        bundleName = Utils::Strdup(match->bundleName);
    }
    MutexRelease(BundleListMutex());
    return bundleName == nullptr ? ERR_APPEXECFWK_QUERY_NO_INFOS : ERR_OK;
}
#endif

void BundleMap::Erase(const char *bundleName)
{
    if (bundleName == nullptr) {
        return;
    }
#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
    MutexAcquire(BundleListMutex(), 0);
#else
    MutexAcquire(BundleListMutex(), osWaitForever);
#endif
    for (auto node = bundleInfos_->Begin(); node != bundleInfos_->End(); node = node->next_) {
        BundleInfo *info = node->value_;
        if (info->bundleName != nullptr && strcmp(info->bundleName, bundleName) == 0) {
            BundleInfoUtils::FreeBundleInfo(info);
            bundleInfos_->Remove(node);
            MutexRelease(BundleListMutex());
            return;
        }
    }
    MutexRelease(BundleListMutex());
}

void BundleMap::EraseAll()
{
#ifdef OHOS_APPEXECFWK_BMS_BUNDLEMANAGER
    MutexAcquire(BundleListMutex(), 0);
#else
    MutexAcquire(BundleListMutex(), osWaitForever);
#endif
    for (auto node = bundleInfos_->Begin(); node != bundleInfos_->End(); node = node->next_) {
        BundleInfoUtils::FreeBundleInfo(node->value_);
    }
    bundleInfos_->RemoveAll();
    MutexRelease(BundleListMutex());
}
}  // namespace OHOS

#ifdef __LITEOS_M__
extern "C" uint8_t GetSliteBundleSnapshot(const char *bundleName, BundleInfo *bundleInfo)
{
    if (bundleInfo == nullptr) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    return OHOS::BundleMap::GetInstance()->GetBundleSnapshot(bundleName, *bundleInfo);
}
#endif
