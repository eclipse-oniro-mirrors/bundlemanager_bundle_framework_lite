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

#include "bundle_self_callback.h"

#include "adapter.h"
#include "bundle_callback_utils.h"
#include "bundle_manager.h"
#include "iproxy_client.h"
#include "bundle_log.h"
#include "samgr_lite.h"
#include "rpc_errno.h"

namespace OHOS {
BundleSelfCallback::~BundleSelfCallback()
{
    if (svcIdentity_ != nullptr) {
        AdapterFree(svcIdentity_);
    }
}

int32_t InnerCallback(const char *resultMessage, uint8_t resultCode, const InstallerCallback& installerCallback)
{
    if ((resultMessage == nullptr) || (installerCallback == nullptr)) {
        return ERR_APPEXECFWK_OBJECT_NULL;
    }
    if (resultCode == ERR_OK) {
        installerCallback(resultCode, resultMessage);
    } else {
        installerCallback(resultCode, ObtainErrorMessage(resultCode).c_str());
    }
    return ERR_OK;
}

int32_t BundleSelfCallback::Callback(uint32_t code, IpcIo* data, IpcIo* reply, MessageOption option)
{
    if (data == nullptr) {
        HILOG_ERROR(HILOG_MODULE_APP, "BundleSelfCallback data is nullptr");
        return ERR_APPEXECFWK_OBJECT_NULL;
    }
    int32_t readCode;
    if ((code != INSTALL_CALLBACK && code != UNINSTALL_CALLBACK) || !ReadInt32(data, &readCode)) {
        return ERR_APPEXECFWK_CALLBACK_GET_ERROR_INSTALLTYPE;
    }
    InstallerCallback installerCallback = GetInstance().TakeCallback();
    if (installerCallback == nullptr) {
        return ERR_APPEXECFWK_OBJECT_NULL;
    }
    auto resultCode = static_cast<uint8_t>(readCode);
    if (code == INSTALL_CALLBACK) {
        return InnerCallback(INSTALL_SUCCESS, resultCode, installerCallback);
    }
    return InnerCallback(UNINSTALL_SUCCESS, resultCode, installerCallback);
}

int32 BundleSelfCallback::GenerateLocalServiceId()
{
    svcIdentity_ = reinterpret_cast<SvcIdentity *>(AdapterMalloc(sizeof(SvcIdentity)));
    if (svcIdentity_ == nullptr) {
        return ERR_APPEXECFWK_CALLBACK_GENERATE_LOCAL_SERVICEID_FAILED;
    }

    objectStub_.func = BundleSelfCallback::Callback;
    objectStub_.args = nullptr;
    objectStub_.isRemote = false;

    svcIdentity_->handle = IPC_INVALID_HANDLE;
    svcIdentity_->token = SERVICE_TYPE_ANONYMOUS;
    svcIdentity_->cookie = (uintptr_t)&objectStub_;
    return ERR_OK;
}

const SvcIdentity *BundleSelfCallback::RegisterBundleSelfCallback(InstallerCallback installerCallback)
{
    uint64_t ticket = 0;
    return RegisterBundleSelfCallback(installerCallback, ticket);
}

const SvcIdentity *BundleSelfCallback::RegisterBundleSelfCallback(InstallerCallback installerCallback, uint64_t &ticket)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (installerCallback == nullptr || installerCallback_ != nullptr) {
        return nullptr;
    }
    if (svcIdentity_ == nullptr) {
        int32 ret = GenerateLocalServiceId();
        if (ret != ERR_OK) {
            return nullptr;
        }
    }
    ticket = ++ticket_;
    installerCallback_ = installerCallback;
    return svcIdentity_;
}

void BundleSelfCallback::Cancel(uint64_t ticket)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (ticket == ticket_) {
        installerCallback_ = nullptr;
    }
}

InstallerCallback BundleSelfCallback::TakeCallback()
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto callback = installerCallback_;
    installerCallback_ = nullptr;
    return callback;
}
} // namespace
