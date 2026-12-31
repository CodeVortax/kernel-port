// SPDX-License-Identifier: GPL-2.0-only
/*
 * Open-source compatibility layer between the SC2355 SDIO WLAN service
 * driver and unisoc_wcn_core (RMX3830 / UMS9230).
 *
 * Only the SDIO transport is supported here.  PCIe/SIPC and SC2332 entry
 * points exist as link stubs because the vendor sources retain those code
 * paths behind runtime hw_type branches.
 */
#include <linux/atomic.h>
#include <linux/errno.h>
#include <linux/module.h>
#include <linux/notifier.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/types.h>

#include "include/wcn_bus.h"
#include "include/marlin_platform.h"
#include "common/hif.h"
#include "sc2355/sc2355_intf.h"
#include "sc2355/pcie.h"
#include "sc2355/sipc.h"
#include "sc2355/sipc_buf.h"
#include "sc2355/hw_sipc_param.h"

#define WCN_M3L_CHIPID_REG	0x4083c208u

ATOMIC_NOTIFIER_HEAD(wcn_reset_notifier_list);
ATOMIC_NOTIFIER_HEAD(modem_n79_notifier_list);

static bool wcn_wlan_asserted;
static bool wcn_wlan_ini_pending = true;
static bool wcn_wlan_session_valid;
static u32 wcn_wlan_session_seen;
static unsigned int wcn_wlan_carddump_status;
static int wcn_wlan_power_status = 1;

static void wcn_wlan_sync_attach_state(void)
{
	bool attached = unisoc_wcn_core_is_attached();
	u32 session = unisoc_wcn_core_attach_generation();

	if (!attached) {
		if (wcn_wlan_session_valid) {
			wcn_wlan_ini_pending = true;
			wcn_wlan_session_valid = false;
			wcn_wlan_asserted = false;
		}
		return;
	}

	if (!wcn_wlan_session_valid || session != wcn_wlan_session_seen) {
		wcn_wlan_ini_pending = true;
		wcn_wlan_session_seen = session;
		wcn_wlan_session_valid = true;
		wcn_wlan_asserted = false;
	}
}

static int wcn_wlan_preinit(void)
{
	return 0;
}

static void wcn_wlan_bus_deinit(void)
{
	/* The core lifetime is owned by unisoc_wcn_boot, not the WLAN driver. */
}

static int wcn_wlan_chn_init(struct mchn_ops_t *ops)
{
	return unisoc_wcn_core_register_channel(ops);
}

static int wcn_wlan_chn_deinit(struct mchn_ops_t *ops)
{
	return unisoc_wcn_core_unregister_channel(ops);
}

static enum wcn_hard_intf_type wcn_wlan_get_hwintf_type(void)
{
	return HW_TYPE_SDIO;
}

static int wcn_wlan_get_bus_status(void)
{
	wcn_wlan_sync_attach_state();
	return unisoc_wcn_core_is_attached() ? WCN_BUS_UP : WCN_BUS_DOWN;
}

static int wcn_wlan_list_alloc(int chn, struct mbuf_t **head,
			       struct mbuf_t **tail, int *num)
{
	return unisoc_wcn_core_alloc_mbuf(chn, head, tail, num);
}

static int wcn_wlan_list_free(int chn, struct mbuf_t *head,
			      struct mbuf_t *tail, int num)
{
	return unisoc_wcn_core_free_mbuf(chn, head, tail, num);
}

static int wcn_wlan_push_list(int chn, struct mbuf_t *head,
			      struct mbuf_t *tail, int num)
{
	return unisoc_wcn_core_push_list(chn, head, tail, num);
}

static int wcn_wlan_push_list_direct(int chn, struct mbuf_t *head,
				     struct mbuf_t *tail, int num)
{
	return unisoc_wcn_core_push_list_direct(chn, head, tail, num);
}

static int wcn_wlan_direct_read(unsigned int addr, void *buf, unsigned int len)
{
	return unisoc_wcn_core_dt_read(addr, buf, len);
}

static int wcn_wlan_direct_write(unsigned int addr, void *buf, unsigned int len)
{
	return unisoc_wcn_core_dt_write(addr, buf, len);
}

static int wcn_wlan_read_l(unsigned int addr, void *buf)
{
	u32 val;
	int ret;

	if (!buf)
		return -EINVAL;
	ret = unisoc_wcn_core_readl(addr, &val);
	if (!ret)
		*(u32 *)buf = val;
	return ret;
}

static int wcn_wlan_write_l(unsigned int addr, void *buf)
{
	if (!buf)
		return -EINVAL;
	return unisoc_wcn_core_writel(addr, *(u32 *)buf);
}

static int wcn_wlan_readbyte(unsigned int addr, unsigned char *val)
{
	u8 v;
	int ret;

	if (!val)
		return -EINVAL;
	ret = unisoc_wcn_core_aon_readb(addr, &v);
	if (!ret)
		*val = v;
	return ret;
}

static int wcn_wlan_writebyte(unsigned int addr, unsigned char val)
{
	return unisoc_wcn_core_aon_writeb(addr, val);
}

static int wcn_wlan_update_bits(unsigned int reg, unsigned int mask,
				unsigned int val)
{
	u32 tmp;
	int ret;

	ret = unisoc_wcn_core_readl(reg, &tmp);
	if (ret)
		return ret;
	tmp = (tmp & ~mask) | (val & mask);
	return unisoc_wcn_core_writel(reg, tmp);
}

static int wcn_wlan_get_pm_policy(void)
{
	return 0;
}

static int wcn_wlan_set_pm_policy(enum sub_sys subsys, enum wcn_bus_pm_state state)
{
	return 0;
}

static unsigned int wcn_wlan_get_carddump_status(void)
{
	return wcn_wlan_carddump_status;
}

static void wcn_wlan_set_carddump_status(unsigned int flag)
{
	wcn_wlan_carddump_status = flag;
}

static unsigned long long wcn_wlan_get_rx_total_cnt(void)
{
	return 0;
}

static int wcn_wlan_runtime_get(void)
{
	return 0;
}

static int wcn_wlan_runtime_put(void)
{
	return 0;
}

static int wcn_wlan_start_wcn(enum wcn_sub_sys subsys)
{
	return start_marlin(subsys);
}

static int wcn_wlan_stop_wcn(enum wcn_sub_sys subsys)
{
	return stop_marlin(subsys);
}

static void wcn_wlan_debug_point_show(void)
{
}

static int wcn_wlan_pm_qos(unsigned int mode, bool set)
{
	return 0;
}

static bool wcn_wlan_is_suspended(bool important)
{
	return false;
}

static struct sprdwcn_bus_ops wcn_wlan_bus_ops = {
	.preinit = wcn_wlan_preinit,
	.deinit = wcn_wlan_bus_deinit,
	.chn_init = wcn_wlan_chn_init,
	.chn_deinit = wcn_wlan_chn_deinit,
	.get_hwintf_type = wcn_wlan_get_hwintf_type,
	.get_bus_status = wcn_wlan_get_bus_status,
	.list_alloc = wcn_wlan_list_alloc,
	.list_free = wcn_wlan_list_free,
	.push_list = wcn_wlan_push_list,
	.push_list_direct = wcn_wlan_push_list_direct,
	.direct_read = wcn_wlan_direct_read,
	.direct_write = wcn_wlan_direct_write,
	.readbyte = wcn_wlan_readbyte,
	.writebyte = wcn_wlan_writebyte,
	.write_l = wcn_wlan_write_l,
	.read_l = wcn_wlan_read_l,
	.update_bits = wcn_wlan_update_bits,
	.get_pm_policy = wcn_wlan_get_pm_policy,
	.set_pm_policy = wcn_wlan_set_pm_policy,
	.get_carddump_status = wcn_wlan_get_carddump_status,
	.set_carddump_status = wcn_wlan_set_carddump_status,
	.get_rx_total_cnt = wcn_wlan_get_rx_total_cnt,
	.runtime_get = wcn_wlan_runtime_get,
	.runtime_put = wcn_wlan_runtime_put,
	.start_wcn = wcn_wlan_start_wcn,
	.stop_wcn = wcn_wlan_stop_wcn,
	.debug_point_show = wcn_wlan_debug_point_show,
	.pm_qos = wcn_wlan_pm_qos,
	.is_suspended = wcn_wlan_is_suspended,
};

struct sprdwcn_bus_ops *get_wcn_bus_ops(void)
{
	return &wcn_wlan_bus_ops;
}

void module_bus_init(void)
{
}

void module_bus_deinit(void)
{
}

bool wcn_is_assert(void)
{
	return wcn_wlan_asserted;
}

void wcn_assert_interface(enum wcn_source_type type, char *str)
{
	wcn_wlan_asserted = true;
	pr_err("unisoc-wlan: assert (source=%d): %s\n", type,
	       str ? str : "(null)");
	atomic_notifier_call_chain(&wcn_reset_notifier_list, 0, NULL);
}

void wcn_assert_interface_async(enum wcn_source_type type, char *str)
{
	wcn_assert_interface(type, str);
}

void mdbg_assert_interface(char *str)
{
	wcn_assert_interface(WCN_SOURCE_WCN, str);
}

bool wcn_push_list_condition_check(struct mbuf_t *head, struct mbuf_t *tail,
				   int num)
{
	return true;
}

bool wcn_is_power_busy(void)
{
	return false;
}

int sprd_wlan_power_status_sync(int option, int value)
{
	wcn_wlan_power_status = value;
	return 0;
}

void mdbg_device_lock_notify(void)
{
}

void mdbg_device_unlock_notify(void)
{
}

void wcn_pm_qos_enable(void)
{
}

void wcn_pm_qos_disable(void)
{
}

void wcn_pm_qos_reset(void)
{
}

void gnss_hold_cpu(void)
{
}

int wcn_check_module_status(u32 subsys)
{
	return 0;
}

int wcn_thread_setattr(unsigned int dir, struct sched_attr *attr)
{
	return 0;
}

enum wcn_chip_id_type wcn_get_chip_type(void)
{
	u32 val;

	if (!unisoc_wcn_core_is_attached())
		return WCN_CHIP_ID_INVALID;
	if (unisoc_wcn_core_readl(WCN_M3L_CHIPID_REG, &val))
		return WCN_CHIP_ID_INVALID;
	if (val < 0x2355b000u || val > 0x2355b003u)
		return WCN_CHIP_ID_INVALID;
	return WCN_CHIP_ID_AA + (val - 0x2355b000u);
}

const char *wcn_get_chip_name(void)
{
	switch (wcn_get_chip_type()) {
	case WCN_CHIP_ID_AA:
		return "Marlin3Lite_AA_0x2355B000";
	case WCN_CHIP_ID_AB:
		return "Marlin3Lite_AB_0x2355B001";
	case WCN_CHIP_ID_AC:
		return "Marlin3Lite_AC_0x2355B002";
	case WCN_CHIP_ID_AD:
		return "Marlin3Lite_AD_0x2355B003";
	default:
		return "unknown";
	}
}

int start_marlin(enum wcn_sub_sys subsys)
{
	wcn_wlan_sync_attach_state();
	if (!unisoc_wcn_core_is_attached())
		return -ENODEV;
	if (subsys != MARLIN_WIFI)
		return -EINVAL;
	wcn_wlan_power_status = 1;
	return 0;
}

int stop_marlin(enum wcn_sub_sys subsys)
{
	/*
	 * The boot driver owns core power and detach.  The WLAN probe powers
	 * the service down after its initial INI download; do not detach the
	 * transport there.
	 */
	if (subsys != MARLIN_WIFI)
		return -EINVAL;
	wcn_wlan_power_status = 0;
	return 0;
}

int cali_ini_need_download(enum wcn_sub_sys subsys)
{
	wcn_wlan_sync_attach_state();
	if (subsys != MARLIN_WIFI)
		return 1;
	return wcn_wlan_ini_pending ? 1 : 0;
}

void cali_ini_download_done(enum wcn_sub_sys subsys)
{
	if (subsys == MARLIN_WIFI)
		wcn_wlan_ini_pending = false;
}

/*
 * Link stubs for service paths that are compiled into the shared SC2355
 * sources but never selected on the C51 SDIO hardware.
 */
int get_wifi_config_param(struct sprd_priv *priv, struct merl_wifi_conf_t *p)
{
	return -EOPNOTSUPP;
}

int sc2355_tx_free_pcie_data(unsigned char *data)
{
	return -EOPNOTSUPP;
}

int sc2355_tx_free_sipc_data(unsigned char *data)
{
	return -EOPNOTSUPP;
}

void sc2355_pcie_dump_addr(struct sprd_hif *hif) { }
void sc2355_pcie_event_sta_lut(struct sprd_vif *vif, u8 *data, u16 len) { }
void sc2355_sipc_event_sta_lut(struct sprd_vif *vif, u8 *data, u16 len) { }
void sc2355_pcie_handle_pop_list(void *data) { }
void sc2355_sipc_handle_pop_list(void *data) { }
void sc2355_pcie_set_coex_bt_on_off(u8 action) { }
void sc2355_sipc_set_coex_bt_on_off(u8 action) { }
void sc2355_pcie_tx_addr_trans_free(struct sprd_hif *hif) { }
void sc2355_sipc_tx_addr_trans_free(struct sprd_hif *hif) { }

unsigned short sc2355_pcie_get_data_csum(void *entry, void *data)
{
	return 0;
}

unsigned short sc2355_sipc_get_data_csum(void *entry, void *data)
{
	return 0;
}

void sc2355_pcie_rx_work_queue(struct work_struct *work) { }

int sc2355_sipc_rx_work_queue(void *data)
{
	return -EOPNOTSUPP;
}

int sipc_rx_mm_buf_to_skb(struct sprd_hif *hif, struct sk_buff *skb)
{
	return -EOPNOTSUPP;
}

void sc2355_pcie_handle_tx_return(struct sprd_hif *hif,
				  struct sprd_msg_list *list,
				  int send_num, int ret) { }
void sc2355_sipc_handle_tx_return(struct sprd_hif *hif,
				  struct sprd_msg_list *list,
				  int send_num, int ret) { }

int sc2355_pcie_fc_get_send_num(struct sprd_hif *hif,
			       enum sprd_mode mode, int data_num)
{
	return -EOPNOTSUPP;
}

int sc2355_sipc_fc_get_send_num(struct sprd_hif *hif,
			       enum sprd_mode mode, int data_num)
{
	return -EOPNOTSUPP;
}

int sc2355_pcie_fc_test_send_num(struct sprd_hif *hif,
				enum sprd_mode mode, int data_num)
{
	return -EOPNOTSUPP;
}

int sc2355_sipc_fc_test_send_num(struct sprd_hif *hif,
				enum sprd_mode mode, int data_num)
{
	return -EOPNOTSUPP;
}

int sc2355_pcie_hif_tx_list(struct sprd_hif *hif,
			    struct list_head *tx_list,
			    struct list_head *tx_list_head,
			    int tx_count, int ac_index, u8 coex_bt_on)
{
	return -EOPNOTSUPP;
}

int sc2355_sipc_hif_tx_list(struct sprd_hif *hif,
			    struct list_head *tx_list,
			    struct list_head *tx_list_head,
			    int tx_count, int ac_index, u8 coex_bt_on)
{
	return -EOPNOTSUPP;
}

int sc2355_pcie_tx_cmd(struct sprd_hif *hif, unsigned char *data, int len)
{
	return -EOPNOTSUPP;
}

int sc2355_sipc_tx_cmd(struct sprd_hif *hif, unsigned char *data, int len)
{
	return -EOPNOTSUPP;
}

void sipc_mm_rx_buf_flush(struct sprd_hif *hif) { }
struct sipc_buf_node *sipc_rx_alloc_node_buf(struct sprd_hif *hif)
{
	return NULL;
}
void sipc_free_node_buf(struct sipc_buf_node *node,
			struct sprd_msg_list *list) { }
void sipc_queue_node_buf(struct sipc_buf_node *node,
			 struct sprd_msg_list *list) { }
