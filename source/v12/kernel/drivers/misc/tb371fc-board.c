// SPDX-License-Identifier: GPL-2.0-only
/* Read-only board diagnostics. Never change pin directions or expose raw MMIO. */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/of_address.h>
#include <linux/io.h>
#include <linux/sysfs.h>
#include <linux/capability.h>

static ssize_t simtray_status_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	struct gpio_desc *cd = dev_get_drvdata(dev);
	int v = gpiod_get_value_cansleep(cd);

	return v < 0 ? v : scnprintf(buf, PAGE_SIZE, "%d\n", v);
}
static DEVICE_ATTR_RO(simtray_status);

static ssize_t serial_num_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	void __iomem *sn = dev_get_drvdata(dev);

	if (!capable(CAP_SYS_ADMIN))
		return -EPERM;
	return scnprintf(buf, PAGE_SIZE, "%08x\n", readl(sn));
}
static DEVICE_ATTR(serial_num, 0400, serial_num_show, NULL);

static ssize_t bootlog_read(struct file *fp, struct kobject *kobj,
		struct bin_attribute *attr, char *buf, loff_t off, size_t len)
{
	struct device *dev = kobj_to_dev(kobj);
	void __iomem *base = dev_get_drvdata(dev);

	if (!capable(CAP_SYS_ADMIN))
		return -EPERM;
	if (off < 0 || off >= attr->size)
		return 0;
	len = min_t(size_t, len, attr->size - off);
	memcpy_fromio(buf, base + off, len);
	return len;
}
static BIN_ATTR(bootlog, 0400, bootlog_read, NULL, 0x80000);

/* The tray indicator is optional. The removable SD host needs
 * exclusive ownership of CD for input configuration and its IRQ.
 * Compare controller and pin, independent of active-low flags and
 * probe order. Never temporarily request the line to inspect it.
 */
static bool spinel_shared_cd(struct device_node *tray)
{
	struct of_phandle_args a, b;
	struct device_node *sd = of_find_node_by_path("sdhc2");
	bool shared = false;

	if (!sd)
		return false;
	if (!of_device_is_available(sd) ||
	    !of_device_is_compatible(sd, "qcom,sdhci-msm-v5"))
		goto out;
	if (of_parse_phandle_with_args(tray, "cd-gpios", "#gpio-cells", 0, &a))
		goto out;
	if (!of_parse_phandle_with_args(sd, "cd-gpios", "#gpio-cells", 0, &b)) {
		shared = a.np == b.np && a.args_count > 0 && b.args_count > 0 &&
			 a.args[0] == b.args[0];
		of_node_put(b.np);
	}
	of_node_put(a.np);
out:
	of_node_put(sd);
	return shared;
}

static int spinel_board_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *np = dev->of_node, *region;
	struct resource res;
	struct gpio_desc *cd;
	void __iomem *base;
	u32 split;
	int rc;

	if (of_device_is_compatible(np, "Lenovo,simtray-status")) {
		if (spinel_shared_cd(np)) {
			dev_info(dev, "TB371FC: reserving shared CD for sdhc2\n");
			return -ENODEV;
		}
		cd = devm_gpiod_get(dev, "cd", GPIOD_ASIS);
		if (IS_ERR(cd))
			return PTR_ERR(cd);
		if (gpiod_get_direction(cd) != 1)
			return -ENODEV;
		dev_set_drvdata(dev, cd);
		return device_create_file(dev, &dev_attr_simtray_status);
	}
	if (of_device_is_compatible(np, "qcom,sn-fuse")) {
		if (of_address_to_resource(np, 0, &res) ||
		    res.start != 0x786134 || resource_size(&res) != 4)
			return -ENODEV;
		base = devm_ioremap_resource(dev, &res);
		if (IS_ERR(base))
			return PTR_ERR(base);
		dev_set_drvdata(dev, base);
		return device_create_file(dev, &dev_attr_serial_num);
	}
	region = of_parse_phandle(np, "linux,contiguous-region", 0);
	if (!region)
		return -ENODEV;
	rc = of_address_to_resource(region, 0, &res);
	if (!of_property_read_bool(region, "no-map") ||
	    !of_device_is_compatible(region, "removed-dma-pool"))
		rc = -EINVAL;
	of_node_put(region);
	if (rc || res.start != 0xb0000000 || resource_size(&res) != 0x80000 ||
	    of_property_read_u32(np, "second_log_offset", &split) || split != 0x40000)
		return -ENODEV;
	base = devm_ioremap(dev, res.start, resource_size(&res));
	if (!base)
		return -ENOMEM;
	dev_set_drvdata(dev, base);
	return device_create_bin_file(dev, &bin_attr_bootlog);
}

static int spinel_board_remove(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;

	if (of_device_is_compatible(dev->of_node, "Lenovo,simtray-status"))
		device_remove_file(dev, &dev_attr_simtray_status);
	else if (of_device_is_compatible(dev->of_node, "qcom,sn-fuse"))
		device_remove_file(dev, &dev_attr_serial_num);
	else
		device_remove_bin_file(dev, &bin_attr_bootlog);
	return 0;
}

static const struct of_device_id spinel_board_ids[] = {
	{ .compatible = "Lenovo,simtray-status" },
	{ .compatible = "qcom,sn-fuse" },
	{ .compatible = "debug,bootlog" },
	{}
};

static struct platform_driver spinel_board_driver = {
	.probe = spinel_board_probe,
	.remove = spinel_board_remove,
	.driver = { .name = "tb371fc-board", .of_match_table = spinel_board_ids },
};
builtin_platform_driver(spinel_board_driver);
