/* SPDX-License-Identifier: GPL-2.0 */
/*
 * SM6225 CAMSS resources for Linux 6.18. Adapted from the SM6225
 * tables in GuidixX/kernel_xiaomi_sm6225-mainline at b19df8dc65fe
 * and the QCM2290 CAMSS 340 operations in Linux 6.18.
 */
#include <linux/delay.h>
#include <linux/pm_opp.h>

#define SM6225_PHY(n) { \
	.regulators = { "vdd-csiphy-1p2", "vdd-csiphy-1p8" }, \
	.clock = { "top_ahb", "ahb", "csiphy" #n, "csiphy" #n "_timer" }, \
	.clock_rate = { { 0 }, { 0 }, { 240000000, 341330000, 384000000 }, \
			{ 100000000, 200000000, 268800000 } }, \
	.reg = { "csiphy" #n }, .interrupt = { "csiphy" #n }, \
	.csiphy = { .id = n, .hw_ops = &csiphy_ops_3ph_1_0, \
		    .formats = &csiphy_formats_sdm845 }, \
}
#define SM6225_CSID(n) { \
	.clock = { "top_ahb", "ahb", "csi" #n, "vfe" #n "_cphy_rx", "vfe" #n }, \
	.clock_rate = { { 0 }, { 0 }, { 192000000, 240000000, 384000000, 426400000 } }, \
	.reg = { "csid" #n }, .interrupt = { "csid" #n }, \
	.csid = { .hw_ops = &csid_ops_340, .parent_dev_ops = &vfe_parent_dev_ops, \
		  .formats = &csid_formats_gen2 }, \
}
#define SM6225_VFE(n) { \
	.clock = { "top_ahb", "ahb", "axi", "vfe" #n, "camnoc_rt_axi", "camnoc_nrt_axi" }, \
	.clock_rate = { { 0 }, { 0 }, { 0 }, \
			{ 19200000, 153600000, 192000000, 256000000, 384000000, 460800000 } }, \
	.reg = { "vfe" #n }, .interrupt = { "vfe" #n }, \
	.vfe = { .line_num = 4, .hw_ops = &vfe_ops_340, \
		 .formats_rdi = &vfe_formats_rdi_845, .formats_pix = &vfe_formats_pix_845 }, \
}

static const struct camss_subdev_resources sm6225_phy[] = {
	SM6225_PHY(0), SM6225_PHY(1), SM6225_PHY(2),
};
static const struct camss_subdev_resources sm6225_csid[] = {
	SM6225_CSID(0), SM6225_CSID(1), SM6225_CSID(2),
};
static const struct camss_subdev_resources sm6225_vfe[] = {
	SM6225_VFE(0), SM6225_VFE(1), SM6225_VFE(2),
};
static const struct resources_icc sm6225_icc[] = {
	{ "ahb", { 150000, 300000 } },
	{ "hf_mnoc", { 2097152, 3000000 } },
	{ "sf_mnoc", { 2097152, 3000000 } },
};

static const struct camss_resources sm6225_resources = {
	.version = CAMSS_2290,
	.pd_name = "top",
	.csiphy_res = sm6225_phy, .csiphy_num = ARRAY_SIZE(sm6225_phy),
	.csid_res = sm6225_csid, .csid_num = ARRAY_SIZE(sm6225_csid),
	.vfe_res = sm6225_vfe, .vfe_num = ARRAY_SIZE(sm6225_vfe),
	.icc_res = sm6225_icc, .icc_path_num = ARRAY_SIZE(sm6225_icc),
};

/* The parent CAMSS code handles TOP. MX and CX are required by the TFE OPP.
 * In 6.18 devm_pm_domain_attach_list() returns the number of attached domains.
 */
static int sm6225_camss_opp_init(struct device *dev)
{
	static const char * const names[] = { "mx", "cx" };
	const struct dev_pm_domain_attach_data data = {
		.pd_names = names, .num_pd_names = ARRAY_SIZE(names),
		.pd_flags = PD_FLAG_DEV_LINK_ON | PD_FLAG_REQUIRED_OPP,
	};
	struct dev_pm_domain_list *domains;
	int ret;

	ret = devm_pm_opp_set_clkname(dev, "vfe0");
	if (ret)
		return ret;
	ret = devm_pm_domain_attach_list(dev, &data, &domains);
	if (ret < 0)
		return ret;
	if (ret != ARRAY_SIZE(names))
		return -ENODEV;
	return devm_pm_opp_of_add_table(dev);
}
