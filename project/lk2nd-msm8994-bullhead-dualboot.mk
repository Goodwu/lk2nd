# SPDX-License-Identifier: BSD-3-Clause
TARGET := msm8994
LK2ND_BULLHEAD_DUALBOOT := 1
LK2ND_ADTBS := msm8992-lg-bullhead-rev10.dtb
LK2ND_DISPLAY := cont-splash
LK2ND_PARTITION_SIZE :=
include lk2nd/project/lk2nd.mk

# The boot reader consumes offsets against the unsplit GPT entry.
DEFINES += LK2ND_BULLHEAD_DUALBOOT=1
DEFINES := $(filter-out FASTBOOT_HELP=1,$(DEFINES))
MODULES := $(filter-out lk2nd/boot lk2nd/device/menu lk2nd/fastboot lk2nd/fastboot/debug,$(MODULES))
