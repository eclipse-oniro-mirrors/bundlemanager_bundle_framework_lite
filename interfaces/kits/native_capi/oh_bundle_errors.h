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

#ifndef OH_BUNDLE_ERRORS_H
#define OH_BUNDLE_ERRORS_H

#include "appexecfwk_errors.h"
#include "oh_bundle.h"

namespace {
inline OH_BundleManager_ErrorCode MapQueryError(uint8_t code)
{
    switch (code) {
        case ERR_OK:
            return OH_BUNDLE_MANAGER_ERROR_CODE_NO_ERROR;
        case ERR_APPEXECFWK_QUERY_PARAMETER_ERROR:
        case ERR_APPEXECFWK_OBJECT_NULL:
            return OH_BUNDLE_MANAGER_ERROR_CODE_PARAM_INVALID;
        case ERR_APPEXECFWK_QUERY_NO_INFOS:
            return OH_BUNDLE_MANAGER_ERROR_CODE_BUNDLE_NOT_FOUND;
        case ERR_APPEXECFWK_PERMISSION_DENIED:
            return OH_BUNDLE_MANAGER_ERROR_CODE_PERMISSION_DENIED;
        default:
            return OH_BUNDLE_MANAGER_ERROR_CODE_SERVICE_EXCEPTION;
    }
}
} // namespace
#endif // OH_BUNDLE_ERRORS_H
