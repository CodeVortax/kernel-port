# SPDX-License-Identifier: GPL-2.0
obj-$(CONFIG_TOUCHSCREEN_FOCALTECH_FT8057P) += focaltech_ft8057p.o

focaltech_ft8057p-y := \
	focaltech_core.o \
	focaltech_spi_v2.o \
	focaltech_esdcheck.o \
	focaltech_ex_fun.o \
	focaltech_ex_mode.o \
	focaltech_flash_spi.o \
	focaltech_gesture.o \
	focaltech_point_report_check.o \
	focaltech_test.o \
	focaltech_test_ft8057p.o \
	focaltech_test_ini.o

ccflags-y += -DDEBUG
