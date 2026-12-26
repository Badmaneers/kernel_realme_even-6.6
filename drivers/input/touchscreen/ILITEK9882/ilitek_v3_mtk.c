/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2019 MediaTek Inc.
 * Linux 6.6 MTK DRM v2 & standard SPI/GPIO integration for Ilitek V3 TDDI.
 */

#include "ilitek_v3.h"

#define DTS_INT_GPIO		"ilitek,irq-gpio"
#define DTS_RESET_GPIO		"ilitek,reset-gpio"

#if IS_ENABLED(CONFIG_TOUCHPANEL_NOTIFY)
extern int (*tp_gesture_enable_notifier)(unsigned int tp_index);

static int ili_tp_gesture_enable_flag(unsigned int tp_index)
{
	return (ilits && ilits->gesture) ? 1 : 0;
}
#endif

static struct proc_dir_entry *ili_touchpanel_dir;
static struct proc_dir_entry *ili_double_tap_entry;
static struct proc_dir_entry *ili_double_tap_indep_entry;

static void ili_gesture_apply_mask(u32 mask)
{
	if (!ilits)
		return;

	ilits->gesture_enable_indep = mask;
	ilits->gesture = (mask != 0) ? ENABLE : DISABLE;

	ilits->ges_sym.double_tap = (mask & BIT(ILI_GESTURE_DOUBLETAP)) ? ENABLE : DISABLE;
	ilits->ges_sym.alphabet_V = (mask & BIT(ILI_GESTURE_UP_VEE)) ? ENABLE : DISABLE;
	ilits->ges_sym.alphabet_O = (mask & BIT(ILI_GESTURE_CIRCLE)) ? ENABLE : DISABLE;
	ilits->ges_sym.alphabet_line_2_right = (mask & BIT(ILI_GESTURE_L2R_SWIP)) ? ENABLE : DISABLE;
	ilits->ges_sym.alphabet_line_2_left = (mask & BIT(ILI_GESTURE_R2L_SWIP)) ? ENABLE : DISABLE;
	ilits->ges_sym.alphabet_line_2_bottom = (mask & BIT(ILI_GESTURE_U2D_SWIP)) ? ENABLE : DISABLE;
	ilits->ges_sym.alphabet_line_2_top = (mask & BIT(ILI_GESTURE_D2U_SWIP)) ? ENABLE : DISABLE;
	ilits->ges_sym.alphabet_m = (mask & BIT(ILI_GESTURE_M)) ? ENABLE : DISABLE;
	ilits->ges_sym.alphabet_w = (mask & BIT(ILI_GESTURE_W)) ? ENABLE : DISABLE;
}

static int ili_double_tap_show(struct seq_file *m, void *v)
{
	seq_printf(m, "%d\n", (ilits && ilits->gesture) ? 1 : 0);
	return 0;
}

static int ili_double_tap_open(struct inode *inode, struct file *file)
{
	return single_open(file, ili_double_tap_show, NULL);
}

static ssize_t ili_double_tap_write(struct file *file, const char __user *buffer,
				    size_t count, loff_t *pos)
{
	char buf[8] = {0};
	u32 mask = ilits ? ilits->gesture_enable_indep : 0;
	bool enabled;

	if (!ilits || count == 0 || count >= sizeof(buf))
		return count;

	if (copy_from_user(buf, buffer, count))
		return -EFAULT;

	enabled = (buf[0] == '1');
	if (enabled)
		mask |= BIT(ILI_GESTURE_DOUBLETAP);
	else
		mask &= ~BIT(ILI_GESTURE_DOUBLETAP);

	ili_gesture_apply_mask(mask);
	ILI_INFO("double tap gesture %s (indep=0x%x)\n",
		 enabled ? "enabled" : "disabled", mask);
	return count;
}

static const struct proc_ops ili_double_tap_proc_ops = {
	.proc_open    = ili_double_tap_open,
	.proc_read    = seq_read,
	.proc_write   = ili_double_tap_write,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static int ili_double_tap_indep_show(struct seq_file *m, void *v)
{
	seq_printf(m, "%x\n", ilits ? ilits->gesture_enable_indep : 0);
	return 0;
}

static int ili_double_tap_indep_open(struct inode *inode, struct file *file)
{
	return single_open(file, ili_double_tap_indep_show, NULL);
}

static ssize_t ili_double_tap_indep_write(struct file *file, const char __user *buffer,
					  size_t count, loff_t *pos)
{
	char buf[16] = {0};
	int value = 0;

	if (!ilits || count == 0 || count >= sizeof(buf))
		return count;

	if (copy_from_user(buf, buffer, count))
		return -EFAULT;

	if (sscanf(buf, "%d", &value) != 1)
		return -EINVAL;

	ili_gesture_apply_mask((u32)value);
	ILI_INFO("gesture_enable_indep=0x%x\n", ilits->gesture_enable_indep);
	return count;
}

static const struct proc_ops ili_double_tap_indep_proc_ops = {
	.proc_open    = ili_double_tap_indep_open,
	.proc_read    = seq_read,
	.proc_write   = ili_double_tap_indep_write,
	.proc_lseek   = seq_lseek,
	.proc_release = single_release,
};

static void ili_gesture_proc_init(void)
{
	ili_touchpanel_dir = proc_mkdir("touchpanel", NULL);
	if (!ili_touchpanel_dir) {
		ILI_ERR("failed to create /proc/touchpanel directory\n");
		return;
	}

	ili_double_tap_entry = proc_create("double_tap_enable", 0666,
					   ili_touchpanel_dir,
					   &ili_double_tap_proc_ops);
	if (!ili_double_tap_entry)
		ILI_ERR("failed to create /proc/touchpanel/double_tap_enable\n");

	ili_double_tap_indep_entry = proc_create("double_tap_enable_indep", 0666,
						 ili_touchpanel_dir,
						 &ili_double_tap_indep_proc_ops);
	if (!ili_double_tap_indep_entry)
		ILI_ERR("failed to create /proc/touchpanel/double_tap_enable_indep\n");
}

static void ili_gesture_proc_deinit(void)
{
	if (ili_double_tap_indep_entry) {
		proc_remove(ili_double_tap_indep_entry);
		ili_double_tap_indep_entry = NULL;
	}
	if (ili_double_tap_entry) {
		proc_remove(ili_double_tap_entry);
		ili_double_tap_entry = NULL;
	}
	if (ili_touchpanel_dir) {
		proc_remove(ili_touchpanel_dir);
		ili_touchpanel_dir = NULL;
	}
}

void ili_tp_reset(void)
{
	ILI_INFO("edge delay = %d\n", ilits->rst_edge_delay);

	/* Need accurate power sequence, do not change it to msleep */
	gpio_set_value(ilits->tp_rst, 1);
	mdelay(1);
	gpio_set_value(ilits->tp_rst, 0);
	mdelay(5);
	gpio_set_value(ilits->tp_rst, 1);
	mdelay(ilits->rst_edge_delay);
}

void ili_input_register(void)
{
	static const u16 gesture_keys[] = {
		KEY_WAKEUP,
		ILI_KEY_GESTURE_START + ILI_GESTURE_UP_VEE,
		ILI_KEY_GESTURE_START + ILI_GESTURE_CIRCLE,
		ILI_KEY_GESTURE_START + ILI_GESTURE_L2R_SWIP,
		ILI_KEY_GESTURE_START + ILI_GESTURE_R2L_SWIP,
		ILI_KEY_GESTURE_START + ILI_GESTURE_U2D_SWIP,
		ILI_KEY_GESTURE_START + ILI_GESTURE_D2U_SWIP,
		ILI_KEY_GESTURE_START + ILI_GESTURE_M,
		ILI_KEY_GESTURE_START + ILI_GESTURE_W,
	};
	int i, ret;
	u16 max_x, max_y;

	if (ilits->input)
		return;

	ilits->input = devm_input_allocate_device(ilits->dev);
	if (!ilits->input) {
		ILI_ERR("Failed to allocate input device\n");
		return;
	}

	ilits->input->name = TDDI_DEV_ID;
	ilits->input->phys = ilits->phys;
	ilits->input->id.bustype = BUS_SPI;
	ilits->input->dev.parent = ilits->dev;

	max_x = ilits->panel_wid ? ilits->panel_wid : TOUCH_SCREEN_X_MAX;
	max_y = ilits->panel_hei ? ilits->panel_hei : TOUCH_SCREEN_Y_MAX;

	set_bit(EV_ABS, ilits->input->evbit);
	set_bit(EV_SYN, ilits->input->evbit);
	set_bit(EV_KEY, ilits->input->evbit);
	set_bit(BTN_TOUCH, ilits->input->keybit);
	set_bit(BTN_TOOL_FINGER, ilits->input->keybit);
	set_bit(INPUT_PROP_DIRECT, ilits->input->propbit);

	input_set_abs_params(ilits->input, ABS_MT_POSITION_X,
			     TOUCH_SCREEN_X_MIN, max_x - 1, 0, 0);
	input_set_abs_params(ilits->input, ABS_MT_POSITION_Y,
			     TOUCH_SCREEN_Y_MIN, max_y - 1, 0, 0);
	input_set_abs_params(ilits->input, ABS_MT_TOUCH_MAJOR, 0, 255, 0, 0);
	input_set_abs_params(ilits->input, ABS_MT_WIDTH_MAJOR, 0, 255, 0, 0);

	if (MT_PRESSURE)
		input_set_abs_params(ilits->input, ABS_MT_PRESSURE, 0, 255, 0, 0);

	if (MT_B_TYPE)
		input_mt_init_slots(ilits->input, MAX_TOUCH_NUM, INPUT_MT_DIRECT);
	else
		input_set_abs_params(ilits->input, ABS_MT_TRACKING_ID, 0, MAX_TOUCH_NUM, 0, 0);

	for (i = 0; i < ARRAY_SIZE(gesture_keys); i++)
		input_set_capability(ilits->input, EV_KEY, gesture_keys[i]);

	ret = input_register_device(ilits->input);
	if (ret) {
		ILI_ERR("Failed to register input device, ret = %d\n", ret);
		ilits->input = NULL;
		return;
	}

	device_init_wakeup(ilits->dev, 1);
}

#if REGULATOR_POWER
void ili_plat_regulator_power_on(bool status)
{
	ILI_INFO("%s\n", status ? "POWER ON" : "POWER OFF");

	if (status) {
		if (ilits->vdd) {
			if (regulator_enable(ilits->vdd) < 0)
				ILI_ERR("regulator_enable VDD fail\n");
		}
		if (ilits->vcc) {
			if (regulator_enable(ilits->vcc) < 0)
				ILI_ERR("regulator_enable VCC fail\n");
		}
	} else {
		if (ilits->vdd) {
			if (regulator_disable(ilits->vdd) < 0)
				ILI_ERR("regulator_disable VDD fail\n");
		}
		if (ilits->vcc) {
			if (regulator_disable(ilits->vcc) < 0)
				ILI_ERR("regulator_disable VCC fail\n");
		}
	}
}

static void ilitek_plat_regulator_power_init(void)
{
	const char *vdd_name = "vdd";
	const char *vcc_name = "vcc";

	ilits->vdd = devm_regulator_get_optional(ilits->dev, vdd_name);
	if (IS_ERR(ilits->vdd)) {
		ILI_ERR("regulator_get VDD fail\n");
		ilits->vdd = NULL;
	} else if (regulator_set_voltage(ilits->vdd, VDD_VOLTAGE, VDD_VOLTAGE) < 0) {
		ILI_ERR("Failed to set VDD %d\n", VDD_VOLTAGE);
	}

	ilits->vcc = devm_regulator_get_optional(ilits->dev, vcc_name);
	if (IS_ERR(ilits->vcc)) {
		ILI_ERR("regulator_get VCC fail\n");
		ilits->vcc = NULL;
	} else if (regulator_set_voltage(ilits->vcc, VCC_VOLTAGE, VCC_VOLTAGE) < 0) {
		ILI_ERR("Failed to set VCC %d\n", VCC_VOLTAGE);
	}

	ili_plat_regulator_power_on(true);
}
#endif

static int ilitek_plat_gpio_register(void)
{
	struct device_node *np = ilits->dev->of_node;
	int ret;

	ilits->tp_rst = of_get_named_gpio(np, DTS_RESET_GPIO, 0);
	if (!gpio_is_valid(ilits->tp_rst))
		ilits->tp_rst = of_get_named_gpio(np, "reset-gpio", 0);

	ilits->tp_int = of_get_named_gpio(np, DTS_INT_GPIO, 0);
	if (!gpio_is_valid(ilits->tp_int))
		ilits->tp_int = of_get_named_gpio(np, "irq-gpio", 0);

	ILI_INFO("TP INT: %d, TP RESET: %d\n", ilits->tp_int, ilits->tp_rst);

	if (!gpio_is_valid(ilits->tp_int) || !gpio_is_valid(ilits->tp_rst)) {
		ILI_ERR("Invalid GPIOs (int=%d, rst=%d)\n", ilits->tp_int, ilits->tp_rst);
		return -EBADR;
	}

	ret = devm_gpio_request_one(ilits->dev, ilits->tp_rst,
				    GPIOF_OUT_INIT_HIGH, "ilitek_rst");
	if (ret < 0) {
		ILI_ERR("Failed to request reset gpio %d: %d\n", ilits->tp_rst, ret);
		return ret;
	}

	ret = devm_gpio_request_one(ilits->dev, ilits->tp_int,
				    GPIOF_IN, "ilitek_irq");
	if (ret < 0) {
		ILI_ERR("Failed to request irq gpio %d: %d\n", ilits->tp_int, ret);
		return ret;
	}

	return 0;
}

void ili_irq_disable(void)
{
	unsigned long flag;

	spin_lock_irqsave(&ilits->irq_spin, flag);

	if (atomic_read(&ilits->irq_stat) == DISABLE)
		goto out;

	if (!ilits->irq_num) {
		ILI_ERR("irq_num (%d) is incorrect\n", ilits->irq_num);
		goto out;
	}

	disable_irq_nosync(ilits->irq_num);
	atomic_set(&ilits->irq_stat, DISABLE);
	ILI_DBG("Disable irq success\n");

out:
	spin_unlock_irqrestore(&ilits->irq_spin, flag);
}

void ili_irq_enable(void)
{
	unsigned long flag;

	spin_lock_irqsave(&ilits->irq_spin, flag);

	if (atomic_read(&ilits->irq_stat) == ENABLE)
		goto out;

	if (!ilits->irq_num) {
		ILI_ERR("irq_num (%d) is incorrect\n", ilits->irq_num);
		goto out;
	}

	enable_irq(ilits->irq_num);
	atomic_set(&ilits->irq_stat, ENABLE);
	ILI_DBG("Enable irq success\n");

out:
	spin_unlock_irqrestore(&ilits->irq_spin, flag);
}

static irqreturn_t ilitek_plat_isr_top_half(int irq, void *dev_id)
{
	if (irq != ilits->irq_num) {
		ILI_ERR("Incorrect irq number (%d)\n", irq);
		return IRQ_NONE;
	}

	if (atomic_read(&ilits->cmd_int_check) == ENABLE) {
		atomic_set(&ilits->cmd_int_check, DISABLE);
		ILI_DBG("CMD INT detected, ignore\n");
		wake_up(&(ilits->inq));
		return IRQ_HANDLED;
	}

	if (ilits->prox_near) {
		ILI_INFO("Proximity event, ignore interrupt!\n");
		return IRQ_HANDLED;
	}

	ILI_DBG("report: %d, rst: %d, fw: %d, switch: %d, mp: %d, sleep: %d, esd: %d\n",
			ilits->report,
			atomic_read(&ilits->tp_reset),
			atomic_read(&ilits->fw_stat),
			atomic_read(&ilits->tp_sw_mode),
			atomic_read(&ilits->mp_stat),
			atomic_read(&ilits->tp_sleep),
			atomic_read(&ilits->esd_stat));

	if (!ilits->report || atomic_read(&ilits->tp_reset) ||
		atomic_read(&ilits->fw_stat) || atomic_read(&ilits->tp_sw_mode) ||
		atomic_read(&ilits->mp_stat) || atomic_read(&ilits->tp_sleep) ||
		atomic_read(&ilits->esd_stat)) {
			ILI_DBG("ignore interrupt !\n");
			return IRQ_HANDLED;
	}

	return IRQ_WAKE_THREAD;
}

static irqreturn_t ilitek_plat_isr_bottom_half(int irq, void *dev_id)
{
	if (mutex_is_locked(&ilits->touch_mutex)) {
		ILI_DBG("touch is locked, ignore\n");
		return IRQ_HANDLED;
	}
	mutex_lock(&ilits->touch_mutex);
	ili_report_handler();
	mutex_unlock(&ilits->touch_mutex);
	return IRQ_HANDLED;
}

void ili_irq_unregister(void)
{
	if (ilits->irq_num > 0)
		devm_free_irq(ilits->dev, ilits->irq_num, ilits);
}

int ili_irq_register(int type)
{
	int ret = 0;

	atomic_set(&ilits->irq_stat, DISABLE);

	if (ilits->irq_num <= 0) {
		ilits->irq_num = ilits->spi ? ilits->spi->irq : 0;
		if (ilits->irq_num <= 0 && gpio_is_valid(ilits->tp_int))
			ilits->irq_num = gpio_to_irq(ilits->tp_int);
	}

	ILI_INFO("ilits->irq_num = %d\n", ilits->irq_num);
	if (ilits->irq_num <= 0)
		return -ENXIO;

	ret = devm_request_threaded_irq(ilits->dev, ilits->irq_num,
				ilitek_plat_isr_top_half,
				ilitek_plat_isr_bottom_half,
				type | IRQF_ONESHOT, "ilitek", ilits);

	if (type == IRQF_TRIGGER_FALLING)
		ILI_INFO("IRQ TYPE = IRQF_TRIGGER_FALLING\n");
	if (type == IRQF_TRIGGER_RISING)
		ILI_INFO("IRQ TYPE = IRQF_TRIGGER_RISING\n");

	if (ret != 0) {
		ILI_ERR("Failed to register irq handler, irq = %d, ret = %d\n", ilits->irq_num, ret);
		return ret;
	}

	atomic_set(&ilits->irq_stat, ENABLE);
	return 0;
}

#if IS_ENABLED(CONFIG_DRM_MEDIATEK_V2)
static void ili_resume_work_fn(struct work_struct *work)
{
	if (ili_sleep_handler(TP_RESUME) < 0)
		ILI_ERR("TP resume failed\n");
}

static int ili_disp_notifier_callback(struct notifier_block *nb,
				      unsigned long event, void *v)
{
	int *data = (int *)v;

	if (!ilits || !data)
		return 0;

	if (event == MTK_DISP_EVENT_BLANK) {
		if (*data == MTK_DISP_BLANK_UNBLANK && ilits->resume_wq)
			queue_work(ilits->resume_wq, &ilits->resume_work);
	} else if (event == MTK_DISP_EARLY_EVENT_BLANK) {
		if (*data == MTK_DISP_BLANK_POWERDOWN) {
			if (ilits->resume_wq)
				cancel_work_sync(&ilits->resume_work);
			if (ili_sleep_handler(TP_DEEP_SLEEP) < 0)
				ILI_ERR("TP suspend failed\n");
		} else if (*data == MTK_DISP_BLANK_UNBLANK && ilits->tp_suspend) {
			/* Mask touch IRQ before panel_prepare toggles RESX */
			if (ilits->irq_wake_enabled) {
				disable_irq_wake(ilits->irq_num);
				ilits->irq_wake_enabled = false;
			}
			ili_irq_disable();
		}
	}

	return 0;
}
#endif

static int ilitek_tp_pm_suspend(struct device *dev)
{
	ILI_DBG("CALL BACK TP PM SUSPEND\n");
	ilits->pm_suspend = true;
	reinit_completion(&ilits->pm_completion);
	return 0;
}

static int ilitek_tp_pm_resume(struct device *dev)
{
	ILI_DBG("CALL BACK TP PM RESUME\n");
	ilits->pm_suspend = false;
	complete(&ilits->pm_completion);
	return 0;
}

static int ilitek_plat_probe(void)
{
	int ret;

	ILI_INFO("platform probe\n");

#if REGULATOR_POWER
	ilitek_plat_regulator_power_init();
#endif

	ret = ilitek_plat_gpio_register();
	if (ret < 0) {
		ILI_ERR("Register gpio failed: %d\n", ret);
		return ret;
	}

	ili_update_tp_module_info();

	ret = ili_irq_register(ilits->irq_tirgger_type);
	if (ret < 0) {
		ILI_ERR("Register irq failed: %d\n", ret);
		return ret;
	}

	if (ili_tddi_init() < 0) {
		ILI_ERR("ILITEK Driver probe failed\n");
		ili_irq_unregister();
		if (gpio_is_valid(ilits->tp_int))
			devm_gpio_free(ilits->dev, ilits->tp_int);
		if (gpio_is_valid(ilits->tp_rst))
			devm_gpio_free(ilits->dev, ilits->tp_rst);
		return -ENODEV;
	}

	ilits->pm_suspend = false;
	init_completion(&ilits->pm_completion);

#if IS_ENABLED(CONFIG_DRM_MEDIATEK_V2)
	ilits->resume_wq = create_singlethread_workqueue("ilitek_resume_wq");
	INIT_WORK(&ilits->resume_work, ili_resume_work_fn);
	ilits->disp_notifier.notifier_call = ili_disp_notifier_callback;
	ret = mtk_disp_notifier_register("Touch_driver", &ilits->disp_notifier);
	if (ret)
		ILI_ERR("mtk_disp_notifier_register failed: %d\n", ret);
#endif

	ili_gesture_proc_init();
#if IS_ENABLED(CONFIG_TOUCHPANEL_NOTIFY)
	tp_gesture_enable_notifier = ili_tp_gesture_enable_flag;
#endif
	register_device_proc("tp", ilits->md_name, "ilitek");

	ILI_INFO("ILITEK Driver loaded successfully!\n");
	return 0;
}

static int ilitek_plat_remove(void)
{
	ILI_INFO("remove plat dev\n");

	ili_gesture_proc_deinit();
#if IS_ENABLED(CONFIG_TOUCHPANEL_NOTIFY)
	if (tp_gesture_enable_notifier == ili_tp_gesture_enable_flag)
		tp_gesture_enable_notifier = NULL;
#endif
#if IS_ENABLED(CONFIG_DRM_MEDIATEK_V2)
	mtk_disp_notifier_unregister(&ilits->disp_notifier);
	if (ilits->resume_wq) {
		cancel_work_sync(&ilits->resume_work);
		destroy_workqueue(ilits->resume_wq);
		ilits->resume_wq = NULL;
	}
#endif
	if (ilits->irq_wake_enabled) {
		disable_irq_wake(ilits->irq_num);
		ilits->irq_wake_enabled = false;
	}
	ili_dev_remove();
	return 0;
}

static const struct dev_pm_ops tp_pm_ops = {
	.suspend = ilitek_tp_pm_suspend,
	.resume = ilitek_tp_pm_resume,
};

static const struct of_device_id tp_match_table[] = {
	{ .compatible = "ilitek,ili9882n" },
	{ .compatible = "ilitek,ili7807s" },
	{ .compatible = "ilitek,ilitek-ts-spi" },
	{ .compatible = "ilitek" },
	{},
};
MODULE_DEVICE_TABLE(of, tp_match_table);

static struct ilitek_hwif_info hwif = {
	.bus_type = TDDI_INTERFACE,
	.plat_type = TP_PLAT_MTK,
	.owner = THIS_MODULE,
	.name = TDDI_DEV_ID,
	.of_match_table = of_match_ptr(tp_match_table),
	.plat_probe = ilitek_plat_probe,
	.plat_remove = ilitek_plat_remove,
	.pm = &tp_pm_ops,
};

static int __init ilitek_plat_dev_init(void)
{
	ILI_INFO("ILITEK TP driver init for MTK 6.6\n");
	return ili_dev_init(&hwif);
}

static void __exit ilitek_plat_dev_exit(void)
{
	ILI_INFO("ilitek driver has been removed\n");
	ili_interface_dev_exit(ilits);
}

late_initcall(ilitek_plat_dev_init);
module_exit(ilitek_plat_dev_exit);
MODULE_AUTHOR("ILITEK");
MODULE_LICENSE("GPL");
