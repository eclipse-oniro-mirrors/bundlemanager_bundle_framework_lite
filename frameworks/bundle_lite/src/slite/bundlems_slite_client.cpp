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

#include "bundlems_slite_client.h"
#include "bundle_self_info.h"

#include "adapter.h"
#include "appexecfwk_errors.h"
#include "bundle_mgr_service.h"
#include "bundlems_log.h"
#include "cmsis_os2.h"
#include "ohos_mem_pool.h"
#include "samgr_lite.h"
#include "unistd.h"
#include "utils.h"
#include "want_utils.h"

namespace OHOS {
const unsigned int BMS_INSTALL_MSG = 100;
const unsigned int ERROR_SLEEP_TIMES = 300;
const unsigned int RETRY_TIMES = 10;
Bmsbuff *g_bmsbuff = nullptr;

bool BundleMsClient::Initialize() const
{
    if (bmsProxy_ != nullptr) {
        return true;
    }
    int retry = RETRY_TIMES;
    while (retry--) {
        IUnknown *iUnknown = SAMGR_GetInstance()->GetFeatureApi(BMS_SERVICE, BMS_SLITE_FEATURE);
        if (iUnknown == nullptr) {
            osDelay(ERROR_SLEEP_TIMES); // sleep 300ms
            continue;
        }

        (void)iUnknown->QueryInterface(iUnknown, DEFAULT_VERSION, (void **)&bmsProxy_);
        if (bmsProxy_ == nullptr) {
            osDelay(ERROR_SLEEP_TIMES); // sleep 300ms
            continue;
        }

        return true;
    }

    return false;
}

static bool SendSliteBundleRequest(const char *target, bool uninstall, bool keepData, InstallerCallback callback,
    bool reportFinalResult)
{
    auto *service = BundleMgrService::GetInstance();
    if (service == nullptr || target == nullptr || strlen(target) >= MAX_PATH_LEN) {
        return false;
    }
    auto *data = static_cast<Bmsbuff *>(AdapterMalloc(sizeof(Bmsbuff)));
    if (data == nullptr) {
        return false;
    }
    if (memcpy_s(data->bundleParameter, MAX_PATH_LEN, target, strlen(target) + 1) != 0) {
        AdapterFree(data);
        return false;
    }
    data->bundleInstallerCallback = callback;
    data->keepData = keepData;
    data->reportFinalResult = reportFinalResult;
    Request request = {
        .msgId = static_cast<int16>(uninstall ? BMS_UNINSTALL_MSG : BMS_INSTALL_MSG),
        .len = sizeof(Bmsbuff),
        .data = data,
        .msgValue = 0,
    };
    if (SAMGR_SendRequest(service->GetIdentity(), &request, nullptr) != ERR_OK) {
        AdapterFree(data);
        return false;
    }
    return true;
}

bool BundleMsClient::Install(const char *hapPath, const InstallParam *installParam,
    InstallerCallback installerCallback) const
{
    return SendSliteBundleRequest(hapPath, false, false, installerCallback, false);
}

bool BundleMsClient::Uninstall(const char *bundleName, const InstallParam *installParam,
    InstallerCallback installerCallback) const
{
    return SendSliteBundleRequest(bundleName, true, false, installerCallback, false);
}

bool BundleMsClient::RegisterInstallerCallback (InstallerCallback installerCallback) const
{
    BundleMgrService *service = BundleMgrService::GetInstance();
    if (service == nullptr) {
        return false;
    }
    if (installerCallback == nullptr) {
        return false;
    }
    if (g_bmsbuff == nullptr) {
        g_bmsbuff = reinterpret_cast<Bmsbuff *>(OhosMalloc(MEM_TYPE_APPFMK_LSRAM, sizeof(Bmsbuff)));
    }
    g_bmsbuff->bundleInstallerCallback = installerCallback;
    Request request = {
        .msgId = BMS_REGISTER_CALLBACK_MSG,
        .len = 0,
        .data = nullptr,
        .msgValue = 0,
    };
    int32_t ret = SAMGR_SendRequest(service->GetIdentity(), &request, nullptr);
    return ret == ERR_OK;
}

uint8_t BundleMsClient::QueryAbilityInfo (const Want *want, AbilityInfo *abilityInfo) const
{
    if ((want == nullptr) || (abilityInfo == nullptr)) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    if (!Initialize()) {
        return ERR_APPEXECFWK_INSTALL_FAILED_INTERNAL_ERROR;
    }
    return bmsProxy_->QueryAbilityInfo(want, abilityInfo);
}

uint8_t BundleMsClient::GetBundleInfo (const char *bundleName, int32_t flags, BundleInfo *bundleInfo) const
{
    if ((bundleName == nullptr) || (bundleInfo == nullptr)) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    if (!Initialize()) {
        HILOG_ERROR(HILOG_MODULE_AAFWK, "[BMS] Initialize is failed");
        return ERR_APPEXECFWK_INSTALL_FAILED_INTERNAL_ERROR;
    }
    return bmsProxy_->GetBundleInfo(bundleName, flags, bundleInfo);
}

uint8_t BundleMsClient::GetBundleInfos (int32_t flags, BundleInfo **bundleInfos, int32_t *len) const
{
    if (bundleInfos == nullptr) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    if (len == nullptr) {
        return ERR_APPEXECFWK_QUERY_NO_INFOS;
    }
    if (!Initialize()) {
        HILOG_ERROR(HILOG_MODULE_AAFWK, "[BMS] Initialize is failed");
        return ERR_APPEXECFWK_INSTALL_FAILED_INTERNAL_ERROR;
    }
    return bmsProxy_->GetBundleInfos(flags, bundleInfos, len);
}

bool BundleMsClient::GetInstallState (const char *bundleName, InstallState *installState, uint8_t *installProcess) const
{
    if ((bundleName == nullptr) || (installState == nullptr) || (installProcess == nullptr)) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    if (!Initialize()) {
        return false;
    }
    return bmsProxy_->GetInstallState(bundleName, installState, installProcess);
}

uint32_t BundleMsClient::GetBundleSize (const char *bundleName) const
{
    if (bundleName == nullptr) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    if (!Initialize()) {
        return ERR_APPEXECFWK_INSTALL_FAILED_INTERNAL_ERROR;
    }
    return bmsProxy_->GetBundleSize(bundleName);
}

void BundleMsClient::UpdateBundleInfoList () const
{
    if (!Initialize()) {
        return;
    }
    bmsProxy_->UpdateBundleInfoList();
}

uint8_t BundleMsClient::GetBundleInfosNoReplication (const int flags, BundleInfo **bundleInfos, int32_t *len) const
{
    if ((bundleInfos == nullptr) || (len == nullptr)) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    if (!Initialize()) {
        return ERR_APPEXECFWK_INSTALL_FAILED_INTERNAL_ERROR;
    }
    return bmsProxy_->GetBundleInfosNoReplication(flags, bundleInfos, len);
}

uint8_t BundleMsClient::QueryAbilityInfos(const Want *want, AbilityInfo **abilityInfo, int32_t *len) const
{
    if (want == nullptr || (abilityInfo == nullptr)) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    if (!Initialize()) {
        return ERR_APPEXECFWK_INSTALL_FAILED_INTERNAL_ERROR;
    }
    return bmsProxy_->QueryAbilityInfos(want, abilityInfo, len);
}

bool BundleMsClient::RegisterEvent(InstallerCallback installerCallback) const
{
    if (installerCallback == nullptr) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    if (!Initialize()) {
        return ERR_APPEXECFWK_INSTALL_FAILED_INTERNAL_ERROR;
    }
    return bmsProxy_->RegisterEvent(installerCallback);
}

bool BundleMsClient::UnregisterEvent(InstallerCallback installerCallback) const
{
    if (installerCallback == nullptr) {
        return ERR_APPEXECFWK_QUERY_PARAMETER_ERROR;
    }
    if (!Initialize()) {
        return ERR_APPEXECFWK_INSTALL_FAILED_INTERNAL_ERROR;
    }
    return bmsProxy_->UnregisterEvent(installerCallback);
}

PreAppList *BundleMsClient::InitPreAppInfo () const
{
    if (!Initialize()) {
        return nullptr;
    }
    return bmsProxy_->InitPreAppInfo();
}

void BundleMsClient::InsertPreAppInfo (const char *filePath, PreAppList *list) const
{
    if ((filePath == nullptr) || (list == nullptr)) {
        return;
    }
    if (!Initialize()) {
        return;
    }
    bmsProxy_->InsertPreAppInfo(filePath, list);
}

void BundleMsClient::SetPreAppInfo(PreAppList *list) const
{
    if (list == nullptr) {
        return;
    }
    if (!Initialize()) {
        return;
    }
    bmsProxy_->SetPreAppInfo(list);
}
} //  namespace OHOS

extern "C" bool SubmitSliteBundleOperation(const char *target, bool uninstall, bool keepData,
    InstallerCallback callback)
{
    return OHOS::SendSliteBundleRequest(target, uninstall, keepData, callback, true);
}
