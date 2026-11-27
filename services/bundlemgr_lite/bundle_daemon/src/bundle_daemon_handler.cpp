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

#include "bundle_daemon_handler.h"

#include <climits>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

#include "bundle_daemon_log.h"
#include "bundle_file_utils.h"
#include "extractor_util.h"
#include "ohos_errno.h"

namespace OHOS {
namespace {
const char *PERMISSIONS_PATH = "/storage/app/etc/permissions/";
constexpr pid_t PMS_UID = 7;
constexpr pid_t PMS_GID = 7;
const std::string JSON_PATH = "/app/etc/";
const std::string HAP_CODE_PATH = "/app/run/";
const std::string HAP_DATA_PATH = "/app/data/";
const std::string SYSTEM_HAP_PATH = "/system/internal";
const std::string THIRD_HAP_PATH = "/system/external";
const std::string SDCARD = "/sdcard";
const std::string STORAGE = "/storage";
// bin file format constants, keep in sync with GtExtractorUtil
const uint8_t BIN_MAGIC_NUMBER = 0xBE;
constexpr int32_t BIN_INT_LENGTH = 4;
constexpr int32_t BIN_LONG_LENGTH = 8;
constexpr int32_t BIN_SHIFT_NUM = 8;
constexpr uint32_t BIN_COPY_BUFFER_SIZE = 4096;
constexpr mode_t BIN_FILE_MODE = 0644;

bool ReadBinBytes(int32_t fp, unsigned char *buf, int32_t len)
{
    if (fp < 0 || buf == nullptr || len <= 0) {
        return false;
    }
    int32_t total = 0;
    while (total < len) {
        int32_t ret = read(fp, buf + total, len - total);
        if (ret <= 0) {
            return false;
        }
        total += ret;
    }
    return true;
}

uint32_t ReadBinInt(int32_t fp)
{
    unsigned char buf[BIN_INT_LENGTH] = { 0 };
    if (!ReadBinBytes(fp, buf, BIN_INT_LENGTH)) {
        return UINT32_MAX;
    }
    uint32_t result = 0;
    for (int32_t i = 0; i < BIN_INT_LENGTH; i++) {
        result = (result << BIN_SHIFT_NUM) | static_cast<uint32_t>(buf[i]);
    }
    return result;
}

uint64_t ReadBinLong(int32_t fp)
{
    unsigned char buf[BIN_LONG_LENGTH] = { 0 };
    if (!ReadBinBytes(fp, buf, BIN_LONG_LENGTH)) {
        return 0;
    }
    uint64_t result = 0;
    for (int32_t i = 0; i < BIN_LONG_LENGTH; i++) {
        result = (result << BIN_SHIFT_NUM) | static_cast<uint64_t>(buf[i]);
    }
    return result;
}

char *ReadBinString(int32_t fp, uint32_t len)
{
    if (len > PATH_MAX) {
        return nullptr;
    }
    char *str = new (std::nothrow) char[len + 1];
    if (str == nullptr) {
        return nullptr;
    }
    if (len > 0 && !ReadBinBytes(fp, reinterpret_cast<unsigned char *>(str), static_cast<int32_t>(len))) {
        delete[] str;
        return nullptr;
    }
    str[len] = '\0';
    return str;
}

bool CopyBinFileData(int32_t fp, const std::string &filePath, uint64_t size)
{
    if (filePath.size() >= PATH_MAX) {
        return false;
    }
    int32_t dfp = open(filePath.c_str(), O_RDWR | O_CREAT | O_TRUNC, BIN_FILE_MODE);
    if (dfp < 0) {
        PRINTE("BundleDaemonHandler", "open bin dest file fail!");
        return false;
    }
    char *buf = new (std::nothrow) char[BIN_COPY_BUFFER_SIZE];
    if (buf == nullptr) {
        close(dfp);
        return false;
    }
    uint64_t remain = size;
    while (remain > 0) {
        uint32_t reading = (remain > BIN_COPY_BUFFER_SIZE) ? BIN_COPY_BUFFER_SIZE : static_cast<uint32_t>(remain);
        if (!ReadBinBytes(fp, reinterpret_cast<unsigned char *>(buf), static_cast<int32_t>(reading))) {
            PRINTE("BundleDaemonHandler", "read bin file data fail!");
            delete[] buf;
            close(dfp);
            return false;
        }
        int32_t ret = write(dfp, buf, reading);
        if (ret < 0 || static_cast<uint32_t>(ret) != reading) {
            PRINTE("BundleDaemonHandler", "write bin file data fail!");
            delete[] buf;
            close(dfp);
            return false;
        }
        remain -= reading;
    }
    delete[] buf;
    close(dfp);
    return true;
}

bool ReadBinHeader(int32_t fp)
{
    unsigned char magic = 0;
    if (read(fp, &magic, 1) != 1 || magic != BIN_MAGIC_NUMBER) {
        PRINTE("BundleDaemonHandler", "bin magic number is invalid!");
        return false;
    }
    uint32_t bundleNameLen = ReadBinInt(fp);
    std::unique_ptr<char[]> bundleName(ReadBinString(fp, bundleNameLen));
    if (bundleName == nullptr) {
        PRINTE("BundleDaemonHandler", "read bin bundleName fail!");
        return false;
    }
    return true;
}

int32_t ExtractBinEntries(int32_t fp, const std::string &codeDir)
{
    // An unreadable entry header marks the signature area or the end of the package.
    for (uint32_t nameLen = ReadBinInt(fp); nameLen != UINT32_MAX && nameLen != 0; nameLen = ReadBinInt(fp)) {
        std::unique_ptr<char[]> fileName(ReadBinString(fp, nameLen));
        if (fileName == nullptr) {
            break;
        }
        uint32_t pathLen = ReadBinInt(fp);
        std::unique_ptr<char[]> relativeFilePath(ReadBinString(fp, pathLen));
        if (relativeFilePath == nullptr) {
            break;
        }
        uint64_t fileSize = ReadBinLong(fp);
        if (fileSize == 0) {
            break;
        }
        // security check, entry with '..' is invalid, aligned with zip path check
        if (strstr(fileName.get(), "..") != nullptr || strstr(relativeFilePath.get(), "..") != nullptr) {
            PRINTE("BundleDaemonHandler", "bin entry is invalid!");
            return EC_INVALID;
        }
        std::string fileDir = codeDir + relativeFilePath.get();
        if (!fileDir.empty() && fileDir.back() != PATH_SEPARATOR) {
            fileDir += PATH_SEPARATOR;
        }
        if (!BundleFileUtils::MkRecursiveDir(fileDir.c_str(), true)) {
            PRINTE("BundleDaemonHandler", "create bin entry dir fail!");
            return EC_NODIR;
        }
        std::string filePath = fileDir + fileName.get();
        if (!CopyBinFileData(fp, filePath, fileSize)) {
            PRINTE("BundleDaemonHandler", "copy bin file data fail!");
            return EC_NODIR;
        }
    }
    return EC_SUCCESS;
}
}

int32_t BundleDaemonHandler::ExtractHap(const char *hapPath, const char *codePath)
{
    char realHapPath[PATH_MAX + 1] = { '\0' };
    if (hapPath == nullptr || realpath(hapPath, realHapPath) == nullptr) {
        PRINTE("BundleDaemonHandler", "realPath fail!");
        return EC_INVALID;
    }
    ExtractorUtil extractorUtil(realHapPath);
    if (!extractorUtil.Init()) {
        PRINTE("BundleDaemonHandler", "init fail!");
        return EC_NOINIT;
    }

    // check and mkdir code path
    if (!IsValideCodePath(codePath)) {
        return EC_INVALID;
    }
    if (!BundleFileUtils::RemoveFile(codePath)) {
        PRINTE("BundleDaemonHandler", "remove codePath fail!");
        return EC_NODIR;
    }
    std::string codeDir = std::string(codePath);
    if (codeDir.back() != PATH_SEPARATOR) {
        codeDir += PATH_SEPARATOR;
    }

    if (!BundleFileUtils::MkRecursiveDir(codeDir.c_str(), true)) {
        PRINTE("BundleDaemonHandler", "create codePath fail!");
        return EC_NODIR;
    }

    // unzip one by one
    const std::vector<std::string> &fileNames = extractorUtil.GetZipFileNames();
    for (const auto &fileName : fileNames) {
        if (fileName.find("..") != std::string::npos) {
            PRINTE("BundleDaemonHandler", "zip file is invalid!");
            return EC_NODIR;
        }
        if (fileName.back() == PATH_SEPARATOR) {
            continue;
        }
        const std::string dir = BundleFileUtils::GetPathDir(fileName);
        if (!dir.empty()) {
            std::string fileDir = codeDir + dir;
            if (!BundleFileUtils::MkRecursiveDir(fileDir.c_str(), false)) {
                PRINTE("BundleDaemonHandler", "create other dir fail!");
                return EC_NODIR;
            }
        }
        std::string filePath = codeDir + fileName;
        if (!extractorUtil.ExtractFileToPath(filePath, fileName)) {
            PRINTE("BundleDaemonHandler", "ExtractFileToPath fail!");
            return EC_NODIR;
        }
    }
    return EC_SUCCESS;
}

int32_t BundleDaemonHandler::ExtractBinHap(const char *binPath, const char *codePath)
{
    char realBinPath[PATH_MAX] = { '\0' };
    if (binPath == nullptr || realpath(binPath, realBinPath) == nullptr) {
        PRINTE("BundleDaemonHandler", "realPath fail!");
        return EC_INVALID;
    }
    // check and mkdir code path
    if (!IsValideCodePath(codePath)) {
        return EC_INVALID;
    }
    if (!BundleFileUtils::RemoveFile(codePath)) {
        PRINTE("BundleDaemonHandler", "remove codePath fail!");
        return EC_NODIR;
    }
    std::string codeDir = std::string(codePath);
    if (codeDir.back() != PATH_SEPARATOR) {
        codeDir += PATH_SEPARATOR;
    }
    if (!BundleFileUtils::MkRecursiveDir(codeDir.c_str(), true)) {
        PRINTE("BundleDaemonHandler", "create codePath fail!");
        return EC_NODIR;
    }

    int32_t fp = open(realBinPath, O_RDONLY);
    if (fp < 0) {
        PRINTE("BundleDaemonHandler", "open bin file fail!");
        return EC_NOFILE;
    }
    int32_t result = ReadBinHeader(fp) ? ExtractBinEntries(fp, codeDir) : EC_INVALID;
    close(fp);
    return result;
}

int32_t BundleDaemonHandler::RenameFile(const char *oldFile, const char *newFile)
{
    char realOldPath[PATH_MAX + 1] = { '\0' };
    if (oldFile == nullptr || realpath(oldFile, realOldPath) == nullptr) {
        PRINTE("BundleDaemonHandler", "realPath fail!");
        return EC_INVALID;
    }
    if (!(IsValideCodePath(realOldPath) && IsValideCodePath(newFile)) &&
        !(IsValideJsonPath(realOldPath) && IsValideJsonPath(newFile))) {
        PRINTE("BundleDaemonHandler", "file path is invalid");
        return EC_INVALID;
    }
    if (!BundleFileUtils::RenameFile(realOldPath, newFile)) {
        PRINTE("BundleDaemonHandler", "rename dir fail");
        return EC_NODIR;
    }
    return EC_SUCCESS;
}

int32_t BundleDaemonHandler::CreatePermissionDir()
{
    if (!BundleFileUtils::MkRecursiveDir(PERMISSIONS_PATH, false)) {
        PRINTE("BundleDaemonHandler", "mk dir fail");
        return EC_NODIR;
    }
    if (!BundleFileUtils::ChownFile(PERMISSIONS_PATH, PMS_UID, PMS_GID)) {
        PRINTE("BundleDaemonHandler", "chown permission path fail");
        return EC_PERMISSION;
    }
    return EC_SUCCESS;
}

int32_t BundleDaemonHandler::CreateDataDirectory(const char *dataPath, int32_t uid, int32_t gid, bool isChown)
{
    if (!IsValideDataPath(dataPath)) {
        PRINTE("BundleDaemonHandler", "bundleName is nullptr");
        return EC_INVALID;
    }
    std::string dataDir = std::string(dataPath);
    if (dataDir.back() != PATH_SEPARATOR) {
        dataDir += PATH_SEPARATOR;
    }

    if (!BundleFileUtils::IsExistDir(dataDir.c_str())) {
        if (!BundleFileUtils::MkOwnerDir(dataDir.c_str())) {
            PRINTE("BundleDaemonHandler", "create dataPath fail");
            return EC_NODIR;
        }
    }
    PRINTI("BundleDaemonClient", "uid is %{public}d, isChown is %{public}d", uid, isChown);
    if (isChown && !BundleFileUtils::ChownFile(dataDir.c_str(), uid, gid)) {
        PRINTE("BundleDaemonHandler", "chown file fail");
        return EC_NOFILE;
    }
    return EC_SUCCESS;
}

int32_t BundleDaemonHandler::RemoveInstallDirectory(const char *codePath, const char *dataPath, bool keepData)
{
    bool result = IsValideCodePath(codePath) && BundleFileUtils::RemoveFile(codePath);
    if (!keepData) {
        result = IsValideDataPath(dataPath) && BundleFileUtils::RemoveFile(dataPath) && result;
    }
    return result ? EC_SUCCESS : EC_NODIR;
}

int32_t BundleDaemonHandler::StoreContentToFile(const char *filePath, const void *buffer, uint32_t size)
{
    if (!IsValideJsonPath(filePath)) {
        PRINTE("BundleDaemonHandler", "store content file path invalid");
        return EC_NOFILE;
    }
    // mkdir root dir
    const std::string dir = BundleFileUtils::GetPathDir(filePath);
    if (dir.empty()) {
        PRINTE("BundleDaemonHandler", "store content file dir invalid");
        return EC_NODIR;
    }
    if (!BundleFileUtils::IsExistDir(dir.c_str())) {
        if (!BundleFileUtils::MkRecursiveDir(dir.c_str(), true)) {
            PRINTE("BundleDaemonHandler", "mkdir content json path fail");
            return EC_NODIR;
        }
    }

    if (!BundleFileUtils::WriteFile(filePath, buffer, size)) {
        PRINTE("BundleDaemonHandler", "save content to file fail");
        BundleFileUtils::RemoveFile(filePath);
        return EC_NODIR;
    }
    return EC_SUCCESS;
}

int32_t BundleDaemonHandler::MoveFile(const char *oldFile, const char *newFile)
{
    char realOldPath[PATH_MAX + 1] = { '\0' };
    if (oldFile == nullptr || realpath(oldFile, static_cast<char *>(realOldPath)) == nullptr) {
        PRINTE("BundleDaemonHandler", "realPath oldFile fail!");
        return EC_INVALID;
    }

    if (BundleFileUtils::IsExistFile(static_cast<char *>(realOldPath))) {
        if (!BundleFileUtils::RenameFile(static_cast<char *>(realOldPath), newFile)) {
            PRINTE("BundleDaemonHandler", "RenameFile fail!");
            return EC_FAILURE;
        }
        return EC_SUCCESS;
    }
    if (BundleFileUtils::IsExistFile(newFile)) {
        PRINTE("BundleDaemonHandler", "target file exist!");
        return EC_INVALID;
    }
    if (!BundleFileUtils::IsExistDir(newFile)) {
        BundleFileUtils::MkRecursiveDir(newFile, true);
    }

    DIR *dir = opendir(static_cast<char *>(realOldPath));
    if (dir == nullptr) {
        return EC_FAILURE;
    }

    dirent *ent;
    while ((ent = readdir(dir)) != nullptr) {
        if ((strcmp(ent->d_name, ".") == 0) || (strcmp(ent->d_name, "..")) == 0) {
            continue;
        }
        std::string oldFileName = std::string(realOldPath) + PATH_SEPARATOR + ent->d_name;
        if (BundleFileUtils::IsExistDir(oldFileName.c_str())) {
            continue;
        }
        std::string newFileName = std::string(newFile) + PATH_SEPARATOR + ent->d_name;
        if (!BundleFileUtils::RenameFile(oldFileName.c_str(), newFileName.c_str())) {
            PRINTW("BundleDaemonHandler", "RenameFile fail!");
        }
    }
    closedir(dir);
    BundleFileUtils::RemoveFile(static_cast<char *>(realOldPath));

    return EC_SUCCESS;
}

int32_t BundleDaemonHandler::RemoveFile(const char *filePath)
{
    char realFilePath[PATH_MAX + 1] = { '\0' };
    if (filePath == nullptr || realpath(filePath, realFilePath) == nullptr) {
        PRINTE("BundleDaemonHandler", "realPath fail!");
        return EC_INVALID;
    }
    if (!IsValideJsonPath(realFilePath) && !IsValideSystemPath(realFilePath) &&
        !IsValideCodePath(realFilePath)) {
        PRINTE("BundleDaemonHandler", "file path is invalid");
        return EC_INVALID;
    }
    if (!BundleFileUtils::RemoveFile(realFilePath)) {
        PRINTE("BundleDaemonHandler", "clear content to file fail");
        return EC_NODIR;
    }
    return EC_SUCCESS;
}

bool BundleDaemonHandler::IsValideCodePath(const char *codePath)
{
    if (codePath == nullptr) {
        return false;
    }
    return BundleFileUtils::IsValidPath(STORAGE + HAP_CODE_PATH, codePath) ||
        BundleFileUtils::IsValidPath(SDCARD + HAP_CODE_PATH, codePath);
}

bool BundleDaemonHandler::IsValideDataPath(const char *dataPath)
{
    if (dataPath == nullptr) {
        return false;
    }
    return BundleFileUtils::IsValidPath(STORAGE + HAP_DATA_PATH, dataPath) ||
        BundleFileUtils::IsValidPath(SDCARD + HAP_DATA_PATH, dataPath);
}

bool BundleDaemonHandler::IsValideJsonPath(const char *jsonPath)
{
    if (jsonPath == nullptr) {
        return false;
    }
    return BundleFileUtils::IsValidPath(STORAGE + JSON_PATH, jsonPath);
}

bool BundleDaemonHandler::IsValideSystemPath(const char *path)
{
    if (path == nullptr) {
        return false;
    }
    return BundleFileUtils::IsValidPath(SYSTEM_HAP_PATH, path) ||
        BundleFileUtils::IsValidPath(THIRD_HAP_PATH, path);
}
} // OHOS
