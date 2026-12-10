/*
 * Copyright (c) 2021 Huawei Device Co., Ltd.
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
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <csignal>
#include <unistd.h>
#include <thread>
#include <sys/socket.h>
#include <sys/un.h>
#include "common.h"
#include "dump_manager_service.h"
#include "hilog_wrapper.h"

using OHOS::HiviewDFX::DumpManagerService;

namespace {
// Concurrent instance limit, slots are reserved in the kernel abstract socket namespace.
constexpr int MAX_INSTANCES = 32;
constexpr int SLOT_LIMIT_REACHED = -1;
constexpr int SLOT_ERROR = -2;

void SigHandler(int sig)
{
    if (sig == SIGINT) {
        std::thread([]() {
            char *argv[] = {
                const_cast<char *>("hidumper"),
                const_cast<char *>("--mem"),
                const_cast<char *>("SIGINT"),
            };
            int argc = sizeof(argv) / sizeof(argv[0]);
            int ret = DumpManagerService::GetInstance().Request(argc, argv, STDOUT_FILENO);
            _exit(ret);
        }).detach();
    }
}

// Reserve one instance slot by binding an abstract socket name.
// The slot is released by the kernel when the process exits (including crash).
// Returns the fd holding the slot, SLOT_LIMIT_REACHED if all slots are busy,
// or SLOT_ERROR when the slot cannot be reserved (fail open).
int AcquireInstanceSlot()
{
    for (int i = 0; i < MAX_INSTANCES; i++) {
        int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (fd < 0) {
            DUMPER_HILOGE(MODULE_COMMON, "create slot socket failed, errno:%{public}d", errno);
            return SLOT_ERROR;
        }
        struct sockaddr_un addr = {};
        addr.sun_family = AF_UNIX;
        addr.sun_path[0] = '\0'; // abstract namespace: name starts after the leading '\0'
        int nameLen = snprintf(addr.sun_path + 1, sizeof(addr.sun_path) - 1, "hidumper_%d", i);
        if (nameLen < 0 || static_cast<size_t>(nameLen) >= sizeof(addr.sun_path) - 1) {
            close(fd);
            continue;
        }
        socklen_t addrLen = static_cast<socklen_t>(offsetof(struct sockaddr_un, sun_path) + 1 + nameLen);
        if (bind(fd, reinterpret_cast<struct sockaddr *>(&addr), addrLen) == 0) {
            return fd;
        }
        if (errno != EADDRINUSE) {
            DUMPER_HILOGE(MODULE_COMMON, "bind slot failed, errno:%{public}d", errno);
            close(fd);
            return SLOT_ERROR;
        }
        close(fd);
    }
    return SLOT_LIMIT_REACHED;
}
} // namespace

int main(int argc, char *argv[])
{
    std::signal(SIGINT, SigHandler);
    int slotFd = AcquireInstanceSlot();
    if (slotFd == SLOT_LIMIT_REACHED) {
        DUMPER_HILOGE(MODULE_COMMON, "concurrent instance limit %{public}d reached", MAX_INSTANCES);
        fprintf(stderr, "hidumper: concurrent instance limit (%d) reached, please retry later.\n", MAX_INSTANCES);
        _exit(OHOS::HiviewDFX::DUMP_REQUEST_MAX);
    }
    // slotFd holds the slot until _exit() closes it, do not close it manually.
    int ret = DumpManagerService::GetInstance().Request(argc, argv, STDOUT_FILENO);
    _exit(ret);
}
