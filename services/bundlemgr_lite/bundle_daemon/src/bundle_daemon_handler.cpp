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

#include "bundle_daemon_handler.h"

#include <climits>
#include <cstring>
#include <dirent.h>
#ifdef _BMS_RESOURCE_SYMLINK_
#include <unistd.h>
#include <sys/stat.h>
#endif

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
#ifdef _BMS_RESOURCE_SYMLINK_
const std::string PRESET_RES_BASE = "/system/assets/";
const std::string RESOURCES_DIR_NAME = "resources";
const std::string ASSETS_PREFIX = "assets/";
const std::string RESOURCES_SEGMENT = "/resources/";
const std::string RESOURCES_INDEX_FILE = "resources.index";
const uint8_t BMS_RAND_STR_LEN = 15; // RAND_NUM(16) - 1 in bundle_installer.cpp
#endif
}

#ifdef _BMS_RESOURCE_SYMLINK_
int32_t ExtractHapFiles(const ExtractorUtil &extractorUtil, const std::string &codeDir,
                        bool hasPresetRes, const std::string &moduleName)
{
    if (codeDir.empty()) {
        PRINTE("BundleDaemonHandler", "ExtractHapFiles: codeDir is empty");
        return EC_NODIR;
    }
    // unzip one by one
    const std::vector<std::string> &fileNames = extractorUtil.GetZipFileNames();
    int32_t extractCount = 0;
    PRINTI("BundleDaemonHandler", "ExtractHapFiles: fileCount=%zu", fileNames.size());

    for (const auto &fileName : fileNames) {
        if (fileName.empty() || fileName[0] == '/' ||
            fileName.find("..") != std::string::npos ||
            fileName.find("./") != std::string::npos) {
            PRINTE("BundleDaemonHandler", "zip file is invalid!");
            return EC_NODIR;
        }
        if (fileName.back() == PATH_SEPARATOR) {
            continue;
        }
        if (hasPresetRes && !moduleName.empty()) {
            std::string resPrefix = ASSETS_PREFIX + moduleName + RESOURCES_SEGMENT;
            std::string idxPath = ASSETS_PREFIX + moduleName + "/" + RESOURCES_INDEX_FILE;
            if (fileName.rfind(resPrefix, 0) == 0 || fileName == idxPath) {
                continue;
            }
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
        extractCount++;
    }
    PRINTI("BundleDaemonHandler", "ExtractHapFiles: extracted=%d", extractCount);
    return EC_SUCCESS;
}

bool BundleDaemonHandler::CheckPresetResource(const char *codePath, const char *realHapPath)
{
    if (codePath == nullptr || realHapPath == nullptr) {
        return false;
    }
    std::string bundleName = ExtractBundleName(codePath);
    if (bundleName.empty()) {
        return false;
    }
    std::string presetResDir = PRESET_RES_BASE + bundleName + "/" + RESOURCES_DIR_NAME;
    if (strncmp(realHapPath, SYSTEM_HAP_PATH.c_str(), SYSTEM_HAP_PATH.length()) != 0 &&
        strncmp(realHapPath, THIRD_HAP_PATH.c_str(), THIRD_HAP_PATH.length()) != 0) {
        return false;
    }
    struct stat st = {};
    if (stat(presetResDir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
        return false;
    }
    DIR *dir = opendir(presetResDir.c_str());
    if (dir == nullptr) {
        return false;
    }
    bool dirEmpty = true;
    struct dirent *dp = nullptr;
    while ((dp = readdir(dir)) != nullptr) {
        if (strcmp(dp->d_name, ".") != 0 && strcmp(dp->d_name, "..") != 0) {
            dirEmpty = false;
            break;
        }
    }
    closedir(dir);
    if (dirEmpty) {
        return false;
    }
    if (access(presetResDir.c_str(), R_OK | X_OK) != 0) {
        return false;
    }
    std::string presetIndex = PRESET_RES_BASE + bundleName + "/" + RESOURCES_INDEX_FILE;
    struct stat idxSt = {};
    if (stat(presetIndex.c_str(), &idxSt) != 0 || !S_ISREG(idxSt.st_mode) ||
        access(presetIndex.c_str(), R_OK) != 0) {
        return false;
    }
    PRINTI("BundleDaemonHandler", "preset resources found: %s", presetResDir.c_str());
    return true;
}

std::string BundleDaemonHandler::ExtractBundleName(const char *codePath)
{
    if (codePath == nullptr) {
        return "";
    }
    std::string path(codePath);
    size_t runPos = path.find(HAP_CODE_PATH);
    if (runPos == std::string::npos) {
        return "";
    }
    std::string afterRun = path.substr(runPos + HAP_CODE_PATH.length());
    size_t sepPos = afterRun.find(PATH_SEPARATOR);
    std::string bundleName = (sepPos == std::string::npos) ? afterRun : afterRun.substr(0, sepPos);
    if (bundleName == ".." || bundleName == ".") {
        return "";
    }
    return bundleName;
}

std::string BundleDaemonHandler::ExtractModuleName(const char *codePath)
{
    if (codePath == nullptr) {
        return "";
    }
    std::string path(codePath);
    size_t runPos = path.find(HAP_CODE_PATH);
    if (runPos == std::string::npos) {
        return "";
    }
    std::string afterRun = path.substr(runPos + HAP_CODE_PATH.length());
    size_t firstSep = afterRun.find(PATH_SEPARATOR);
    if (firstSep == std::string::npos || firstSep + 1 >= afterRun.length()) {
        return "";
    }
    std::string afterBundle = afterRun.substr(firstSep + 1);
    size_t endPos = afterBundle.find(PATH_SEPARATOR);
    std::string moduleNameWithRand = (endPos == std::string::npos) ? afterBundle : afterBundle.substr(0, endPos);
    if (moduleNameWithRand.length() <= BMS_RAND_STR_LEN) {
        return "";
    }
    std::string moduleName = moduleNameWithRand.substr(0, moduleNameWithRand.length() - BMS_RAND_STR_LEN);
    if (moduleName.find(PATH_SEPARATOR) != std::string::npos || moduleName == ".." || moduleName == ".") {
        return "";
    }
    return moduleName;
}

bool CreateIndexSymlink(const std::string &bundleName, const std::string &moduleDir,
                        const std::string &linkTarget)
{
    if (bundleName.empty() || moduleDir.empty() || linkTarget.empty()) {
        return false;
    }
    std::string presetIndex = PRESET_RES_BASE + bundleName + "/" + RESOURCES_INDEX_FILE;
    struct stat idxSt = {};
    if (stat(presetIndex.c_str(), &idxSt) != 0 || !S_ISREG(idxSt.st_mode) ||
        access(presetIndex.c_str(), R_OK) != 0) {
        return true;
    }
    std::string indexLink = moduleDir + "/" + RESOURCES_INDEX_FILE;
    struct stat idxLinkStat = {};
    if (lstat(indexLink.c_str(), &idxLinkStat) == 0) {
        if (!S_ISLNK(idxLinkStat.st_mode)) {
            PRINTE("BundleDaemonHandler", "symlink: index target exists but not a symlink: %s", indexLink.c_str());
            remove(linkTarget.c_str());
            return false;
        }
        remove(indexLink.c_str());
    }
    if (symlink(presetIndex.c_str(), indexLink.c_str()) != 0) {
        PRINTE("BundleDaemonHandler", "symlink: index failed %s -> %s (errno=%d)",
               indexLink.c_str(), presetIndex.c_str(), errno);
        remove(linkTarget.c_str());
        return false;
    }
    return true;
}

bool BundleDaemonHandler::CreateResourceSymlink(const std::string &codeDir, const char *codePath)
{
    if (codePath == nullptr || codeDir.empty()) {
        return false;
    }
    std::string bundleName = ExtractBundleName(codePath);
    if (bundleName.empty()) {
        PRINTE("BundleDaemonHandler", "symlink: cannot extract bundleName from %s", codePath);
        return false;
    }
    std::string presetResDir = PRESET_RES_BASE + bundleName + "/" + RESOURCES_DIR_NAME;
    struct stat resSt = {};
    if (stat(presetResDir.c_str(), &resSt) != 0 || !S_ISDIR(resSt.st_mode) ||
        access(presetResDir.c_str(), R_OK | X_OK) != 0) {
        PRINTI("BundleDaemonHandler", "symlink: preset resources not found: %s", presetResDir.c_str());
        return false;
    }
    std::string moduleName = ExtractModuleName(codePath);
    if (moduleName.empty()) {
        PRINTE("BundleDaemonHandler", "symlink: cannot extract moduleName from %s", codePath);
        return false;
    }
    std::string moduleDir = codeDir + ASSETS_PREFIX + moduleName;
    if (access(moduleDir.c_str(), F_OK) != 0) {
        if (!BundleFileUtils::MkRecursiveDir(moduleDir.c_str(), true)) {
            PRINTE("BundleDaemonHandler", "symlink: create module dir failed: %s", moduleDir.c_str());
            return false;
        }
    }
    std::string linkTarget = moduleDir + "/" + RESOURCES_DIR_NAME;
    struct stat linkStat = {};
    if (lstat(linkTarget.c_str(), &linkStat) == 0) {
        if (!S_ISLNK(linkStat.st_mode)) {
            PRINTE("BundleDaemonHandler", "symlink: target exists but not a symlink: %s", linkTarget.c_str());
            return false;
        }
        remove(linkTarget.c_str());
    }
    if (symlink(presetResDir.c_str(), linkTarget.c_str()) != 0) {
        PRINTE("BundleDaemonHandler", "symlink: failed %s -> %s (errno=%d)",
               linkTarget.c_str(), presetResDir.c_str(), errno);
        return false;
    }
    return CreateIndexSymlink(bundleName, moduleDir, linkTarget);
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

    bool hasPresetRes = CheckPresetResource(codePath, realHapPath);
    std::string moduleName;
    if (hasPresetRes) {
        moduleName = ExtractModuleName(codePath);
        if (moduleName.empty()) {
            hasPresetRes = false;
        }
    }
    PRINTI("BundleDaemonHandler", "ExtractHap: hap=%s codePath=%s hasPresetRes=%d", hapPath, codePath, hasPresetRes);
    int32_t ret = ExtractHapFiles(extractorUtil, codeDir, hasPresetRes, moduleName);
    if (ret == EC_SUCCESS && hasPresetRes) {
        if (!CreateResourceSymlink(codeDir, codePath)) {
            PRINTI("BundleDaemonHandler", "symlink failed, fallback to full extraction");
            ret = ExtractHapFiles(extractorUtil, codeDir, false, "");
        }
    }
    PRINTI("BundleDaemonHandler", "ExtractHap: DONE ret=%d", ret);
    return ret;
}
#else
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
#endif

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
