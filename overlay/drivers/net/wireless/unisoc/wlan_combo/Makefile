# SPDX-License-Identifier: GPL-2.0-only

ccflags-y += -I$(src)
ccflags-y += -I$(src)/include
ccflags-y += -I$(src)/common
ccflags-y += -I$(src)/sc2355

sprd_wlan_combo-y := \
	wcn_wlan_compat.o \
	common/sprd_wlan.o \
	common/cfg80211.o \
	common/debug.o \
	common/delay_work.o \
	common/iface.o \
	common/msg.o \
	common/npi.o \
	common/report.o \
	common/apf.o \
	common/tdls.o \
	common/chr.o \
	sc2355/acs.o \
	sc2355/api_version.o \
	sc2355/cmdevt.o \
	sc2355/defrag.o \
	sc2355/hw_param.o \
	sc2355/init.o \
	sc2355/mm.o \
	sc2355/qos.o \
	sc2355/reorder.o \
	sc2355/rx.o \
	sc2355/scan.o \
	sc2355/tcp_ack.o \
	sc2355/tx.o \
	sc2355/fcc.o \
	sc2355/vendor.o \
	sc2355/rtt.o \
	sc2355/cpu_performance.o \
	sc2355/sdio.o

obj-$(CONFIG_UNISOC_WLAN_COMBO) += sprd_wlan_combo.o
