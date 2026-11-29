# SPDX-License-Identifier: GPL-2.0-only
ccflags-y += -I$(srctree)/drivers/gpu/drm/mediatek/mediatek_v2/

obj-$(CONFIG_TOUCHSCREEN_ILITEK_V3) += ilitek_ts.o

ilitek_ts-objs := \
	ilitek_v3.o \
	ilitek_v3_ic.o \
	ilitek_v3_touch.o \
	ilitek_v3_spi.o \
	ilitek_v3_hostdl.o \
	ilitek_v3_node.o \
	ilitek_v3_mtk.o
