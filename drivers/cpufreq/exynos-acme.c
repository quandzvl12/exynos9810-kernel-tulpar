/*
 * Copyright (c) 2016 Park Bumgyu, Samsung Electronics Co., Ltd <bumgyu.park@samsung.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * Exynos ACME(A Cpufreq that Meets Every chipset) driver implementation
 */

#define pr_fmt(fmt)	KBUILD_MODNAME ": " fmt

#include <linux/init.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/cpu.h>
#include <linux/cpumask.h>
#include <linux/cpufreq.h>
#include <linux/pm_opp.h>
#include <linux/exynos-ss.h>
#include <linux/cpu_cooling.h>
#include <linux/suspend.h>

#include <soc/samsung/cal-if.h>
#include <soc/samsung/ect_parser.h>
#include <soc/samsung/exynos-cpu_hotplug.h>

#include "exynos-acme.h"

/*
 * list head of cpufreq domain
 */
LIST_HEAD(domains);

/*********************************************************************
 *                          HELPER FUNCTION                          *
 *********************************************************************/
static struct exynos_cpufreq_domain *find_domain(unsigned int cpu)
{
	struct exynos_cpufreq_domain *domain;

	list_for_each_entry(domain, &domains, list)
		if (cpumask_test_cpu(cpu, &domain->cpus))
			return domain;

	pr_err("cannot find cpufreq domain by cpu\n");
	return NULL;
}

static
struct exynos_cpufreq_domain *find_domain_pm_qos_class(int pm_qos_class)
{
	struct exynos_cpufreq_domain *domain;

	list_for_each_entry(domain, &domains, list)
		if (domain->pm_qos_min_class == pm_qos_class ||
			domain->pm_qos_max_class == pm_qos_class)
			return domain;

	pr_err("cannot find cpufreq domain by PM QoS class\n");
	return NULL;
}

struct
exynos_cpufreq_domain *find_domain_cpumask(const struct cpumask *mask)
{
	struct exynos_cpufreq_domain *domain;

	list_for_each_entry(domain, &domains, list)
		if (cpumask_intersects(mask, &domain->cpus))
			return domain;

	pr_err("cannot find cpufreq domain by cpumask\n");
	return NULL;
}

static
struct exynos_cpufreq_domain *find_domain_dm_type(enum exynos_dm_type dm_type)
{
	struct exynos_cpufreq_domain *domain;

	list_for_each_entry(domain, &domains, list)
		if (domain->dm_type == dm_type)
			return domain;

	pr_err("cannot find cpufreq domain by DVFS Manager type\n");
	return NULL;
}

struct list_head *get_domain_list(void)
{
	return &domains;
}

struct exynos_cpufreq_domain *first_domain(void)
{
	return list_first_entry(&domains,
			struct exynos_cpufreq_domain, list);
}

struct exynos_cpufreq_domain *last_domain(void)
{
	return list_last_entry(&domains,
			struct exynos_cpufreq_domain, list);
}

int exynos_cpufreq_domain_count(void)
{
	return last_domain()->id + 1;
}

static void enable_domain(struct exynos_cpufreq_domain *domain)
{
	mutex_lock(&domain->lock);
	domain->enabled = true;
	mutex_unlock(&domain->lock);
}

static void disable_domain(struct exynos_cpufreq_domain *domain)
{
	mutex_lock(&domain->lock);
	domain->enabled = false;
	mutex_unlock(&domain->lock);
}

static bool static_governor(struct cpufreq_policy *policy)
{
	/*
	 * During cpu hotplug in sequence, governor can be empty for
	 * a while. In this case, we regard governor as default
	 * governor. Exynos never use static governor as default.
	 */
	if (!policy->governor)
		return false;

	if ((strcmp(policy->governor->name, "userspace") == 0)
		|| (strcmp(policy->governor->name, "performance") == 0)
		|| (strcmp(policy->governor->name, "powersave") == 0))
		return true;

	return false;
}

static unsigned int index_to_freq(struct cpufreq_frequency_table *table,
					unsigned int index)
{
	return table[index].frequency;
}

/*********************************************************************
 *                         FREQUENCY SCALING                         *
 *********************************************************************/
static unsigned int get_freq(struct exynos_cpufreq_domain *domain)
{
	/*
	 * Save CAL's cached VCLK rate before recalc: vclk_recalc_rate()
	 * temporarily sets vrate to zero when registers are between OPPs.
	 */
	unsigned int cached_freq =
		(unsigned int)cal_dfs_cached_get_rate(domain->cal_id);
	unsigned int freq = (unsigned int)cal_dfs_get_rate(domain->cal_id);

	if (!freq)
		freq = cached_freq;
	if (!freq)
		return domain->old;

	return freq;
}

static int set_freq(struct exynos_cpufreq_domain *domain,
					unsigned int target_freq)
{
	int err;

	exynos_ss_printk("ID %d: %d -> %d (%d)\n",
		domain->id, domain->old, target_freq, ESS_FLAG_IN);

	err = cal_dfs_set_rate(domain->cal_id, target_freq);
	if (err < 0)
		pr_err("failed to scale frequency of domain%d (%d -> %d)\n",
			domain->id, domain->old, target_freq);

	exynos_ss_printk("ID %d: %d -> %d (%d)\n",
		domain->id, domain->old, target_freq, ESS_FLAG_OUT);

	return err;
}

static unsigned int apply_pm_qos(struct exynos_cpufreq_domain *domain,
					struct cpufreq_policy *policy,
					unsigned int target_freq)
{
	unsigned int freq;
	int qos_min, qos_max;

	/*
	 * In case of static governor, it should garantee to scale to
	 * target, it does not apply PM QoS.
	 */
	if (static_governor(policy))
		return target_freq;

	qos_min = pm_qos_request(domain->pm_qos_min_class);
	qos_max = pm_qos_request(domain->pm_qos_max_class);

	if (qos_min < 0 || qos_max < 0)
		return target_freq;

	freq = max((unsigned int)qos_min, target_freq);
	freq = min((unsigned int)qos_max, freq);

	return freq;
}

static int pre_scale(void)
{
	return 0;
}

static int post_scale(void)
{
	return 0;
}

/*
 * The hotplug governor has a different maximum for one, two, three or four
 * online M3 cores. Resolve that ceiling against the OPPs already admitted
 * from CAL so a governor request cannot trip a fatal hotplug assertion.
 */
static unsigned int exynos_cpufreq_hpgov_limit_target(
		struct exynos_cpufreq_domain *domain,
		struct cpufreq_policy *policy, unsigned int target_freq)
{
	unsigned int ceiling, floor = 0;
	unsigned int i;

	ceiling = exynos_hpgov_get_max_freq(policy->cpu);
	if (!ceiling || target_freq <= ceiling)
		return target_freq;

	for (i = 0; i < domain->table_size; i++) {
		unsigned int freq = domain->freq_table[i].frequency;

		if (freq == CPUFREQ_ENTRY_INVALID ||
		    freq == CPUFREQ_TABLE_END || freq > ceiling)
			continue;
		floor = max(floor, freq);
	}

	if (!floor || floor < READ_ONCE(policy->min)) {
		pr_warn_ratelimited("domain%d: no admitted OPP satisfies Big core-count ceiling %u kHz (requested %u, policy min %u)\n",
				domain->id, ceiling, target_freq,
				READ_ONCE(policy->min));
		return 0;
	}

	pr_warn_ratelimited("domain%d: clamp requested %u kHz to %u kHz for current Big core count (ceiling %u kHz)\n",
			domain->id, target_freq, floor, ceiling);
	return floor;
}

static int scale(struct exynos_cpufreq_domain *domain,
				struct cpufreq_policy *policy,
				unsigned int target_freq,
				unsigned int *scaled_freq)
{
	int ret;
	struct cpufreq_freqs freqs;

	target_freq = exynos_cpufreq_hpgov_limit_target(domain, policy,
						       target_freq);
	if (!target_freq)
		return -ERANGE;

	freqs.cpu = policy->cpu;
	freqs.old = domain->old;
	freqs.new = target_freq;
	freqs.flags = 0;

	cpufreq_freq_transition_begin(policy, &freqs);
	exynos_ss_freq(domain->id, domain->old, target_freq, ESS_FLAG_IN);

	ret = pre_scale();
	if (ret)
		goto fail_scale;

	/* This final guard also covers direct DM / QoS target paths. */
	ret = set_freq(domain, target_freq);
	if (ret)
		goto fail_scale;

	ret = post_scale();
	if (ret)
		goto fail_scale;

	/*
	 * CAL may report a clamped OPP after the request. Publish that measured
	 * frequency to CPUFreq as well as to the driver's cached state; WALT
	 * consumes freqs->new from the POSTCHANGE notifier.
	 */
	if (scaled_freq) {
		*scaled_freq = get_freq(domain);
		if (*scaled_freq && *scaled_freq != target_freq) {
			pr_warn_ratelimited("domain%d: requested %u kHz, CAL reports %u kHz\n",
				domain->id, target_freq, *scaled_freq);
			freqs.new = *scaled_freq;
		}
	}

fail_scale:
	/* In scaling failure case, logs -1 to exynos snapshot */
	exynos_ss_freq(domain->id, domain->old, target_freq,
					ret < 0 ? ret : ESS_FLAG_OUT);
	cpufreq_freq_transition_end(policy, &freqs, ret);

	return ret;
}

static int update_freq(struct exynos_cpufreq_domain *domain,
					 unsigned int freq)
{
	struct cpufreq_policy *policy;
	int ret;
	struct cpumask mask;

	pr_debug("update frequency of domain%d to %d kHz\n",
						domain->id, freq);

	cpumask_and(&mask, &domain->cpus, cpu_online_mask);
	if (cpumask_empty(&mask))
		return -ENODEV;
	policy = cpufreq_cpu_get(cpumask_first(&mask));
	if (!policy)
		return -EINVAL;

	if (static_governor(policy)) {
		cpufreq_cpu_put(policy);
		return 0;
	}

	ret = __cpufreq_driver_target(policy, freq, CPUFREQ_RELATION_H);
	cpufreq_cpu_put(policy);

	return ret;
}

/*********************************************************************
 *                   EXYNOS CPUFREQ DRIVER INTERFACE                 *
 *********************************************************************/
static int exynos_cpufreq_driver_init(struct cpufreq_policy *policy)
{
	struct exynos_cpufreq_domain *domain = find_domain(policy->cpu);
	int ret;

	if (!domain)
		return -EINVAL;

	ret = cpufreq_table_validate_and_show(policy, domain->freq_table);
	if (ret) {
		pr_err("%s: invalid frequency table: %d\n", __func__, ret);
		return ret;
	}

	policy->cur = get_freq(domain);
	policy->cpuinfo.capacity_ref_freq = domain->capacity_ref_freq;
	policy->cpuinfo.transition_latency = TRANSITION_LATENCY;
	cpumask_copy(policy->cpus, &domain->cpus);

	pr_info("CPUFREQ domain%d registered\n", domain->id);

	return 0;
}

static int exynos_cpufreq_verify(struct cpufreq_policy *policy)
{
	struct exynos_cpufreq_domain *domain = find_domain(policy->cpu);

	if (!domain)
		return -EINVAL;

	return cpufreq_frequency_table_verify(policy, domain->freq_table);
}

static int __exynos_cpufreq_target(struct cpufreq_policy *policy,
				  unsigned int target_freq,
				  unsigned int relation)
{
	struct exynos_cpufreq_domain *domain = find_domain(policy->cpu);
	unsigned int real_freq;
	int index;
	int ret = 0;

	if (!domain)
		return -EINVAL;

	mutex_lock(&domain->lock);

	if (!domain->enabled) {
		ret = -EAGAIN;
		goto out;
	}

	real_freq = get_freq(domain);
	if (domain->old != real_freq) {
		pr_warn_ratelimited("domain%d: resync stale software clock %u kHz to CAL clock %u kHz\n",
				domain->id, domain->old, real_freq);
		/* CAL / hotplug can update the hardware clock outside this target call. */
		domain->old = real_freq;
	}

	/*
	 * Update target_freq.
	 * Updated target_freq is in between minimum and maximum PM QoS/policy,
	 * priority of policy is higher.
	 */
	index = cpufreq_frequency_table_target(policy, target_freq, relation);
	if (index < 0) {
		ret = index;
		pr_err_ratelimited("domain%d: no valid OPP for target %u kHz (policy %u-%u): %d\n",
				domain->id, target_freq, policy->min, policy->max, ret);
		goto out;
	}

	target_freq = index_to_freq(domain->freq_table, index);

	/* Target is same as current, skip scaling */
	if (domain->old == target_freq)
		goto out;

	{
		unsigned int scaled_freq = target_freq;

		ret = scale(domain, policy, target_freq, &scaled_freq);
		if (ret)
			goto out;

		pr_debug("CPUFREQ domain%d frequency change %u kHz -> %u kHz\n",
				domain->id, domain->old, scaled_freq);

		domain->old = scaled_freq;
	}

out:
	mutex_unlock(&domain->lock);

	return ret;
}

static int exynos_cpufreq_target(struct cpufreq_policy *policy,
					unsigned int target_freq,
					unsigned int relation)
{
	struct exynos_cpufreq_domain *domain = find_domain(policy->cpu);
	unsigned long freq;
	unsigned int policy_min, policy_max;
	int pm_qos_min, pm_qos_max;

	if (!domain)
		return -EINVAL;

	target_freq = apply_pm_qos(domain, policy, target_freq);
	target_freq = exynos_cpufreq_hpgov_limit_target(domain, policy,
						       target_freq);
	if (!target_freq)
		return -ERANGE;

	if (list_empty(&domain->dm_list))
		return __exynos_cpufreq_target(policy, target_freq, relation);

	policy_min = READ_ONCE(policy->min);
	policy_max = READ_ONCE(policy->max);

	pm_qos_min = pm_qos_request(domain->pm_qos_min_class);
	pm_qos_max = pm_qos_request(domain->pm_qos_max_class);

	if (pm_qos_min >= 0)
		policy_min = max(policy_min, (unsigned int)pm_qos_min);
	if (pm_qos_max >= 0)
		policy_max = min(policy_max, (unsigned int)pm_qos_max);
	if (policy_min > policy_max) {
		pr_warn_ratelimited("domain%d: invalid CPUFreq/QoS interval min=%u max=%u kHz\n",
				domain->id, policy_min, policy_max);
		return -ERANGE;
	}

	freq = target_freq;
	if (freq < policy_min)
		freq = policy_min;
	if (freq > policy_max)
		freq = policy_max;

	return policy_update_with_DM_CALL(domain->dm_type, policy_min,
					policy_max, &freq);
}

static unsigned int exynos_cpufreq_get(unsigned int cpu)
{
	struct exynos_cpufreq_domain *domain = find_domain(cpu);

	if (!domain)
		return 0;

	return get_freq(domain);
}

static int __exynos_cpufreq_suspend(struct exynos_cpufreq_domain *domain)
{
	unsigned int freq;

	if (!domain)
		return -EINVAL;

	/* To handle reboot faster, it does not thrrotle frequency of domain0 */
	if (system_state == SYSTEM_RESTART && domain->id != 0)
		freq = domain->min_freq;
	else
		freq = domain->resume_freq;

	pm_qos_update_request(&domain->min_qos_req, freq);
	pm_qos_update_request(&domain->max_qos_req, freq);

	/* To guarantee applying frequency, update_freq() is called explicitly */
	update_freq(domain, freq);

	/*
	 * Although cpufreq governor is stopped in cpufreq_suspend(),
	 * afterwards, frequency change can be requested by
	 * PM QoS. To prevent chainging frequency after
	 * cpufreq suspend, disable scaling for all domains.
	 */
	disable_domain(domain);

	return 0;
}

static int exynos_cpufreq_suspend(struct cpufreq_policy *policy)
{
	struct exynos_cpufreq_domain *domain = find_domain(policy->cpu);

	return __exynos_cpufreq_suspend(domain);
}

static int __exynos_cpufreq_resume(struct exynos_cpufreq_domain *domain)
{
	if (!domain)
		return -EINVAL;

	enable_domain(domain);

	pm_qos_update_request(&domain->min_qos_req, domain->min_freq);
	pm_qos_update_request(&domain->max_qos_req, domain->max_freq);

	return 0;
}

static int exynos_cpufreq_resume(struct cpufreq_policy *policy)
{
	struct exynos_cpufreq_domain *domain = find_domain(policy->cpu);

	return __exynos_cpufreq_resume(domain);
}

static int exynos_cpufreq_pm_notifier(struct notifier_block *notifier,
				       unsigned long pm_event, void *v)
{
	struct exynos_cpufreq_domain *domain;

	switch (pm_event) {
	case PM_SUSPEND_PREPARE:
		list_for_each_entry_reverse(domain, &domains, list)
			if (__exynos_cpufreq_suspend(domain))
				return NOTIFY_BAD;
		break;
	case PM_POST_SUSPEND:
		list_for_each_entry_reverse(domain, &domains, list)
			if (__exynos_cpufreq_resume(domain))
				return NOTIFY_BAD;
		break;
	}
	return NOTIFY_OK;
}

static struct notifier_block exynos_cpufreq_pm = {
	.notifier_call = exynos_cpufreq_pm_notifier,
};

static struct cpufreq_driver exynos_driver = {
	.name		= "exynos_cpufreq",
	.flags		= CPUFREQ_STICKY | CPUFREQ_HAVE_GOVERNOR_PER_POLICY,
	.init		= exynos_cpufreq_driver_init,
	.verify		= exynos_cpufreq_verify,
	.target		= exynos_cpufreq_target,
	.get		= exynos_cpufreq_get,
	.suspend	= exynos_cpufreq_suspend,
	.resume		= exynos_cpufreq_resume,
	.attr		= cpufreq_generic_attr,
};

/*********************************************************************
 *                      SUPPORT for DVFS MANAGER                     *
 *********************************************************************/
static int dm_scaler(enum exynos_dm_type dm_type, unsigned int target_freq,
						unsigned int relation)
{
	struct exynos_cpufreq_domain *domain = find_domain_dm_type(dm_type);
	struct cpufreq_policy *policy;
	struct cpumask mask;
	int ret;

	if (!domain)
		return -ENODEV;

	cpumask_and(&mask, &domain->cpus, cpu_online_mask);
	if (cpumask_empty(&mask))
		return -EAGAIN;

	if (relation == EXYNOS_DM_RELATION_L)
		relation = CPUFREQ_RELATION_L;
	else
		relation = CPUFREQ_RELATION_H;

	policy = cpufreq_cpu_get(cpumask_first(&mask));
	if (!policy) {
		pr_err("%s: failed get cpufreq policy\n", __func__);
		return -ENODEV;
	}

	ret = __exynos_cpufreq_target(policy, target_freq, relation);

	cpufreq_cpu_put(policy);

	return ret;
}

/*********************************************************************
 *                       CPUFREQ PM QOS HANDLER                      *
 *********************************************************************/
static int need_update_freq(struct exynos_cpufreq_domain *domain,
				int pm_qos_class, unsigned int freq)
{
	unsigned int cur = get_freq(domain);

	if (cur == freq)
		return 0;

	if (pm_qos_class == domain->pm_qos_min_class) {
		if (cur > freq)
			return 0;
	} else if (domain->pm_qos_max_class == pm_qos_class) {
		if (cur < freq)
			return 0;
	} else {
		/* invalid PM QoS class */
		return -EINVAL;
	}

	return 1;
}

static int exynos_cpufreq_pm_qos_callback(struct notifier_block *nb,
					unsigned long val, void *v)
{
	int pm_qos_class = *((int *)v);
	struct exynos_cpufreq_domain *domain;
	int ret;

	pr_debug("update PM QoS class %d to %ld kHz\n", pm_qos_class, val);

	domain = find_domain_pm_qos_class(pm_qos_class);
	if (!domain)
		return NOTIFY_BAD;

	ret = need_update_freq(domain, pm_qos_class, val);
	if (ret < 0)
		return NOTIFY_BAD;
	if (!ret)
		return NOTIFY_OK;

	if (update_freq(domain, val))
		return NOTIFY_BAD;

	return NOTIFY_OK;
}

/*********************************************************************
 *                       EXTERNAL EVENT HANDLER                      *
 *********************************************************************/
static int exynos_cpufreq_policy_callback(struct notifier_block *nb,
				unsigned long event, void *data)
{
	struct cpufreq_policy *policy = data;
	struct exynos_cpufreq_domain *domain = find_domain(policy->cpu);

	if (!domain)
		return NOTIFY_OK;

	switch (event) {
	case CPUFREQ_NOTIFY:
		break;
	}

	return NOTIFY_OK;
}

static struct notifier_block exynos_cpufreq_policy_notifier = {
	.notifier_call = exynos_cpufreq_policy_callback,
};

static int exynos_cpufreq_cpu_up_callback(struct notifier_block *notifier,
					unsigned long action, void *hcpu)
{
	unsigned int cpu = (unsigned long)hcpu;
	struct exynos_cpufreq_domain *domain;
	struct cpumask mask;

	/*
	 * enable_nonboot_cpus() sends CPU_ONLINE_FROZEN notify event,
	 * but cpu_up() sends just CPU_ONLINE. We don't want that
	 * this callback does nothing before cpufreq_resume().
	 */
	if (action != CPU_ONLINE && action != CPU_DOWN_FAILED)
		return NOTIFY_OK;

	domain = find_domain(cpu);
	if (!domain)
		return NOTIFY_BAD;

	/*
	 * The first incomming cpu in domain enables frequency scaling
	 * and clears limit of frequency.
	 */
	cpumask_and(&mask, &domain->cpus, cpu_online_mask);
	if (cpumask_weight(&mask) == 1) {
		enable_domain(domain);
		pm_qos_update_request(&domain->max_qos_req, domain->max_freq);
	}

	return NOTIFY_OK;
}

static struct notifier_block __refdata exynos_cpufreq_cpu_up_notifier = {
	.notifier_call = exynos_cpufreq_cpu_up_callback,
	.priority = INT_MIN,
};

static int exynos_cpufreq_cpu_down_callback(struct notifier_block *notifier,
					unsigned long action, void *hcpu)
{
	unsigned int cpu = (unsigned long)hcpu;
	struct exynos_cpufreq_domain *domain;
	struct cpumask mask;

	/*
	 * disable_nonboot_cpus() sends CPU_DOWN_PREPARE_FROZEN notify
	 * event, but cpu_down() sends just CPU_DOWN_PREPARE. We don't
	 * want that this callback does nothing after cpufreq_suspend().
	 */
	if (action != CPU_DOWN_PREPARE)
		return NOTIFY_OK;

	domain = find_domain(cpu);
	if (!domain)
		return NOTIFY_BAD;

	/*
	 * The last outgoing cpu in domain limits frequency to minimum
	 * and disables frequency scaling.
	 */
	cpumask_and(&mask, &domain->cpus, cpu_online_mask);
	if (cpumask_weight(&mask) == 1) {
		pm_qos_update_request(&domain->max_qos_req, domain->min_freq);
		disable_domain(domain);
	}

	return NOTIFY_OK;
}

static struct notifier_block __refdata exynos_cpufreq_cpu_down_notifier = {
	.notifier_call = exynos_cpufreq_cpu_down_callback,
	/*
	 * This notifier should be perform before cpufreq_cpu_notifier.
	 */
	.priority = INT_MIN + 2,
};

/*********************************************************************
 *                       EXTERNAL REFERENCE APIs                     *
 *********************************************************************/
unsigned int exynos_cpufreq_get_max_freq(struct cpumask *mask)
{
	struct exynos_cpufreq_domain *domain = find_domain_cpumask(mask);

	return domain->max_freq;
}
EXPORT_SYMBOL(exynos_cpufreq_get_max_freq);

bool exynos_cpufreq_allow_change_max(unsigned int cpu, unsigned long max)
{
	struct exynos_cpufreq_domain *domain = find_domain(cpu);
	bool allow;

	mutex_lock(&domain->lock);
	allow = domain->old <= max;
	mutex_unlock(&domain->lock);

	return allow;
}

#ifdef CONFIG_SEC_BOOTSTAT
void sec_bootstat_get_cpuinfo(int *freq, int *online)
{
	int cpu;
	int cluster;
	struct exynos_cpufreq_domain *domain;

	get_online_cpus();
	*online = cpumask_bits(cpu_online_mask)[0];
	for_each_online_cpu(cpu) {
		domain = find_domain(cpu);
		if (!domain)
			continue;

		cluster = 0;
		if (domain->dm_type == DM_CPU_CL1)
			cluster = 1;

		freq[cluster] = get_freq(domain);
	}
	put_online_cpus();
}
#endif

/*********************************************************************
 *                  INITIALIZE EXYNOS CPUFREQ DRIVER                 *
 *********************************************************************/
static void print_domain_info(struct exynos_cpufreq_domain *domain)
{
	int i;
	char buf[10];

	pr_info("CPUFREQ of domain%d cal-id : %#x\n",
			domain->id, domain->cal_id);

	scnprintf(buf, sizeof(buf), "%*pbl", cpumask_pr_args(&domain->cpus));
	pr_info("CPUFREQ of domain%d sibling cpus : %s\n",
			domain->id, buf);

	pr_info("CPUFREQ of domain%d boot freq = %d kHz, resume freq = %d kHz\n",
			domain->id, domain->boot_freq, domain->resume_freq);

	pr_info("CPUFREQ of domain%d max freq : %d kHz, min freq : %d kHz\n",
			domain->id,
			domain->max_freq, domain->min_freq);

	pr_info("CPUFREQ of domain%d PM QoS max-class-id : %d, min-class-id : %d\n",
			domain->id,
			domain->pm_qos_max_class, domain->pm_qos_min_class);

	pr_info("CPUFREQ of domain%d table size = %d\n",
			domain->id, domain->table_size);

	for (i = 0; i < domain->table_size; i++) {
		if (domain->freq_table[i].frequency == CPUFREQ_ENTRY_INVALID)
			continue;

		pr_info("CPUFREQ of domain%d : L%2d  %7d kHz\n",
			domain->id,
			domain->freq_table[i].driver_data,
			domain->freq_table[i].frequency);
	}
}

static __init void set_policy(struct exynos_cpufreq_domain *domain)
{
	struct cpufreq_policy *policy;
	int max;

	if (of_property_read_u32(domain->dn, "policy-max", &max))
		return;

	policy = cpufreq_cpu_get_raw(cpumask_first(&domain->cpus));
	if (policy)
		policy->max = min((unsigned int)max, domain->max_freq);
}

static __init void init_sysfs(void) { }

/*
 * Find one exact CAL rate. A duplicated rate is ambiguous and must not be
 * admitted as a board-specific OPP.
 */
static int exynos_cpufreq_extra_opp_index(const unsigned long *rates,
					 unsigned int count, unsigned int rate,
					 unsigned int min_freq, unsigned int max_freq)
{
	int index = -ENODATA;
	unsigned int i;

	if (!rate || rate < min_freq || rate > max_freq)
		return -ERANGE;

	for (i = 0; i < count; i++) {
		if (rates[i] != rate)
			continue;
		if (index >= 0)
			return -EINVAL;
		index = i;
	}

	return index;
}

/*
 * Track PM OPPs added by this driver so failed domain initialization can
 * roll back only its own entries without disturbing Device Tree OPPs.
 */
static int exynos_cpufreq_add_opp(struct exynos_cpufreq_domain *domain,
				  struct device *dev, unsigned int rate,
				  unsigned int voltage)
{
	unsigned int i;
	int ret;

	if (!dev || !domain->registered_opp_freqs)
		return -ENODEV;

	/* Do not add or later remove an OPP already owned by this domain. */
	for (i = 0; i < domain->registered_opp_count; i++) {
		if (domain->registered_opp_freqs[i] == rate)
			return 0;
	}

	if (domain->registered_opp_count >= domain->registered_opp_capacity)
		return -ENOSPC;

	ret = dev_pm_opp_add(dev, (unsigned long)rate * 1000UL, voltage);
	if (ret)
		return ret;

	domain->opp_dev = dev;
	domain->registered_opp_freqs[domain->registered_opp_count++] = rate;
	return 0;
}

/*
 * Admit only low OPPs already present in the SoC CAL table and backed by
 * one exact, non-zero firmware FVMAP voltage. The normal CAL/DT floor is
 * not lowered unless every validation and PM OPP registration succeeds.
 */
static __init void init_extra_low_opps(struct exynos_cpufreq_domain *domain,
				       const unsigned long *rates,
				       struct device *dev)
{
	const char *name = "cadenza,extra-low-opp-khz";
	const struct property *prop;
	const __be32 *allowlist;
	unsigned int qos_class, cal_min, lower, upper, prev = 0;
	int bytes, count, i;

	prop = of_find_property(domain->dn, name, NULL);
	if (!prop)
		return;

	allowlist = prop->value;
	bytes = prop->length;
	if (of_property_read_u32(domain->dn, "pm_qos-max-class", &qos_class) ||
	    (domain->id == 0 && qos_class != PM_QOS_CLUSTER0_FREQ_MAX) ||
	    (domain->id == 1 && qos_class != PM_QOS_CLUSTER1_FREQ_MAX) ||
	    domain->id > 1 || !allowlist || bytes <= 0 ||
	    bytes % sizeof(*allowlist))
		goto malformed;

	count = bytes / sizeof(*allowlist);
	if (count > domain->table_size)
		goto malformed;

	for (i = 0; i < count; i++) {
		unsigned int rate = be32_to_cpu(allowlist[i]);

		if (rate <= prev)
			goto malformed;
		prev = rate;
	}

	cal_min = cal_dfs_get_min_freq(domain->cal_id);
	if (!cal_min || cal_min > domain->base_max_freq ||
	    !domain->base_min_freq ||
	    domain->base_min_freq > domain->base_max_freq)
		goto malformed;

	/* Little may use CAL-listed low rows; Big must stay above CAL's floor. */
	lower = domain->id == 0 ? 1 : cal_min;
	upper = domain->base_min_freq - 1;

	for (i = 0; i < count; i++) {
		unsigned int rate = be32_to_cpu(allowlist[i]);
		unsigned int voltage = 0;
		int index, ret;

		index = exynos_cpufreq_extra_opp_index(rates, domain->table_size,
						     rate, lower, upper);
		if (index < 0) {
			pr_warn("domain%d: rejected extra OPP %u kHz: CAL rate check %d\n",
				domain->id, rate, index);
			continue;
		}

		ret = cal_dfs_get_opp_voltage(domain->cal_id, rate, &voltage);
		if (ret || !voltage) {
			pr_warn("domain%d: rejected extra OPP %u kHz: no exact FVMAP voltage (%d)\n",
				domain->id, rate, ret);
			continue;
		}

		if (!dev) {
			pr_warn("domain%d: rejected extra OPP %u kHz: no CPU device\n",
				domain->id, rate);
			continue;
		}

		ret = exynos_cpufreq_add_opp(domain, dev, rate, voltage);
		if (ret) {
			pr_warn("domain%d: rejected extra OPP %u kHz: PM OPP registration %d\n",
				domain->id, rate, ret);
			continue;
		}

		domain->freq_table[index].driver_data = index;
		domain->freq_table[index].frequency = rate;
		pr_info("domain%d: admitted extra OPP %u kHz at %u uV\n",
			domain->id, rate, voltage);
	}
	return;

malformed:
	pr_warn("domain%d: invalid %s allowlist or bounds; keeping CAL/DT floor\n",
		domain->id, name);
}

/*
 * Admit board-listed Little high OPPs only when the exact rate exists in the
 * device CAL table, has one non-zero live FVMAP voltage and registers as a
 * PM OPP. The fixed capacity reference bounds these optional entries.
 */
static __init void init_extra_high_opps(struct exynos_cpufreq_domain *domain,
					const unsigned long *rates,
					struct device *dev)
{
	const char *name = "cadenza,extra-high-opp-khz";
	const struct property *prop;
	const __be32 *allowlist;
	unsigned int qos_class, cal_min, prev = 0;
	int bytes, count, i;

	prop = of_find_property(domain->dn, name, NULL);
	if (!prop)
		return;

	allowlist = prop->value;
	bytes = prop->length;
	if (domain->id != 0 ||
	    of_property_read_u32(domain->dn, "pm_qos-max-class", &qos_class) ||
	    qos_class != PM_QOS_CLUSTER0_FREQ_MAX ||
	    !domain->capacity_ref_freq ||
	    domain->capacity_ref_freq <= domain->base_max_freq ||
	    !allowlist || bytes <= 0 || bytes % sizeof(*allowlist))
		goto malformed;

	count = bytes / sizeof(*allowlist);
	if (count > domain->table_size)
		goto malformed;

	for (i = 0; i < count; i++) {
		unsigned int rate = be32_to_cpu(allowlist[i]);

		if (rate <= prev)
			goto malformed;
		prev = rate;
	}

	cal_min = cal_dfs_get_min_freq(domain->cal_id);
	if (!cal_min || cal_min > domain->base_max_freq ||
	    !domain->base_min_freq ||
	    domain->base_min_freq > domain->base_max_freq)
		goto malformed;

	for (i = 0; i < count; i++) {
		unsigned int rate = be32_to_cpu(allowlist[i]);
		unsigned int voltage = 0;
		int index, ret;

		index = exynos_cpufreq_extra_opp_index(rates, domain->table_size,
						     rate,
						     domain->base_max_freq + 1,
						     domain->capacity_ref_freq);
		if (index < 0) {
			pr_warn("domain%d: rejected high OPP %u kHz: CAL rate check %d\n",
				domain->id, rate, index);
			continue;
		}

		ret = cal_dfs_get_opp_voltage(domain->cal_id, rate, &voltage);
		if (ret || !voltage) {
			pr_warn("domain%d: rejected high OPP %u kHz: no exact FVMAP voltage (%d)\n",
				domain->id, rate, ret);
			continue;
		}

		if (!dev) {
			pr_warn("domain%d: rejected high OPP %u kHz: no CPU device\n",
				domain->id, rate);
			continue;
		}

		ret = exynos_cpufreq_add_opp(domain, dev, rate, voltage);
		if (ret) {
			pr_warn("domain%d: rejected high OPP %u kHz: PM OPP registration %d\n",
				domain->id, rate, ret);
			continue;
		}

		domain->freq_table[index].driver_data = index;
		domain->freq_table[index].frequency = rate;
		domain->max_freq = max(domain->max_freq, rate);
		pr_info("domain%d: admitted high OPP %u kHz at %u uV\n",
			domain->id, rate, voltage);
	}
	return;

malformed:
	pr_warn("domain%d: invalid %s allowlist or bounds; keeping CAL/DT ceiling\n",
		domain->id, name);
}

static unsigned int exynos_cpufreq_table_ceil(
		const struct cpufreq_frequency_table *table,
		unsigned int count, unsigned int requested_min)
{
	unsigned int i, selected = ~0U;

	for (i = 0; i < count; i++) {
		unsigned int rate = table[i].frequency;

		if (rate == CPUFREQ_ENTRY_INVALID || rate == CPUFREQ_TABLE_END ||
		    rate < requested_min)
			continue;
		selected = min(selected, rate);
	}

	return selected == ~0U ? 0 : selected;
}

static __init int init_table(struct exynos_cpufreq_domain *domain)
{
	unsigned int index, admitted_min = ~0U, admitted_max = 0;
	unsigned long *table;
	struct exynos_cpufreq_dm *dm;
	struct exynos_ufc *ufc;
	struct cpumask mask;
	struct device *dev;
	int rate_count, ret = 0;

	if (!domain->table_size || !domain->base_min_freq ||
	    domain->base_min_freq > domain->base_max_freq ||
	    !domain->requested_min_freq) {
		pr_err("domain%d: invalid CAL/DT OPP bounds (table=%u min=%u max=%u requested_min=%u)\n",
			domain->id, domain->table_size, domain->base_min_freq,
			domain->base_max_freq, domain->requested_min_freq);
		return -EINVAL;
	}

	table = kzalloc(sizeof(unsigned long) * domain->table_size, GFP_KERNEL);
	if (!table)
		return -ENOMEM;

	rate_count = cal_dfs_get_rate_table(domain->cal_id, table);
	if (rate_count <= 0 || rate_count != domain->table_size) {
		pr_err("domain%d: CAL rate table mismatch (returned=%d expected=%u)\n",
			domain->id, rate_count, domain->table_size);
		ret = -ENODATA;
		goto free_table;
	}

	cpumask_and(&mask, &domain->cpus, cpu_online_mask);
	dev = cpumask_empty(&mask) ? NULL : get_cpu_device(cpumask_first(&mask));

	for (index = 0; index < domain->table_size; index++) {
		domain->freq_table[index].driver_data = index;
		domain->freq_table[index].frequency = CPUFREQ_ENTRY_INVALID;
	}

	/* Low-frequency rows are admitted only after exact CAL/FVMAP validation. */
	init_extra_low_opps(domain, table, dev);
	/* High-frequency rows use the same exact CAL/FVMAP/PM OPP checks. */
	init_extra_high_opps(domain, table, dev);

	for (index = 0; index < domain->table_size; index++) {
		unsigned int voltage = 0;
		int voltage_ret = 0, opp_ret = 0;
		unsigned long rate = table[index];

		/*
		 * A low row already passed CAL, FVMAP and PM OPP admission above.
		 * Do not register the same OPP twice.
		 */
		if (domain->freq_table[index].frequency == rate &&
		    (rate < domain->base_min_freq || rate > domain->base_max_freq)) {
			/* Keep a validated board-specific low or high OPP. */
		} else if (!rate || rate > domain->base_max_freq ||
			   rate < domain->base_min_freq) {
			domain->freq_table[index].frequency = CPUFREQ_ENTRY_INVALID;
		} else {
			voltage_ret = cal_dfs_get_opp_voltage(domain->cal_id,
							     (unsigned int)rate, &voltage);
			if (voltage_ret || !voltage) {
				pr_warn("domain%d: rejected OPP %lu kHz: exact FVMAP voltage unavailable (%d)\n",
					domain->id, rate, voltage_ret);
			} else {
				domain->freq_table[index].frequency = rate;
				if (dev)
					opp_ret = exynos_cpufreq_add_opp(domain, dev,
								 (unsigned int)rate, voltage);
				else
					opp_ret = -ENODEV;

				/* Do not publish an M3 row without a registered PM OPP. */
				if (domain->id == 1 && opp_ret) {
					pr_warn("domain%d: rejected M3 OPP %lu kHz: %d\n",
						domain->id, rate, opp_ret);
					domain->freq_table[index].frequency =
						CPUFREQ_ENTRY_INVALID;
				} else if (opp_ret) {
					pr_warn("domain%d: Little OPP %lu kHz PM registration returned %d; retaining CAL/FVMAP row\n",
						domain->id, rate, opp_ret);
				}
			}
		}

		if (domain->freq_table[index].frequency != CPUFREQ_ENTRY_INVALID) {
			admitted_min = min(admitted_min,
					   domain->freq_table[index].frequency);
			admitted_max = max(admitted_max,
					   domain->freq_table[index].frequency);
		}

		/* Keep DM and UFC tables aligned with the CAL row indices. */
		list_for_each_entry(dm, &domain->dm_list, list)
			dm->c.freq_table[index].master_freq = rate;

		list_for_each_entry(ufc, &domain->ufc_list, list)
			ufc->info.freq_table[index].master_freq =
				domain->freq_table[index].frequency;
	}

	domain->freq_table[index].driver_data = index;
	domain->freq_table[index].frequency = CPUFREQ_TABLE_END;

	if (admitted_min == ~0U || !admitted_max) {
		pr_err("domain%d: no valid CPU frequency OPPs admitted\n",
			domain->id);
		ret = -ENODATA;
		goto free_table;
	}

	/* Resolve the requested floor to a real, successfully admitted OPP. */
	domain->min_freq = exynos_cpufreq_table_ceil(domain->freq_table,
						    domain->table_size,
						    domain->requested_min_freq);
	if (!domain->min_freq || domain->min_freq > admitted_max) {
		pr_err("domain%d: requested minimum %u kHz has no admitted OPP\n",
			domain->id, domain->requested_min_freq);
		ret = -ERANGE;
		goto free_table;
	}

	domain->max_freq = admitted_max;
	pr_info("domain%d: admitted exact CAL/FVMAP OPP table %u-%u kHz; effective min=%u kHz\n",
		domain->id, admitted_min, domain->max_freq, domain->min_freq);

free_table:
	kfree(table);
	return ret;
}

static __init void set_boot_qos(struct exynos_cpufreq_domain *domain)
{
	unsigned int boot_qos, val;
	struct device_node *dn = domain->dn;

	/*
	 * Basically booting pm_qos is set to max frequency of domain.
	 * But if pm_qos-booting exists in device tree,
	 * booting pm_qos is selected to smaller one
	 * between max frequency of domain and the value defined in device tree.
	 */
	boot_qos = domain->max_freq;
	if (!of_property_read_u32(dn, "pm_qos-booting", &val))
		boot_qos = min(boot_qos, val);

	pm_qos_update_request_timeout(&domain->min_qos_req,
			boot_qos, 40 * USEC_PER_SEC);
	pm_qos_update_request_timeout(&domain->max_qos_req,
			boot_qos, 40 * USEC_PER_SEC);

}

static __init int init_pm_qos(struct exynos_cpufreq_domain *domain,
					struct device_node *dn)
{
	int ret;

	ret = of_property_read_u32(dn, "pm_qos-min-class",
					&domain->pm_qos_min_class);
	if (ret)
		return ret;

	ret = of_property_read_u32(dn, "pm_qos-max-class",
					&domain->pm_qos_max_class);
	if (ret)
		return ret;

	/*
	 * PM QoS notifier registration indexes pm_qos_array directly.
	 * Validate the SoC's fixed Little/Big class pairing before registering
	 * either notifier, so malformed DT data cannot index outside the array
	 * or silently attach CPUFreq to an unrelated QoS class.
	 */
	if (domain->id == 0) {
		if (domain->pm_qos_min_class != PM_QOS_CLUSTER0_FREQ_MIN ||
		    domain->pm_qos_max_class != PM_QOS_CLUSTER0_FREQ_MAX)
			return -EINVAL;
	} else if (domain->id == 1) {
		if (domain->pm_qos_min_class != PM_QOS_CLUSTER1_FREQ_MIN ||
		    domain->pm_qos_max_class != PM_QOS_CLUSTER1_FREQ_MAX)
			return -EINVAL;
	} else {
		return -EINVAL;
	}

	domain->pm_qos_min_notifier.notifier_call = exynos_cpufreq_pm_qos_callback;
	domain->pm_qos_min_notifier.priority = INT_MAX;
	domain->pm_qos_max_notifier.notifier_call = exynos_cpufreq_pm_qos_callback;
	domain->pm_qos_max_notifier.priority = INT_MAX;

	ret = pm_qos_add_notifier(domain->pm_qos_min_class,
				  &domain->pm_qos_min_notifier);
	if (ret) {
		pr_err("domain%u: failed to register minimum PM QoS notifier: %d\n",
		       domain->id, ret);
		return ret;
	}
	domain->min_qos_notifier_registered = true;

	ret = pm_qos_add_notifier(domain->pm_qos_max_class,
				  &domain->pm_qos_max_notifier);
	if (ret) {
		pr_err("domain%u: failed to register maximum PM QoS notifier: %d\n",
		       domain->id, ret);
		return ret;
	}
	domain->max_qos_notifier_registered = true;

	pm_qos_add_request(&domain->min_qos_req,
			domain->pm_qos_min_class, domain->min_freq);
	domain->min_qos_request_added = true;
	pm_qos_add_request(&domain->max_qos_req,
			domain->pm_qos_max_class, domain->max_freq);
	domain->max_qos_request_added = true;
	return 0;
}

static int init_constraint_table_ect(struct exynos_cpufreq_domain *domain,
					struct exynos_cpufreq_dm *dm,
					struct device_node *dn)
{
	void *block;
	struct ect_minlock_domain *ect_domain;
	const char *ect_name;
	unsigned int index, c_index;
	int ret;

	if (dm->c.constraint_dm_type != DM_MIF)
		return -EINVAL;

	ret = of_property_read_string(dn, "ect-name", &ect_name);
	if (ret)
		return ret;

	block = ect_get_block(BLOCK_MINLOCK);
	if (!block)
		return -ENODEV;

	ect_domain = ect_minlock_get_domain(block, (char *)ect_name);
	if (!ect_domain && domain->dm_type == DM_CPU_CL0 &&
	    dm->c.constraint_type == CONSTRAINT_MIN &&
	    !strcmp(dn->name, "mif-skew") && !strcmp(ect_name, "dvfs_cpucl0"))
		return -ENOENT;
	if (!ect_domain || ect_domain->num_of_level <= 0 || !ect_domain->level)
		return -ENODEV;

	for (index = 0; index < domain->table_size; index++) {
		unsigned int freq = domain->freq_table[index].frequency;
		bool valid_row = false;

		for (c_index = 0; c_index < ect_domain->num_of_level; c_index++) {
			/* find row same as frequency */
			if (freq == ect_domain->level[c_index].main_frequencies) {
				dm->c.freq_table[index].constraint_freq
					= ect_domain->level[c_index].sub_frequencies;
				valid_row = true;
				break;
			}
		}

		/*
		 * Due to higher levels of constraint_freq should not be NULL,
		 * they should be filled with highest value of sub_frequencies of ect
		 * until finding first(highest) domain frequency fit with main_frequeucy of ect.
		 */
		if (!valid_row)
			dm->c.freq_table[index].constraint_freq
				= ect_domain->level[0].sub_frequencies;
	}

	return 0;
}

static int init_constraint_table_dt(struct exynos_cpufreq_domain *domain,
					struct exynos_cpufreq_dm *dm,
					struct device_node *dn)
{
	struct exynos_dm_freq *table;
	int size, index, c_index;

	/*
	 * A DVFS Manager table row consists of CPU and MIF frequency
	 * value, the size of a row is 64bytes. Divide size in half when
	 * table is allocated.
	 */
	size = of_property_count_u32_elems(dn, "table");
	if (size <= 0 || size % 2)
		return -EINVAL;

	table = kcalloc(size / 2, sizeof(*table), GFP_KERNEL);
	if (!table)
		return -ENOMEM;

	if (of_property_read_u32_array(dn, "table", (unsigned int *)table, size)) {
		kfree(table);
		return -EINVAL;
	}
	for (index = 0; index < domain->table_size; index++) {
		unsigned int freq = domain->freq_table[index].frequency;

		if (freq == CPUFREQ_ENTRY_INVALID)
			continue;

		for (c_index = 0; c_index < size / 2; c_index++) {
			/* find row same or nearby frequency */
			if (freq <= table[c_index].master_freq)
				dm->c.freq_table[index].constraint_freq
					= table[c_index].constraint_freq;

			if (freq >= table[c_index].master_freq)
				break;

		}
	}

	kfree(table);
	return 0;
}

/*
 * DVFS Manager constraint tables use CPU OPP rows as their master indices.
 * Compact to OPPs admitted by CAL/FVMAP/PM-OPP so a rejected row cannot
 * inject an empty MIF constraint or distort MIN/MAX lookup.
 */
static unsigned int exynos_cpufreq_compact_dm_table(
		struct exynos_dm_freq *rows,
		const struct cpufreq_frequency_table *freq_table,
		unsigned int size)
{
	unsigned int i, count = 0;

	for (i = 0; i < size; i++) {
		if (freq_table[i].frequency == CPUFREQ_ENTRY_INVALID)
			continue;

		rows[count++] = rows[i];
	}

	return count;
}

static int init_dm(struct exynos_cpufreq_domain *domain,
				struct device_node *dn)
{
	struct device_node *root, *child;
	struct exynos_cpufreq_dm *dm;
	int ret;

	if (list_empty(&domain->dm_list))
		return 0;

	ret = of_property_read_u32(dn, "dm-type", &domain->dm_type);
	if (ret)
		return ret;

	ret = exynos_dm_data_init(domain->dm_type, domain->min_freq,
				domain->max_freq, domain->old);
	if (ret)
		return ret;

	root = of_get_child_by_name(dn, "dm-constraints");
	if (!root)
		return -ENOENT;

	dm = list_first_entry(&domain->dm_list, struct exynos_cpufreq_dm, list);
	for_each_child_of_node(root, child) {
		if (&dm->list == &domain->dm_list) {
			ret = -EINVAL;
			goto fail;
		}

		ret = of_property_read_u32(child, "const-type", &dm->c.constraint_type);
		if (ret)
			goto fail;
		ret = of_property_read_u32(child, "dm-type", &dm->c.constraint_dm_type);
		if (ret)
			goto fail;

		dm->c.guidance = of_property_read_bool(child, "guidance");
		if (dm->c.guidance) {
			ret = init_constraint_table_ect(domain, dm, child);
			if (ret == -ENOENT)
				goto next_constraint;
		} else {
			ret = init_constraint_table_dt(domain, dm, child);
		}
		if (ret)
			goto fail;

		dm->c.table_length = exynos_cpufreq_compact_dm_table(
			dm->c.freq_table, domain->freq_table, domain->table_size);
		ret = register_exynos_dm_constraint_table(domain->dm_type, &dm->c);
		if (ret)
			goto fail;
		dm->registered = true;

next_constraint:
		dm = list_next_entry(dm, list);
	}

	ret = register_exynos_dm_freq_scaler(domain->dm_type, dm_scaler);
	domain->dm_registered = !ret;
fail:
	of_node_put(child);
	of_node_put(root);
	return ret;
}

unsigned long arg_cpu_min_c1 = 208000;

static int __init cpufreq_read_cpu_min_c1(char *cpu_min_c1)
{
	unsigned long ui_khz;
	int ret;

	ret = kstrtoul(cpu_min_c1, 0, &ui_khz);
	if (ret)
		return -EINVAL;

	arg_cpu_min_c1 = ui_khz;
	printk("cpu_min_c1=%lu\n", arg_cpu_min_c1);
	return ret;
}
__setup("cpu_min_c1=", cpufreq_read_cpu_min_c1);

unsigned long arg_cpu_min_c2 = 598000;

static __init int cpufreq_read_cpu_min_c2(char *cpu_min_c2)
{
	unsigned long ui_khz;
	int ret;

	ret = kstrtoul(cpu_min_c2, 0, &ui_khz);
	if (ret)
		return -EINVAL;

	arg_cpu_min_c2 = ui_khz;
	printk("cpu_min_c2=%lu\n", arg_cpu_min_c2);
	return ret;
}
__setup("cpu_min_c2=", cpufreq_read_cpu_min_c2);

unsigned long arg_cpu_max_c1 = 2002000;

static int __init cpufreq_read_cpu_max_c1(char *cpu_max_c1)
{
	unsigned long ui_khz;
	int ret;

	ret = kstrtoul(cpu_max_c1, 0, &ui_khz);
	if (ret)
		return -EINVAL;

	arg_cpu_max_c1 = ui_khz;
	printk("cpu_max_c1=%lu\n", arg_cpu_max_c1);
	return ret;
}
__setup("cpu_max_c1=", cpufreq_read_cpu_max_c1);

/*
 * Keep the complete CAL/ECT big-cluster OPP list. The ECT-backed ceiling
 * is 2.886 GHz; active-core-count caps remain in the Device Tree
 * (dual_freq / triple_freq / quad_freq). OCP and thermal limits are unchanged.
 * Override at boot with cpu_max_c2=<kHz>.
 */
unsigned long arg_cpu_max_c2 = 2886000;

static __init int cpufreq_read_cpu_max_c2(char *cpu_max_c2)
{
	unsigned long ui_khz;
	int ret;

	ret = kstrtoul(cpu_max_c2, 0, &ui_khz);
	if (ret)
		return -EINVAL;

	arg_cpu_max_c2 = ui_khz;
	printk("cpu_max_c2=%lu\n", arg_cpu_max_c2);
	return ret;
}
__setup("cpu_max_c2=", cpufreq_read_cpu_max_c2);

static __init int init_domain(struct exynos_cpufreq_domain *domain,
					struct device_node *dn)
{
	unsigned int val;
	unsigned int supported_max_freq;
	unsigned long requested_max_freq;
	int ret;

	mutex_init(&domain->lock);

	/* Initialize frequency scaling from CAL/ECT; never create new OPPs. */
	domain->max_freq = cal_dfs_get_max_freq(domain->cal_id);
	domain->min_freq = cal_dfs_get_min_freq(domain->cal_id);
	supported_max_freq = domain->max_freq;

	/*
	 * The requested ceiling is constrained by both the device's CAL/ECT
	 * table and the Device Tree max-freq. This only filters existing OPPs.
	 */
	if (!of_property_read_u32(dn, "max-freq", &val))
		supported_max_freq = min(supported_max_freq, val);
	if (!of_property_read_u32(dn, "min-freq", &val))
		domain->min_freq = max(domain->min_freq, val);

	if (domain->id == 0) {
		requested_max_freq = arg_cpu_max_c1;
		domain->max_freq = min_t(unsigned int, requested_max_freq,
					 supported_max_freq);
		domain->requested_min_freq = (unsigned int)arg_cpu_min_c1;
#ifdef CONFIG_SEC_PM
		domain->max_usable_freq = domain->max_freq;
		domain->min_usable_freq = domain->min_freq;
#endif
		pr_info("ACME: little max requested=%lu, CAL/DT max=%u, effective=%u kHz\n",
			requested_max_freq, supported_max_freq, domain->max_freq);
	} else if (domain->id == 1) {
		requested_max_freq = arg_cpu_max_c2;
		domain->max_freq = min_t(unsigned int, requested_max_freq,
					 supported_max_freq);
		domain->requested_min_freq = (unsigned int)arg_cpu_min_c2;
#ifdef CONFIG_SEC_PM
		domain->max_usable_freq = domain->max_freq;
		domain->min_usable_freq = domain->min_freq;
#endif
		pr_info("ACME: big max requested=%lu, CAL/DT max=%u, effective=%u kHz\n",
			requested_max_freq, supported_max_freq, domain->max_freq);
	}

	domain->base_min_freq = domain->min_freq;
	domain->base_max_freq = domain->max_freq;

	/*
	 * Optional fixed Little-cluster scheduler reference. It must not be
	 * below the CPUFreq ceiling supported by CAL/DT. When absent or invalid,
	 * cpufreq_capacity_ref_freq() falls back to the admitted cpuinfo maximum.
	 */
	if (domain->id == 0 &&
	    !of_property_read_u32(dn, "pm_qos-max-class", &val) &&
	    val == PM_QOS_CLUSTER0_FREQ_MAX &&
	    of_find_property(dn, "cadenza,capacity-ref-khz", NULL)) {
		if (of_property_count_u32_elems(dn, "cadenza,capacity-ref-khz") == 1 &&
		    !of_property_read_u32(dn, "cadenza,capacity-ref-khz", &val) &&
		    val >= domain->max_freq && val <= 0x7fffffffU)
			domain->capacity_ref_freq = val;
		else
			pr_warn("domain%d: invalid fixed capacity reference; using CPUFreq maximum\n",
				domain->id);
	}

	if (!domain->requested_min_freq)
		domain->requested_min_freq = domain->base_min_freq;

	if (domain->min_freq > domain->max_freq) {
		pr_err("domain%d: min frequency %u exceeds max %u kHz\n",
			domain->id, domain->min_freq, domain->max_freq);
		return -ERANGE;
	}

	domain->boot_freq = cal_dfs_get_boot_freq(domain->cal_id);
	domain->resume_freq = cal_dfs_get_resume_freq(domain->cal_id);

	ret = ufc_domain_init(domain);
	if (ret) {
		pr_err("domain%u: failed to initialize UFC tables: %d\n",
		       domain->id, ret);
		return ret;
	}

	ret = init_table(domain);
	if (ret)
		return ret;
#ifdef CONFIG_SEC_PM
	/* Keep exported limits in sync with the OPPs actually admitted above. */
	domain->max_usable_freq = domain->max_freq;
	domain->min_usable_freq = domain->min_freq;
#endif

	domain->old = get_freq(domain);

	/* Initialize PM QoS */
	ret = init_pm_qos(domain, dn);
	if (ret)
		return ret;

	ret = init_dm(domain, dn);
	if (ret)
		return ret;

	pr_info("Complete to initialize cpufreq-domain%d\n", domain->id);

	return 0;
}

static __init int early_init_domain(struct exynos_cpufreq_domain *domain,
					struct device_node *dn)
{
	const char *buf;
	int ret;

	/* Initialize list head of DVFS Manager constraints */
	INIT_LIST_HEAD(&domain->dm_list);
	INIT_LIST_HEAD(&domain->ufc_list);

	ret = of_property_read_u32(dn, "cal-id", &domain->cal_id);
	if (ret)
		return ret;

	/* Get size of frequency table from CAL */
	domain->table_size = cal_dfs_get_lv_num(domain->cal_id);

	/* Get cpumask which belongs to domain */
	ret = of_property_read_string(dn, "sibling-cpus", &buf);
	if (ret)
		return ret;
	ret = cpulist_parse(buf, &domain->cpus);
	if (ret) {
		pr_err("invalid sibling-cpus list '%s': %d\n", buf, ret);
		return ret;
	}
	cpumask_and(&domain->cpus, &domain->cpus, cpu_online_mask);
	if (cpumask_weight(&domain->cpus) == 0)
		return -ENODEV;

	return 0;
}

static void exynos_cpufreq_release_domain_resources(
		struct exynos_cpufreq_domain *domain)
{
	unsigned int i;

	/* Keep the domain on the global list until notifier callbacks are gone. */
	if (domain->min_qos_notifier_registered) {
		pm_qos_remove_notifier(domain->pm_qos_min_class,
				       &domain->pm_qos_min_notifier);
		domain->min_qos_notifier_registered = false;
	}
	if (domain->max_qos_notifier_registered) {
		pm_qos_remove_notifier(domain->pm_qos_max_class,
				       &domain->pm_qos_max_notifier);
		domain->max_qos_notifier_registered = false;
	}
	if (domain->min_qos_request_added) {
		pm_qos_remove_request(&domain->min_qos_req);
		domain->min_qos_request_added = false;
	}
	if (domain->max_qos_request_added) {
		pm_qos_remove_request(&domain->max_qos_req);
		domain->max_qos_request_added = false;
	}
	if (domain->opp_dev) {
		for (i = domain->registered_opp_count; i > 0; i--)
			dev_pm_opp_remove(domain->opp_dev,
					  (unsigned long)domain->registered_opp_freqs[i - 1] *
					  1000UL);
	}
	domain->registered_opp_count = 0;
	domain->opp_dev = NULL;
}

static __init void __free_domain(struct exynos_cpufreq_domain *domain)
{
	struct exynos_cpufreq_dm *dm;
	struct exynos_ufc *ufc;

	exynos_cpufreq_release_domain_resources(domain);

	while (!list_empty(&domain->dm_list)) {
		int ret = 0;

		dm = list_last_entry(&domain->dm_list,
				struct exynos_cpufreq_dm, list);
		/*
		 * DVFS Manager stores the constraint object by pointer. Detach it
		 * before freeing the per-domain table, including partial init
		 * failures where the scaler was never registered.
		 */
		if (dm->registered) {
			ret = unregister_exynos_dm_constraint_table(domain->dm_type,
								   &dm->c);
			if (ret)
				pr_err("domain%d: failed to detach DVFS constraint: %d\n",
				       domain->id, ret);
		}
		list_del(&dm->list);
		kfree(dm->c.freq_table);
		kfree(dm);
	}

	/* Release partially initialized UFC tables on any domain init failure. */
	while (!list_empty(&domain->ufc_list)) {
		ufc = list_last_entry(&domain->ufc_list, struct exynos_ufc, list);
		list_del(&ufc->list);
		kfree(ufc->info.freq_table);
		kfree(ufc);
	}

	kfree(domain->registered_opp_freqs);
	kfree(domain->freq_table);
	kfree(domain);
}

static __init void free_domain(struct exynos_cpufreq_domain *domain)
{
	/* Detach the scaler before releasing OPPs or domain-owned state. */
	if (domain->dm_registered) {
		unregister_exynos_dm_freq_scaler(domain->dm_type);
		domain->dm_registered = false;
	}

	exynos_cpufreq_release_domain_resources(domain);
	list_del(&domain->list);
	__free_domain(domain);
}

static __init void free_all_domains(void)
{
	while (!list_empty(&domains)) {
		struct exynos_cpufreq_domain *domain =
			list_first_entry(&domains, struct exynos_cpufreq_domain, list);

		free_domain(domain);
	}
}

static __init struct exynos_cpufreq_domain *alloc_domain(struct device_node *dn)
{
	struct exynos_cpufreq_domain *domain;
	struct device_node *root, *child;

	domain = kzalloc(sizeof(struct exynos_cpufreq_domain), GFP_KERNEL);
	if (!domain)
		return NULL;

	/*
	 * early_init_domain() initailize the domain information requisite
	 * to allocate domain and table.
	 */
	if (early_init_domain(domain, dn))
		goto free;

	/*
	 * Allocate frequency table.
	 * Last row of frequency table must be set to CPUFREQ_TABLE_END.
	 * Table size should be one larger than real table size.
	 */
	domain->freq_table =
		kzalloc(sizeof(struct cpufreq_frequency_table)
				* (domain->table_size + 1), GFP_KERNEL);
	if (!domain->freq_table)
		goto free;
	if (!domain->table_size)
		goto free;
	/*
	 * The CAL table can contribute table_size OPPs, and each optional
	 * low/high allowlist is independently bounded by table_size.
	 */
	if (domain->table_size > (~0U / 3))
		goto free;
	domain->registered_opp_capacity = domain->table_size * 3;
	domain->registered_opp_freqs = kcalloc(
			domain->registered_opp_capacity,
			sizeof(*domain->registered_opp_freqs), GFP_KERNEL);
	if (!domain->registered_opp_freqs)
		goto free;

	/*
	 * Allocate DVFS Manager constraints.
	 * Constraints are needed only by DVFS Manager, these are not
	 * created when DVFS Manager is disabled. If constraints does
	 * not exist, driver does scaling without DVFS Manager.
	 */
#ifndef CONFIG_EXYNOS_DVFS_MANAGER
	return domain;
#endif

	root = of_get_child_by_name(dn, "dm-constraints");
	for_each_child_of_node(root, child) {
		struct exynos_cpufreq_dm *dm;

		dm = kzalloc(sizeof(struct exynos_cpufreq_dm), GFP_KERNEL);
		if (!dm)
			goto free_nodes;

		dm->c.freq_table = kzalloc(sizeof(struct exynos_dm_freq)
					* domain->table_size, GFP_KERNEL);
		if (!dm->c.freq_table) {
			kfree(dm);
			goto free_nodes;
		}

		list_add_tail(&dm->list, &domain->dm_list);
	}

	of_node_put(root);
	return domain;

free_nodes:
	of_node_put(child);
	of_node_put(root);
free:
	__free_domain(domain);

	return NULL;
}

static int __init exynos_cpufreq_init(void)
{
	struct device_node *dn = NULL;
	struct exynos_cpufreq_domain *domain;
	struct cpumask covered;
	int ret = 0;
	unsigned int domain_id = 0;
	unsigned int valid_domains = 0;
	bool hotcpu_up_registered = false;
	bool hotcpu_down_registered = false;
	bool policy_notifier_registered = false;
	bool pm_notifier_registered = false;

	while ((dn = of_find_node_by_type(dn, "cpufreq-domain"))) {
		unsigned int current_domain_id = domain_id++;

		domain = alloc_domain(dn);
		if (!domain) {
			pr_err("failed to allocate cpufreq domain%d\n",
			       current_domain_id);
			continue;
		}

		list_add_tail(&domain->list, &domains);

		domain->dn = dn;
		domain->id = current_domain_id;
		ret = init_domain(domain, dn);
		if (ret) {
			pr_err("failed to initialize cpufreq domain%d: %d\n",
			       current_domain_id, ret);
			free_domain(domain);
			continue;
		}

		print_domain_info(domain);
		valid_domains++;
	}

	/*
	 * Exynos9810 requires exactly two domains: Little (0) and Big (1).
	 * UFC and PM QoS code use first_domain()/last_domain() as those
	 * fixed endpoints, so a partial topology must never be published.
	 */
	if (domain_id != 2 || valid_domains != 2) {
		pr_err("Invalid cpufreq topology: found %u domains, initialized %u; expected 2\n",
		       domain_id, valid_domains);
		free_all_domains();
		return -ENODATA;
	}

	/*
	 * The domains must be disjoint and cover every online CPU. Otherwise
	 * a malformed sibling-cpus property can publish overlapping or
	 * incomplete CPUFreq policies even when two DT nodes exist.
	 */
	cpumask_clear(&covered);
	list_for_each_entry(domain, &domains, list) {
		if (cpumask_intersects(&covered, &domain->cpus)) {
			pr_err("cpufreq domain%u overlaps an earlier CPU domain\n",
			       domain->id);
			free_all_domains();
			return -EINVAL;
		}
		cpumask_or(&covered, &covered, &domain->cpus);
	}
	if (!cpumask_equal(&covered, cpu_online_mask)) {
		pr_err("cpufreq domains do not cover the online CPU mask\n");
		free_all_domains();
		return -EINVAL;
	}

	ret = cpufreq_register_driver(&exynos_driver);
	if (ret) {
		pr_err("failed to register cpufreq driver: %d\n", ret);
		free_all_domains();
		return ret;
	}

	init_sysfs();

	ret = register_hotcpu_notifier(&exynos_cpufreq_cpu_up_notifier);
	if (ret)
		goto err_unregister_driver;
	hotcpu_up_registered = true;

	ret = register_hotcpu_notifier(&exynos_cpufreq_cpu_down_notifier);
	if (ret)
		goto err_unregister_notifiers;
	hotcpu_down_registered = true;

	ret = cpufreq_register_notifier(&exynos_cpufreq_policy_notifier,
					CPUFREQ_POLICY_NOTIFIER);
	if (ret)
		goto err_unregister_notifiers;
	policy_notifier_registered = true;

	ret = register_pm_notifier(&exynos_cpufreq_pm);
	if (ret)
		goto err_unregister_notifiers;
	pm_notifier_registered = true;

	/*
	 * Enable scale of domain.
	 * Update frequency as soon as domain is enabled.
	 */
	list_for_each_entry(domain, &domains, list) {
		set_policy(domain);
		enable_domain(domain);
		exynos_cpufreq_cooling_register(domain->dn, &domain->cpus);

		set_boot_qos(domain);
	}

	pr_info("Initialized Exynos cpufreq driver\n");

	return 0;

err_unregister_notifiers:
	if (pm_notifier_registered)
		unregister_pm_notifier(&exynos_cpufreq_pm);
	if (policy_notifier_registered)
		cpufreq_unregister_notifier(&exynos_cpufreq_policy_notifier,
					    CPUFREQ_POLICY_NOTIFIER);
	if (hotcpu_down_registered)
		unregister_hotcpu_notifier(&exynos_cpufreq_cpu_down_notifier);
	if (hotcpu_up_registered)
		unregister_hotcpu_notifier(&exynos_cpufreq_cpu_up_notifier);
err_unregister_driver:
	cpufreq_unregister_driver(&exynos_driver);
	free_all_domains();
	return ret;
}
device_initcall(exynos_cpufreq_init);
