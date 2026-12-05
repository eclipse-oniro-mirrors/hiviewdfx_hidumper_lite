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

#ifndef HIDUMPER_H
#define HIDUMPER_H

#ifdef __cplusplus
#if __cplusplus
extern "C" {
#endif /* End of #if __cplusplus */
#endif /* End of #ifdef __cplusplus */

#define ONE_OF_ARGC_PARAMETERS           1
#define TWO_OF_ARGC_PARAMETERS           2
#define THREE_OF_ARGC_PARAMETERS         3
#define FOUR_OF_ARGC_PARAMETERS          4

#define BUF_SIZE_16                      16

struct HiDumperAdapter {
    int (*DumpAllMem)(void);
    int (*DumpSysInfo)(void);
    int (*DumpCpuUsage)(void);
    int (*DumpMemUsage)(void);
    int (*DumpTaskInfo)(void);
    int (*DumpFaultLog)(void);
    int (*DumpMemRegion)(unsigned long long addr, unsigned long long size);
};

int HiDumperRegisterAdapter(struct HiDumperAdapter *pAdapter);
unsigned int at_hidumper(unsigned int argc, const char **argv);

/**
 * Start the hidumper command and dump information by the input arguments
 *
 * @param argc, the number of arguments in args
 * @param args, the argument array, argv[0] can be "hidumper" itself
 * @param out, reserved for future use, not used currently
 * @return 0 if the command matched and the dump completed, -1 if not matched
 *
 */
int OH_Hidumper_StartCmd(int argc, const char *args[], char **out);

#ifdef __cplusplus
#if __cplusplus
}
#endif /* End of #if __cplusplus */
#endif /* End of #ifdef __cplusplus */

#endif /* End of #ifndef HIDUMPER_H */
