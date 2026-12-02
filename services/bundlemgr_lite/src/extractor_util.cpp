/*
 * Copyright (c) 2020-2026 Huawei Device Co., Ltd.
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

#include "extractor_util.h"

#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

#include "bundle_log.h"

namespace OHOS {
namespace {
constexpr mode_t NATIVE_EXECUTABLE_MODE = 0755;

bool IsNativeExecutable(const std::string &fileName)
{
    const std::string libsPrefix = "libs/";
    const std::string extension = ".bin";
    if (fileName.compare(0, libsPrefix.size(), libsPrefix) != 0) {
        return false;
    }
    const auto abiEnd = fileName.find('/', libsPrefix.size());
    if (abiEnd == std::string::npos || abiEnd == libsPrefix.size()) {
        return false;
    }
    const auto nameStart = abiEnd + 1;
    return fileName.size() - nameStart > extension.size() &&
        fileName.find('/', nameStart) == std::string::npos &&
        fileName.compare(fileName.size() - extension.size(), extension.size(), extension) == 0;
}
} // namespace

ExtractorUtil::ExtractorUtil(const std::string &filePath) : zipFile_(filePath) {}

ExtractorUtil::~ExtractorUtil() {}

bool ExtractorUtil::Init()
{
    if (!zipFile_.Open()) {
        HILOG_ERROR(HILOG_MODULE_APP, "zipfile open fail");
        return false;
    }
    initial_ = true;
    return true;
}

bool ExtractorUtil::ExtractFileByName(const std::string &fileName, std::ostream &dest) const
{
    if (!initial_) {
        return false;
    }
    if (!zipFile_.ExtractFile(fileName, dest)) {
        HILOG_ERROR(HILOG_MODULE_APP, "ExtractFile open fail");
        return false;
    }
    return true;
}

bool ExtractorUtil::ExtractFileToPath(const std::string &filePath, const std::string &fileName) const
{
    std::ofstream fileStream;
    fileStream.open(filePath, std::ios_base::out | std::ios_base::binary);
    if (!fileStream.is_open()) {
        HILOG_ERROR(HILOG_MODULE_APP, "ExtractFileToPath fileStream open fail");
        return false;
    }
    if ((!zipFile_.ExtractFile(fileName, fileStream)) || (!fileStream.good())) {
        fileStream.clear();
        fileStream.close();
        remove(filePath.c_str());
        return false;
    }
    fileStream.clear();
    fileStream.close();

    int fd = open(filePath.c_str(), O_RDWR, S_IRUSR | S_IWUSR);
    if (fd < 0) {
        HILOG_ERROR(HILOG_MODULE_APP, "ExtractFileToPath open fail");
        return false;
    }
    if (IsNativeExecutable(fileName) && fchmod(fd, NATIVE_EXECUTABLE_MODE) != 0) {
        HILOG_ERROR(HILOG_MODULE_APP, "ExtractFileToPath set native executable permission fail");
        close(fd);
        remove(filePath.c_str());
        return false;
    }
    fsync(fd);
    close(fd);
    return true;
}

const std::vector<std::string> &ExtractorUtil::GetZipFileNames() const
{
    return zipFile_.GetFileNames();
}
} // namespace OHOS