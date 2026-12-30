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

#ifndef OHOS_BUNDLE_FINGERPRINT_H
#define OHOS_BUNDLE_FINGERPRINT_H

#include <cstring>

#include "bundle_common.h"
#include "mbedtls/sha256.h"
#include "mbedtls/x509_crt.h"

namespace OHOS {
inline bool GetVerifiedCertificateFingerprint(const unsigned char *releaseCert, const unsigned char *devCert,
    char (&fingerprint)[CERT_FINGERPRINT_LENGTH + 1])
{
    fingerprint[0] = '\0';
    const unsigned char *pem = (releaseCert != nullptr && releaseCert[0] != '\0') ? releaseCert : devCert;
    if (pem == nullptr || pem[0] == '\0') {
        return false;
    }
    mbedtls_x509_crt cert;
    mbedtls_x509_crt_init(&cert);
    unsigned char digest[CERT_FINGERPRINT_LENGTH / 2];
    bool ok = mbedtls_x509_crt_parse(&cert, pem, std::strlen(reinterpret_cast<const char *>(pem)) + 1) == 0 &&
        mbedtls_sha256(cert.raw.p, cert.raw.len, digest, 0) == 0;
    mbedtls_x509_crt_free(&cert);
    if (!ok) {
        return false;
    }
    constexpr char HEX[] = "0123456789ABCDEF";
    for (size_t i = 0; i < sizeof(digest); ++i) {
        fingerprint[i * 2] = HEX[digest[i] >> 4];
        fingerprint[i * 2 + 1] = HEX[digest[i] & 0x0F];
    }
    fingerprint[CERT_FINGERPRINT_LENGTH] = '\0';
    return true;
}
} // namespace OHOS
#endif // OHOS_BUNDLE_FINGERPRINT_H
