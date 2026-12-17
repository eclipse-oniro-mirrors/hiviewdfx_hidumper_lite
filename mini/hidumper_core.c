/*
 * Copyright (c) 2021-2026 Huawei Device Co., Ltd.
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
#include <securec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hidumper.h"

#ifndef LOSCFG_MEM_TASK_STAT
#define LOSCFG_MEM_TASK_STAT 1
#endif

#include "los_config.h"
#include "los_task.h"
#include "los_memory.h"

#ifdef KERNEL_TSK_LIMIT
#include "los_cpup.h"
#if defined(__has_include)
#if __has_include("menuconfig.h")
#include "menuconfig.h"
#endif
#endif
#endif

#if defined(LOSCFG_BASE_CORE_TSK_LIMIT)
#define HIDUMPER_TASK_LIMIT LOSCFG_BASE_CORE_TSK_LIMIT
#else
#define HIDUMPER_TASK_LIMIT 512U
#endif

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif
#endif

#define FAULT_ADDR          0x123
#define FAULT_VALUE         0x456
#define MEM_DUMP_MAX_SIZE   (1ULL * 1024 * 1024)
#ifndef HIDUMPER_MEM_DUMP_ALIGN_SIZE
#define HIDUMPER_MEM_DUMP_ALIGN_SIZE 4U
#endif
#ifndef MEM_DUMP_ADDR_MAX
#define MEM_DUMP_ADDR_MAX   ((unsigned long long)(~(UINTPTR)0))
#endif
#define SYS_INFO_HEADER     "********************* sys info *********************"
#define CPU_INFO_HEADER     "********************* cpu info *********************"
#define MEM_INFO_HEADER     "********************* mem info *********************"
#define TASK_INFO_HEADER    "********************* task info *********************"

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(array)   ((sizeof(array)) / (sizeof((array)[0])))
#endif

static int g_isAdapterRegistered = 0;
static struct HiDumperAdapter g_hidumperAdapter;

static void Usage(void)
{
    printf("usage:\r\n"
        "AT+HIDUMPER=                                dump cpu usage, memory usage and all tasks\r\n"
        "or:\r\n");
    printf("AT+HIDUMPER=-dc                             dump the cpu usage\r\n"
        "AT+HIDUMPER=-df                             dump the latest fault logs\r\n");
    printf("AT+HIDUMPER=-dm                             dump the memory usage\r\n"
        "AT+HIDUMPER=-dt                             dump all the tasks\r\n");
    printf("AT+HIDUMPER=-h                              help text for the tool\r\n"
        "AT+HIDUMPER=-ikc                            inject kernel crash\r\n");
    printf("AT+HIDUMPER=-m                              dump memory to stdout in hex format\r\n"
        "AT+HIDUMPER=-m,filepath                     dump memory to filepath in the device in hex format\r\n");
    printf("AT+HIDUMPER=-m,memstart,memsize             dump memory with starting address memstart(hex) and\r\n"
        "                                            size memsize(hex) to stdout in hex format\r\n");
    printf("AT+HIDUMPER=-m,memstart,memsize,filepath    dump memory with starting address memstart(hex) and\r\n"
        "                                            size memsize(hex) to filepath in the device in hex format\r\n");
}

static void DumpAllInfo(void)
{
    printf("%s\n", SYS_INFO_HEADER);
    g_hidumperAdapter.DumpSysInfo();
    printf("%s\n", CPU_INFO_HEADER);
    g_hidumperAdapter.DumpCpuUsage();
    printf("%s\n", MEM_INFO_HEADER);
    g_hidumperAdapter.DumpMemUsage();
    printf("%s\n", TASK_INFO_HEADER);
    g_hidumperAdapter.DumpTaskInfo();
}

static void InjectKernelCrash(void)
{
#ifdef OHOS_DEBUG
    int *ptr = (int *)FAULT_ADDR;
    *ptr = FAULT_VALUE;
#else
    printf("Unsupported!\n");
#endif
}

int HiDumperRegisterAdapter(struct HiDumperAdapter *pAdapter)
{
    if (pAdapter == NULL) {
        printf("Invalid pAdapter: %p\n", pAdapter);
        return -1;
    }

    if (pAdapter->DumpSysInfo == NULL ||
        pAdapter->DumpCpuUsage == NULL ||
        pAdapter->DumpMemUsage == NULL ||
        pAdapter->DumpTaskInfo == NULL ||
        pAdapter->DumpFaultLog == NULL ||
        pAdapter->DumpMemRegion == NULL ||
        pAdapter->DumpAllMem == NULL) {
            printf("Invalid adapter funcs!\n");
            return -1;
    }
    if (memcpy_s(&g_hidumperAdapter, sizeof(g_hidumperAdapter),
        pAdapter, sizeof(*pAdapter)) != EOK) {
            printf("memcpy_s is error\n");
    }
    g_isAdapterRegistered = 1;

    return 0;
}

#ifdef OHOS_DEBUG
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

static void DumpMemRegionByArgs(const char *startStr, const char *sizeStr)
{
    unsigned long long addr = 0;
    unsigned long long size = 0;

    if (ParseHexU64(startStr, &addr) != 0 || ParseHexU64(sizeStr, &size) != 0 ||
        size == 0 || size > MEM_DUMP_MAX_SIZE ||
        (addr % HIDUMPER_MEM_DUMP_ALIGN_SIZE) != 0 ||
        (size % HIDUMPER_MEM_DUMP_ALIGN_SIZE) != 0 ||
        addr > MEM_DUMP_ADDR_MAX ||
        (size - 1ULL) > (MEM_DUMP_ADDR_MAX - addr)) {
        printf("Invalid memstart or memsize: [%s] [%s]\r\n", startStr, sizeStr);
        Usage();
        return;
    }
    g_hidumperAdapter.DumpMemRegion(addr, size);
}
#endif

void ParameterMatching(int argc, const char *argv[])
{
    if (argc == 0) {
        DumpAllInfo();
    } else if (argc == ONE_OF_ARGC_PARAMETERS) {
        if (strcmp(argv[0], "-h") == 0) {
            Usage();
        } else if (strcmp(argv[0], "-dc") == 0) {
            printf("%s\n", CPU_INFO_HEADER);
            g_hidumperAdapter.DumpCpuUsage();
        } else if (strcmp(argv[0], "-df") == 0) {
            g_hidumperAdapter.DumpFaultLog();
        } else if (strcmp(argv[0], "-dm") == 0) {
            printf("%s\n", MEM_INFO_HEADER);
            g_hidumperAdapter.DumpMemUsage();
        } else if (strcmp(argv[0], "-dt") == 0) {
            printf("%s\n", TASK_INFO_HEADER);
            g_hidumperAdapter.DumpTaskInfo();
        } else if (strcmp(argv[0], "-ikc") == 0) {
            InjectKernelCrash();
        } else if (strcmp(argv[0], "-m") == 0) {
#ifdef OHOS_DEBUG
            g_hidumperAdapter.DumpAllMem();
#else
            printf("Unsupported!\n");
#endif
        } else {
            Usage();
        }
    } else if (argc == TWO_OF_ARGC_PARAMETERS && strcmp(argv[0], "-m") == 0) {
        printf("Unsupported!\n");
    } else if (argc == THREE_OF_ARGC_PARAMETERS) {
        if (strcmp(argv[0], "-m") == 0) {
#ifdef OHOS_DEBUG
            DumpMemRegionByArgs(argv[ONE_OF_ARGC_PARAMETERS], argv[TWO_OF_ARGC_PARAMETERS]);
#else
            printf("Unsupported!\n");
#endif
        } else {
            Usage();
        }
    } else if (argc == FOUR_OF_ARGC_PARAMETERS && strcmp(argv[0], "-m") == 0) {
        printf("Unsupported!\r\n");
    } else {
        Usage();
    }
}

unsigned int at_hidumper(unsigned int argc, const char **argv)
{
    if (g_isAdapterRegistered == 0) {
        printf("No adapter has been registered!\n");
        return 1;
    }

    ParameterMatching(argc, argv);

    return 0;
}

static void HidumperDumpUsage(void)
{
    printf("Usage:\n");
    printf("    AT+HIDUMPER=          dump cpu, memory and all tasks info.\n");
    printf("or:\n");
    printf("    AT+HIDUMPER=-dc       dump the cpu info.\n");
    printf("    AT+HIDUMPER=-dm       dump the memory info.\n");
    printf("    AT+HIDUMPER=-dt       dump all the tasks info.\n");
    printf("    AT+HIDUMPER=-h        help text for the tool.\n");
    printf("    hidumper -p           dump all the tasks info.\n");
    printf("    hidumper --cpuusage   dump the cpu info.\n");
    printf("    hidumper --mem        dump the memory info.\n");
}

static void HidumperDumpMemInfo(void)
{
    printf("%s\n", MEM_INFO_HEADER);
#ifdef KERNEL_TSK_LIMIT
    {
        LOS_MEM_POOL_STATUS status;

        (void)memset(&status, 0, sizeof(status));
        if (LOS_MemInfoGet(OS_SYS_MEM_ADDR, &status) != LOS_OK) {
            printf("LOS_MemInfoGet failed\n");
            return;
        }
        printf("pool size  used size  free size  max free node  used node  free node  water line\n");
        printf("%-9u  %-9u  %-9u  %-13u  %-9u  %-9u  %-9u\n",
            LOS_MemPoolSizeGet(OS_SYS_MEM_ADDR), status.uwTotalUsedSize, status.uwTotalFreeSize,
            status.uwMaxFreeNodeSize, status.uwUsedNodeNum, status.uwFreeNodeNum, status.uwUsageWaterLine);
    }
#else
    {
        VOID *pool = OS_SYS_MEM_ADDR;
        UINT32 total = LOS_MemPoolSizeGet(pool);
        UINT32 used = LOS_MemTotalUsedGet(pool);
        UINT32 freeSize = (used < total) ? (total - used) : 0;

        printf("pool size  used size  free size\n");
        printf("%-9u  %-9u  %-9u\n", total, used, freeSize);
    }
#endif
}

static void HidumperPrintCpup(const char *item, UINT32 usage)
{
    if (usage > 1000U) {
        printf("%s: N/A\n", item);
    } else {
        printf("%s: %u.%u\n", item, usage / 10, usage % 10);
    }
}

static void HidumperDumpCpuInfo(void)
{
    printf("%s\n", CPU_INFO_HEADER);
#ifdef KERNEL_TSK_LIMIT
    {
        TSK_INFO_S tskInfo;
        UINT32 taskId;

        (void)memset(&tskInfo, 0, sizeof(tskInfo));
        HidumperPrintCpup("system cpu usage since boot     ",
            LOS_HistorySysCpuUsage(CPUP_ALL_TIME));
        HidumperPrintCpup("system cpu usage since last 10s ",
            LOS_HistorySysCpuUsage(CPUP_LAST_MULIT_RECORD));
        HidumperPrintCpup("system cpu usage since last 1s  ",
            LOS_HistorySysCpuUsage(CPUP_LAST_ONE_RECORD));

        printf(" TID  usage(all)  usage(10s)  usage(1s)  name\n");
        for (taskId = 0; taskId < HIDUMPER_TASK_LIMIT; taskId++) {
            UINT32 uAll;
            UINT32 u10s;
            UINT32 u1s;

            if (LOS_TaskInfoGet(taskId, &tskInfo) != LOS_OK) {
                continue;
            }
            tskInfo.acName[sizeof(tskInfo.acName) - 1] = '\0';
            uAll = LOS_HistoryTaskCpuUsage(taskId, CPUP_ALL_TIME);
            u10s = LOS_HistoryTaskCpuUsage(taskId, CPUP_LAST_MULIT_RECORD);
            u1s = LOS_HistoryTaskCpuUsage(taskId, CPUP_LAST_ONE_RECORD);
            printf("%4u  %6u.%u  %6u.%u  %6u.%u  %s\n",
                taskId, uAll / 10, uAll % 10, u10s / 10, u10s % 10, u1s / 10, u1s % 10,
                tskInfo.acName);
        }
    }
#else
    printf("cpu usage not supported on this kernel\n");
#endif
}

static void HidumperDumpTaskInfo(void)
{
    TSK_INFO_S tskInfo;
    UINT32 taskId;

    (void)memset(&tskInfo, 0, sizeof(tskInfo));
    printf("%s\n", TASK_INFO_HEADER);
#ifdef KERNEL_TSK_LIMIT
    printf("TID  priority status  stackSize  stackCurUsed  stackPeakUsed  SP         TopOfStack"
        "  eventMask  semPtr       CPUUSE(all)  CPUUSE(10s)  CPUUSE(1s)  name\n");
#else
    printf("TID  priority status  stackSize  stackCurUsed  stackPeakUsed  name\n");
#endif
    for (taskId = 0; taskId < HIDUMPER_TASK_LIMIT; taskId++) {
        if (LOS_TaskInfoGet(taskId, &tskInfo) != LOS_OK) {
            continue;
        }
        tskInfo.acName[sizeof(tskInfo.acName) - 1] = '\0';
#ifdef KERNEL_TSK_LIMIT
        {
            UINT32 uAll;
            UINT32 u10s;
            UINT32 u1s;

            uAll = LOS_HistoryTaskCpuUsage(taskId, CPUP_ALL_TIME);
            u10s = LOS_HistoryTaskCpuUsage(taskId, CPUP_LAST_MULIT_RECORD);
            u1s = LOS_HistoryTaskCpuUsage(taskId, CPUP_LAST_ONE_RECORD);
            printf("%-4u %-8u 0x%-6x %-9u  %-12u  %-12u  0x%-8x  0x%-9x  0x%-8x  0x%-10x  "
                "%3u.%u      %3u.%u      %3u.%u    %s\n",
                tskInfo.uwTaskID, tskInfo.usTaskPrio, tskInfo.usTaskStatus, tskInfo.uwStackSize,
                tskInfo.uwCurrUsed, tskInfo.uwPeakUsed,
                (UINT32)tskInfo.uwSP, (UINT32)tskInfo.uwTopOfStack,
                tskInfo.uwEventMask, (UINT32)(UINTPTR)tskInfo.pTaskSem,
                uAll / 10, uAll % 10, u10s / 10, u10s % 10, u1s / 10, u1s % 10,
                tskInfo.acName);
        }
#else
        printf("%-4u %-8u 0x%-6x %-9u  %-12u  %-12u  %s\n",
            tskInfo.uwTaskID, tskInfo.usTaskPrio, tskInfo.usTaskStatus,
            tskInfo.uwStackSize, tskInfo.uwCurrUsed, tskInfo.uwPeakUsed,
            tskInfo.acName);
#endif
    }
}

static void HidumperDumpAllInfo(void)
{
    HidumperDumpCpuInfo();
    HidumperDumpMemInfo();
    HidumperDumpTaskInfo();
}

struct HidumperCmdEntry {
    const char *name;
    void (*func)(void);
};

static const struct HidumperCmdEntry g_hidumperCmdEntries[] = {
    { "dc",       HidumperDumpCpuInfo },
    { "cpuusage", HidumperDumpCpuInfo },
    { "dm",       HidumperDumpMemInfo },
    { "mem",      HidumperDumpMemInfo },
    { "dt",       HidumperDumpTaskInfo },
    { "p",        HidumperDumpTaskInfo },
    { "h",        HidumperDumpUsage },
    { "help",     HidumperDumpUsage },
};

int OH_Hidumper_StartCmd(int argc, const char *args[], char **out)
{
    (void)out;
    int i;
    size_t j;

    if (argc > 0 && args == NULL) {
        return -1;
    }

    for (i = 0; i < argc; i++) {
        const char *name = args[i];

        if (name == NULL) {
            continue;
        }
        while (*name == '-') {
            name++;
        }
        if (*name == '\0' || strcmp(name, "hidumper") == 0) {
            continue;
        }
        for (j = 0; j < ARRAY_SIZE(g_hidumperCmdEntries); j++) {
            if (strcmp(name, g_hidumperCmdEntries[j].name) == 0) {
                g_hidumperCmdEntries[j].func();
                return 0;
            }
        }
        HidumperDumpUsage();
        return -1;
    }
    HidumperDumpAllInfo();
    return 0;
}

#ifdef __cplusplus
#if __cplusplus
}
#endif
#endif