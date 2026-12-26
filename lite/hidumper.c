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

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "securec.h"

#define HIDUMPER_DEVICE  "/dev/hidumper"
#define USER_FAULT_ADDR  0x3
#define USER_FAULT_VALUE 0x4
#define PATH_MAX_LEN     256

#define ONE_OF_ARGC_PARAMETERS           1
#define TWO_OF_ARGC_PARAMETERS           2
#define THREE_OF_ARGC_PARAMETERS         3
#define FOUR_OF_ARGC_PARAMETERS          4
#define FIVE_OF_ARGC_PARAMETERS          5

#define BUF_SIZE_16                      16
#define MEM_DUMP_MAX_SIZE                (8ULL * 1024 * 1024)
#ifndef HIDUMPER_MEM_DUMP_ALIGN_SIZE
#define HIDUMPER_MEM_DUMP_ALIGN_SIZE     4ULL
#endif
#ifndef MEM_DUMP_ADDR_MAX
#define MEM_DUMP_ADDR_MAX                ((unsigned long long)(~(uintptr_t)0))
#endif

enum MemDumpType {
    DUMP_TO_STDOUT,
    DUMP_REGION_TO_STDOUT,
    DUMP_TO_FILE,
    DUMP_REGION_TO_FILE
};

struct MemDumpParam {
    enum MemDumpType type;
    unsigned long long start;
    unsigned long long size;
    char filePath[PATH_MAX_LEN];
};

#define HIDUMPER_IOC_BASE            'd'
#define HIDUMPER_DUMP_ALL            _IO(HIDUMPER_IOC_BASE, 1)
#define HIDUMPER_CPU_USAGE           _IO(HIDUMPER_IOC_BASE, 2)
#define HIDUMPER_MEM_USAGE           _IO(HIDUMPER_IOC_BASE, 3)
#define HIDUMPER_TASK_INFO           _IO(HIDUMPER_IOC_BASE, 4)
#define HIDUMPER_INJECT_KERNEL_CRASH _IO(HIDUMPER_IOC_BASE, 5)
#define HIDUMPER_DUMP_FAULT_LOG      _IO(HIDUMPER_IOC_BASE, 6)
#define HIDUMPER_MEM_DATA            _IOW(HIDUMPER_IOC_BASE, 7, struct MemDumpParam)

static void Usage(void)
{
    printf("Usage:\n"
        "    hidumper                              dump cpu usage, memory usage and all tasks.\n"
        "or:\n"
        "    hidumper -dc                          dump the cpu usage.\n"
        "    hidumper -df                          dump the fault logs.\n"
        "    hidumper -dm                          dump the memory usage.\n"
        "    hidumper -dt                          dump all the tasks.\n"
        "    hidumper -h                           help text for the tool.\n"
        "    hidumper -ikc                         inject kernel crash for debug version.\n"
        "    hidumper -iuc                         inject user crash for debug version.\n");
    printf("    hidumper -m                           dump memory to stdout in hex format for debug version.\n"
        "    hidumper -m filepath                  dump memory to filepath in the device in hex format for "
        "debug version.\n"
        "    hidumper -m memstart memsize          dump memory with starting address memstart(hex) and\n"
        "                                          size memsize(hex) to stdout in hex format for debug version.\n"
        "    hidumper -m memstart memsize filepath dump memory with starting address memstart(hex) and\n"
        "                                          size memsize(hex) to filepath in hex format for debug version.\n");
}

static void ExecAction(int fd, unsigned int cmd)
{
    if (fd < 0) {
        printf("Invalid fd: %d\n", fd);
        return;
    }

    int ret = ioctl(fd, cmd, NULL);
    if (ret < 0) {
        printf("Failed to ioctl [%u], error [%s]\n", cmd, strerror(errno));
    }
}

static void DumpALLInfo(int fd)
{
    ExecAction(fd, HIDUMPER_DUMP_ALL);
}

static void DumpCpuUsage(int fd)
{
    ExecAction(fd, HIDUMPER_CPU_USAGE);
}

static void DumpMemUsage(int fd)
{
    ExecAction(fd, HIDUMPER_MEM_USAGE);
}

static void DumpTaskInfo(int fd)
{
    ExecAction(fd, HIDUMPER_TASK_INFO);
}

static void DumpMemData(int fd, struct MemDumpParam *param)
{
#ifdef OHOS_DEBUG
    int ret = ioctl(fd, HIDUMPER_MEM_DATA, param);
    if (ret < 0) {
        printf("Failed to ioctl [%s], error [%s]\n", HIDUMPER_DEVICE, strerror(errno));
    }
#else
    (void)fd;
    (void)param;
    printf("Unsupported!\n");
#endif
}

static void InjectKernelCrash(int fd)
{
#ifdef OHOS_DEBUG
    ExecAction(fd, HIDUMPER_INJECT_KERNEL_CRASH);
#else
    (void)fd;
    printf("Unsupported!\n");
#endif
}

static void DumpFaultLog(int fd)
{
    ExecAction(fd, HIDUMPER_DUMP_FAULT_LOG);
}

static void InjectUserCrash(void)
{
#ifdef OHOS_DEBUG
    *((int *)USER_FAULT_ADDR) = USER_FAULT_VALUE;
#else
    printf("Unsupported!\n");
#endif
}

static int ParseHexU64(const char *str, unsigned long long *value)
{
    char *endPtr = NULL;
    unsigned long long number = 0;

    if (str == NULL || value == NULL || *str == '\0') {
        return -1;
    }
    /* Accept hexadecimal digits only, reject signs and leading spaces. */
    if (*str == '+' || *str == '-' || *str == ' ' || *str == '\t') {
        return -1;
    }
    errno = 0;
    number = strtoull(str, &endPtr, BUF_SIZE_16);
    if (endPtr == str || *endPtr != '\0' || errno == ERANGE) {
        return -1;
    }
    *value = number;
    return 0;
}

static int SetMemRange(struct MemDumpParam *param, const char *startStr, const char *sizeStr)
{
    if (ParseHexU64(startStr, &param->start) != 0 || ParseHexU64(sizeStr, &param->size) != 0) {
        printf("Invalid memstart or memsize: [%s] [%s]\n", startStr, sizeStr);
        return -1;
    }
    if (param->size == 0 || param->size > MEM_DUMP_MAX_SIZE ||
        (param->start % HIDUMPER_MEM_DUMP_ALIGN_SIZE) != 0 ||
        (param->size % HIDUMPER_MEM_DUMP_ALIGN_SIZE) != 0 ||
        param->start > MEM_DUMP_ADDR_MAX ||
        (param->size - 1ULL) > (MEM_DUMP_ADDR_MAX - param->start)) {
        printf("Invalid mem dump range: start [0x%llx] size [0x%llx]\n", param->start, param->size);
        return -1;
    }
    return 0;
}

static int SetMemFilePath(struct MemDumpParam *param, const char *filePath)
{
    if (strncpy_s(param->filePath, sizeof(param->filePath),
        filePath, sizeof(param->filePath) - 1) != EOK) {
        printf("param.filePath is not enough or strncpy_s failed\n");
        return -1;
    }
    return 0;
}

static int HandleMemDump(int argc, const char *argv[], int fd)
{
    struct MemDumpParam param = {0};

    if (argc == TWO_OF_ARGC_PARAMETERS) {
        param.type = DUMP_TO_STDOUT;
    } else if (argc == THREE_OF_ARGC_PARAMETERS) {
        param.type = DUMP_TO_FILE;
        if (SetMemFilePath(&param, argv[TWO_OF_ARGC_PARAMETERS]) != 0) {
            return -1;
        }
    } else if (argc == FOUR_OF_ARGC_PARAMETERS) {
        param.type = DUMP_TO_STDOUT;
        if (SetMemRange(&param, argv[TWO_OF_ARGC_PARAMETERS], argv[THREE_OF_ARGC_PARAMETERS]) != 0) {
            return -1;
        }
    } else if (argc == FIVE_OF_ARGC_PARAMETERS) {
        param.type = DUMP_TO_FILE;
        if (SetMemRange(&param, argv[TWO_OF_ARGC_PARAMETERS], argv[THREE_OF_ARGC_PARAMETERS]) != 0) {
            return -1;
        }
        if (SetMemFilePath(&param, argv[FOUR_OF_ARGC_PARAMETERS]) != 0) {
            return -1;
        }
    } else {
        return -1;
    }

    DumpMemData(fd, &param);
    return 0;
}

int ParameterMatching(int argc, const char *argv[], int fd)
{
    if (argc == ONE_OF_ARGC_PARAMETERS) {
        DumpALLInfo(fd);
    } else if (argc == TWO_OF_ARGC_PARAMETERS && strcmp(argv[ONE_OF_ARGC_PARAMETERS], "-dc") == 0) {
        DumpCpuUsage(fd);
    } else if (argc == TWO_OF_ARGC_PARAMETERS && strcmp(argv[ONE_OF_ARGC_PARAMETERS], "-df") == 0) {
        DumpFaultLog(fd);
    } else if (argc == TWO_OF_ARGC_PARAMETERS && strcmp(argv[ONE_OF_ARGC_PARAMETERS], "-dm") == 0) {
        DumpMemUsage(fd);
    } else if (argc == TWO_OF_ARGC_PARAMETERS && strcmp(argv[ONE_OF_ARGC_PARAMETERS], "-dt") == 0) {
        DumpTaskInfo(fd);
    } else if (argc == TWO_OF_ARGC_PARAMETERS && strcmp(argv[ONE_OF_ARGC_PARAMETERS], "-ikc") == 0) {
        InjectKernelCrash(fd);
    } else if (argc == TWO_OF_ARGC_PARAMETERS && strcmp(argv[ONE_OF_ARGC_PARAMETERS], "-iuc") == 0) {
        InjectUserCrash();
    } else if (argc >= TWO_OF_ARGC_PARAMETERS && argc <= FIVE_OF_ARGC_PARAMETERS &&
        strcmp(argv[ONE_OF_ARGC_PARAMETERS], "-m") == 0) {
        return HandleMemDump(argc, argv, fd);
    } else {
        Usage();
    }
    return 0;
}

int main(int argc, const char *argv[])
{
    int fd = -1;
    fd = open(HIDUMPER_DEVICE, O_RDONLY);
    if (fd < 0) {
        printf("Failed to open [%s], error [%s]\n", HIDUMPER_DEVICE, strerror(errno));
        return -1;
    }

    int ret = ParameterMatching(argc, argv, fd);
    close(fd);
    return ret;
}
