/* SPDX-License-Identifier: GPL-2.0 */

/*
 * (C) COPYRIGHT 2021 Samsung Electronics Inc. All rights reserved.
 *
 * This program is free software and is provided to you under the terms of the
 * GNU General Public License version 2 as published by the Free Software
 * Foundation, and any use by you of this program is subject to the terms
 * of such GNU licence.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, you can access it online at
 * http://www.gnu.org/licenses/gpl-2.0.html.
 */

#include <linux/slab.h>

#include <gpex_clock.h>
#include <gpex_qos.h>
#include <gpex_pm.h>
#include <gpex_dvfs.h>
#include <gpex_ifpo.h>
#include <gpex_utils.h>
#include <gpexbe_devicetree.h>
#include <gpexbe_clock.h>
#include <gpexbe_utilization.h>
#include <gpexbe_debug.h>

#include "gpex_clock_internal.h"

#define CPU_MAX INT_MAX

static struct _clock_info clk_info;

int gpex_clock_get_boot_clock(void)
{
	return clk_info.boot_clock;
}
int gpex_clock_get_max_clock(void)
{
	return clk_info.gpu_max_clock;
}
int gpex_clock_get_max_clock_limit(void)
{
	return clk_info.gpu_max_clock_limit;
}
int gpex_clock_get_min_clock(void)
{
	return clk_info.gpu_min_clock;
}
int gpex_clock_get_cur_clock(void)
{
	return clk_info.cur_clock;
}
int gpex_clock_get_max_lock(void)
{
	return clk_info.max_lock;
}
int gpex_clock_get_min_lock(void)
{
	return clk_info.min_lock;
}
int gpex_clock_get_clock(int level)
{
	return clk_info.table[level].clock;
}
u64 gpex_clock_get_time_busy(int level)
{
	return clk_info.table[level].time_busy;
}
/*******************************************
 * static helper functions
 ******************************************/
static int gpex_clock_update_config_data_from_dt(void)
{
	dt_clock_item *dt_clock_table = gpexbe_devicetree_get_clock_table();
	struct freq_volt *fv_array;
	int asv_lv_num, ret, i, j;
	int cal_max, requested_max, requested_min;
	int boot_clock, max_limit;

	requested_max = gpexbe_devicetree_get_int(gpu_max_clock);
	requested_min = gpexbe_devicetree_get_int(gpu_min_clock);
	cal_max = gpexbe_clock_get_max_freq();
	boot_clock = gpexbe_devicetree_get_int(gpu_dvfs_start_clock);
	if (!boot_clock)
		boot_clock = gpexbe_clock_get_boot_freq();

	clk_info.table_size = gpexbe_devicetree_get_int(gpu_dvfs_table_size.row);
	if (!dt_clock_table || clk_info.table_size <= 0 ||
	    requested_max <= 0 || requested_min <= 0 ||
	    requested_min > requested_max || cal_max <= 0)
		return -EINVAL;

	requested_max = min(requested_max, cal_max);
	if (requested_min > requested_max)
		return -ERANGE;

	clk_info.table = kcalloc(clk_info.table_size, sizeof(*clk_info.table), GFP_KERNEL);
	if (!clk_info.table)
		return -ENOMEM;

	asv_lv_num = gpexbe_clock_get_level_num();
	if (asv_lv_num <= 0 || asv_lv_num > 48)
		return -EINVAL;

	fv_array = kcalloc(asv_lv_num, sizeof(*fv_array), GFP_KERNEL);
	if (!fv_array)
		return -ENOMEM;

	ret = gpexbe_clock_get_rate_asv_table(fv_array, asv_lv_num);
	if (ret < asv_lv_num) {
		ret = ret < 0 ? ret : -EINVAL;
		goto out_free_asv;
	}

	/*
	 * Only create a selectable GPU level when CAL provides both its
	 * frequency and ASV voltage. The Mali governor uses the original DT
	 * row indices, so every advertised row must be backed by CAL.
	 */
	for (i = 0; i < asv_lv_num; i++) {
		int cal_freq = fv_array[i].freq;
		int cal_vol = fv_array[i].volt;

		if (cal_freq <= 0 || cal_vol <= 0 ||
		    cal_freq > requested_max || cal_freq < requested_min)
			continue;

		for (j = 0; j < clk_info.table_size; j++) {
			if (cal_freq == dt_clock_table[j].clock) {
				clk_info.table[j].clock = cal_freq;
				clk_info.table[j].voltage = cal_vol;
				break;
			}
		}
	}

	kfree(fv_array);

	for (j = 0; j < clk_info.table_size; j++) {
		if (!clk_info.table[j].clock || !clk_info.table[j].voltage ||
		    (j && clk_info.table[j - 1].clock <= clk_info.table[j].clock))
			return -EINVAL;
	}

	clk_info.gpu_max_clock = clk_info.table[0].clock;
	clk_info.gpu_min_clock = clk_info.table[clk_info.table_size - 1].clock;

	max_limit = gpexbe_devicetree_get_int(gpu_max_clock_limit);
	if (max_limit <= 0 || max_limit > cal_max)
		max_limit = cal_max;
	max_limit = min(max_limit, clk_info.gpu_max_clock);

	/* A ceiling between OPPs must be rounded down, never up. */
	for (j = 0; j < clk_info.table_size; j++) {
		if (clk_info.table[j].clock <= max_limit) {
			max_limit = clk_info.table[j].clock;
			break;
		}
	}
	if (j >= clk_info.table_size || max_limit < clk_info.gpu_min_clock)
		return -ERANGE;

	/*
	 * All governors use gpu_max_clock as their upper index bound. Keep it
	 * aligned with the rounded CAL ceiling so joint/default paths cannot
	 * step above gpu_max_clock_limit.
	 */
	clk_info.gpu_max_clock = max_limit;
	clk_info.gpu_max_clock_limit = max_limit;

	/* Governor start must also lie inside the effective OPP range. */
	if (boot_clock > clk_info.gpu_max_clock)
		boot_clock = clk_info.gpu_max_clock;
	if (boot_clock < clk_info.gpu_min_clock)
		boot_clock = clk_info.gpu_min_clock;
	boot_clock = gpex_get_valid_gpu_clock(boot_clock, false);
	if (boot_clock < 0)
		return -EINVAL;
	clk_info.boot_clock = boot_clock;

	for (j = 0; j < clk_info.table_size; j++)
		pr_info("gpex: row %d dt=%d cal=%d voltage=%d\n", j,
			dt_clock_table[j].clock, clk_info.table[j].clock,
			clk_info.table[j].voltage);

	return 0;

out_free_asv:
	kfree(fv_array);
	return ret;
}

static int set_clock_using_calapi(int clk)
{
	int ret = 0;
	int actual;

	gpex_pm_lock();

	if (!gpex_pm_get_status(false)) {
		ret = -EHOSTDOWN;
		GPU_LOG(MALI_EXYNOS_INFO, "%s: can't set clock in the power-off state!\n",
			__func__);
		goto out;
	}

	if (clk == clk_info.cur_clock)
		goto out;

	gpexbe_debug_dbg_snapshot_freq_in(clk_info.cur_clock, clk);
	ret = gpexbe_clock_set_rate(clk);
	actual = gpexbe_clock_get_rate();
	gpexbe_debug_dbg_snapshot_freq_out(clk_info.cur_clock, actual);

	if (actual > 0 && gpex_clock_get_table_idx(actual) >= 0)
		clk_info.cur_clock = actual;
	else if (!ret)
		ret = -EIO;

	GPU_LOG_DETAILED(MALI_EXYNOS_DEBUG, LSI_CLOCK_VALUE, clk, actual,
			 "clock requested: %d, actual: %d, CAL result: %d\n",
			 clk, actual, ret);
out:
	gpex_pm_unlock();
	return ret;
}

int gpex_get_valid_gpu_clock(int clock, bool is_round_up)
{
	int i, min_clock_idx, max_clock_idx;

	if (clock == 0)
		return 0;

	min_clock_idx = gpex_clock_get_table_idx(gpex_clock_get_min_clock());
	max_clock_idx = gpex_clock_get_table_idx(gpex_clock_get_max_clock());
	if (min_clock_idx < 0 || max_clock_idx < 0 || min_clock_idx < max_clock_idx)
		return -EINVAL;

	if (clock < gpex_clock_get_min_clock())
		return clk_info.table[min_clock_idx].clock;

	if (is_round_up) {
		for (i = min_clock_idx; i >= max_clock_idx; i--)
			if (clock <= clk_info.table[i].clock)
				return clk_info.table[i].clock;
	} else {
		for (i = max_clock_idx; i <= min_clock_idx; i++)
			if (clock >= clk_info.table[i].clock)
				return clk_info.table[i].clock;
	}

	return -1;
}

int gpex_clock_update_time_in_state(int clock)
{
	u64 current_time;
	int level, max_level, min_level, util;

	if (!clk_info.table || clk_info.table_size <= 0)
		return -EINVAL;

	max_level = gpex_clock_get_table_idx(clk_info.gpu_max_clock);
	min_level = gpex_clock_get_table_idx(clk_info.gpu_min_clock);
	if (max_level < 0 || min_level < max_level)
		return -EINVAL;

	level = gpex_clock_get_table_idx(clock);
	if (!clk_info.prev_time_in_state_time)
		clk_info.prev_time_in_state_time = get_jiffies_64();

	current_time = get_jiffies_64();
	if (level >= max_level && level <= min_level) {
		util = gpexbe_utilization_get_utilization();
		util = clamp(util, 0, 100);
		clk_info.table[level].time += current_time - clk_info.prev_time_in_state_time;
		clk_info.table[level].time_busy +=
			(u64)(current_time - clk_info.prev_time_in_state_time) * util;
	}

	clk_info.prev_time_in_state_time = current_time;
	return 0;
}

u64 gpex_clock_get_time_in_state_last_update(void)
{
	return clk_info.prev_time_in_state_time;
}

static int gpex_clock_set_helper(int clock)
{
	int ret, previous_clock, actual_clock;
	bool is_up;

	if (gpex_ifpo_get_status() == IFPO_POWER_DOWN)
		return 0;

	if (gpex_clock_get_table_idx(clock) < 0)
		return -EINVAL;

	previous_clock = clk_info.cur_clock;
	if (previous_clock <= 0) {
		previous_clock = gpexbe_clock_get_rate();
		if (gpex_clock_get_table_idx(previous_clock) >= 0)
			clk_info.cur_clock = previous_clock;
	}
	is_up = previous_clock <= 0 || previous_clock < clock;

	if (is_up)
		gpex_qos_set_from_clock(clock);

	ret = set_clock_using_calapi(clock);
	actual_clock = clk_info.cur_clock;
	gpex_clock_update_time_in_state(previous_clock);

	if (actual_clock > 0 && gpex_clock_get_table_idx(actual_clock) >= 0) {
		if (!is_up || actual_clock != clock || ret)
			gpex_qos_set_from_clock(actual_clock);
	} else if (is_up) {
		gpex_qos_set_from_clock(0);
	}

	return ret;
}

int gpex_clock_init_time_in_state(void)
{
	int i;
	int max_clk_idx, min_clk_idx;

	if (!clk_info.table || clk_info.table_size <= 0)
		return -EINVAL;

	max_clk_idx = gpex_clock_get_table_idx(clk_info.gpu_max_clock);
	min_clk_idx = gpex_clock_get_table_idx(clk_info.gpu_min_clock);
	if (max_clk_idx < 0 || min_clk_idx < max_clk_idx ||
	    gpex_clock_get_table_idx(clk_info.boot_clock) < 0)
		return -EINVAL;

	clk_info.prev_time_in_state_time = get_jiffies_64();
	for (i = max_clk_idx; i <= min_clk_idx; i++) {
		clk_info.table[i].time = 0;
		clk_info.table[i].time_busy = 0;
	}

	return 0;
}

static int gpu_check_target_clock(int clock)
{
	int target_clock = clock;

	if (gpex_clock_get_table_idx(target_clock) < 0)
		return -1;

	/* Enforce the CAL-backed ceiling for every caller, including direct
	 * clock requests when the DVFS governor is disabled.
	 */
	if (target_clock > clk_info.gpu_max_clock)
		target_clock = clk_info.gpu_max_clock;

	if (!gpex_dvfs_get_status())
		return target_clock;

	GPU_LOG(MALI_EXYNOS_DEBUG, "clock: %d, min: %d, max: %d\n", clock, clk_info.min_lock,
		clk_info.max_lock);

	if ((clk_info.min_lock > 0) && (gpex_pm_get_power_status()) &&
	    ((target_clock < clk_info.min_lock) || (clk_info.cur_clock < clk_info.min_lock)))
		target_clock = clk_info.min_lock;

	if ((clk_info.max_lock > 0) && (target_clock > clk_info.max_lock))
		target_clock = clk_info.max_lock;

	/* A lock must never raise the request above the firmware/DTS ceiling. */
	if (target_clock > clk_info.gpu_max_clock)
		target_clock = clk_info.gpu_max_clock;

	return target_clock;
}

/*******************************************************
 * Interfaced functions
 ******************************************************/
int gpex_clock_init(struct device **dev)
{
	int i, ret;

	if (!dev || !*dev)
		return -EINVAL;

	mutex_init(&clk_info.clock_lock);
	clk_info.kbdev = container_of(dev, struct kbase_device, dev);
	clk_info.max_lock = 0;
	clk_info.min_lock = 0;

	for (i = 0; i < NUMBER_LOCK; i++) {
		clk_info.user_max_lock[i] = 0;
		clk_info.user_min_lock[i] = 0;
	}

	ret = gpex_clock_update_config_data_from_dt();
	if (ret)
		goto err;
	ret = gpex_clock_init_time_in_state();
	if (ret)
		goto err;

	gpex_clock_sysfs_init(&clk_info);
	gpex_utils_get_exynos_context()->clk_info = &clk_info;
	return 0;

err:
	gpex_clock_term();
	return ret;
}

void gpex_clock_term(void)
{
	gpex_utils_get_exynos_context()->clk_info = NULL;
	kfree(clk_info.table);
	memset(&clk_info, 0, sizeof(clk_info));
}

int gpex_clock_get_table_idx(int clock)
{
	int i;

	if (!clk_info.table || clk_info.table_size <= 0 || clock <= 0 ||
	    clock < clk_info.gpu_min_clock)
		return -1;

	for (i = 0; i < clk_info.table_size; i++) {
		if (clk_info.table[i].clock == clock)
			return i;
	}

	return -1;
}

int gpex_clock_get_clock_slow(void)
{
	return gpexbe_clock_get_rate();
}

int gpex_clock_set(int clk)
{
	int ret = 0, target_clk = 0;
	int prev_clk = 0;

	if (!gpex_pm_get_status(true))
		return -EHOSTDOWN;

	mutex_lock(&clk_info.clock_lock);

	if (!gpex_pm_get_power_status()) {
		mutex_unlock(&clk_info.clock_lock);
		return 0;
	}

	target_clk = gpu_check_target_clock(clk);
	if (target_clk < 0) {
		mutex_unlock(&clk_info.clock_lock);
		GPU_LOG(MALI_EXYNOS_ERROR, "%s: mismatch clock error (source %d, target %d)\n",
			__func__, clk, target_clk);
		return -EINVAL;
	}

	gpex_pm_lock();
	if (gpex_pm_get_status(false))
		prev_clk = gpex_clock_get_clock_slow();
	gpex_pm_unlock();

	ret = gpex_clock_set_helper(target_clk);
	/*
	 * CAL can reject a request while leaving the previous OPP active.
	 * Keep the governor index synchronized with the clock we actually
	 * have, but preserve the original CAL error for the caller.
	 */
	if (gpex_clock_get_table_idx(gpex_clock_get_cur_clock()) >= 0) {
		int sync_ret = gpex_dvfs_set_clock_callback();

		if (!ret)
			ret = sync_ret;
	}

	mutex_unlock(&clk_info.clock_lock);
	GPU_LOG(MALI_EXYNOS_DEBUG, "clk[%d -> %d] result=%d\n", prev_clk, target_clk, ret);
	return ret;
}

int gpex_clock_prepare_runtime_off(void)
{
	gpex_clock_update_time_in_state(clk_info.cur_clock);

	return 0;
}

int gpex_clock_lock_clock(gpex_clock_lock_cmd_t lock_command, gpex_clock_lock_type_t lock_type,
			  int clock)
{
	int i;
	bool dirty = false;
	unsigned long flags;
	int max_lock_clk = 0;
	int valid_clock = 0;

	/* TODO: there's no need to check dvfs status anymore since dvfs and clock setting is separate */
	//if (!gpex_dvfs_get_status())
	//	return 0;

	if ((lock_type < TMU_LOCK) || (lock_type >= NUMBER_LOCK)) {
		GPU_LOG(MALI_EXYNOS_ERROR, "%s: invalid lock type is called (%d)\n", __func__,
			lock_type);
		return -1;
	}

	valid_clock = clock;

	switch (lock_command) {
	case GPU_CLOCK_MAX_LOCK:
		gpex_dvfs_spin_lock(&flags);
		if (gpex_clock_get_table_idx(clock) < 0) {
			valid_clock = gpex_get_valid_gpu_clock(clock, false);
			if (valid_clock < 0) {
				gpex_dvfs_spin_unlock(&flags);
				GPU_LOG(MALI_EXYNOS_ERROR,
					"clock locking(type:%d) error: invalid clock value %d \n",
					lock_command, clock);
				return -1;
			}
			GPU_LOG(MALI_EXYNOS_DEBUG, "clock is changed to valid value[%d->%d]", clock,
				valid_clock);
		}
		clk_info.user_max_lock[lock_type] = valid_clock;
		clk_info.max_lock = valid_clock;

		if (clk_info.max_lock > 0) {
			for (i = 0; i < NUMBER_LOCK; i++) {
				if (clk_info.user_max_lock[i] > 0)
					clk_info.max_lock =
						MIN(clk_info.max_lock, clk_info.user_max_lock[i]);
			}
		} else {
			clk_info.max_lock = valid_clock;
		}

		gpex_dvfs_spin_unlock(&flags);

		if ((clk_info.max_lock > 0) && (gpex_clock_get_cur_clock() >= clk_info.max_lock))
			gpex_clock_set(clk_info.max_lock);

		GPU_LOG_DETAILED(MALI_EXYNOS_DEBUG, LSI_GPU_MAX_LOCK, lock_type, clock,
				 "lock max clk[%d], user lock[%d], current clk[%d]\n",
				 clk_info.max_lock, clk_info.user_max_lock[lock_type],
				 gpex_clock_get_cur_clock());
		break;
	case GPU_CLOCK_MIN_LOCK:
		gpex_dvfs_spin_lock(&flags);
		if (gpex_clock_get_table_idx(clock) < 0) {
			valid_clock = gpex_get_valid_gpu_clock(clock, true);
			if (valid_clock < 0) {
				gpex_dvfs_spin_unlock(&flags);
				GPU_LOG(MALI_EXYNOS_ERROR,
					"clock locking(type:%d) error: invalid clock value %d \n",
					lock_command, clock);
				return -1;
			}
			GPU_LOG(MALI_EXYNOS_DEBUG, "clock is changed to valid value[%d->%d]", clock,
				valid_clock);
		}
		clk_info.user_min_lock[lock_type] = valid_clock;
		clk_info.min_lock = valid_clock;

		if (clk_info.min_lock > 0) {
			for (i = 0; i < NUMBER_LOCK; i++) {
				if (clk_info.user_min_lock[i] > 0)
					clk_info.min_lock =
						MAX(clk_info.min_lock, clk_info.user_min_lock[i]);
			}
		} else {
			clk_info.min_lock = valid_clock;
		}

		max_lock_clk =
			(clk_info.max_lock == 0) ? gpex_clock_get_max_clock() : clk_info.max_lock;

		gpex_dvfs_spin_unlock(&flags);

		if ((clk_info.min_lock > 0) && (gpex_clock_get_cur_clock() < clk_info.min_lock) &&
		    (clk_info.min_lock <= max_lock_clk))
			gpex_clock_set(clk_info.min_lock);

		GPU_LOG_DETAILED(MALI_EXYNOS_DEBUG, LSI_GPU_MIN_LOCK, lock_type, clock,
				 "lock min clk[%d], user lock[%d], current clk[%d]\n",
				 clk_info.min_lock, clk_info.user_min_lock[lock_type],
				 gpex_clock_get_cur_clock());
		break;
	case GPU_CLOCK_MAX_UNLOCK:
		gpex_dvfs_spin_lock(&flags);
		clk_info.user_max_lock[lock_type] = 0;
		clk_info.max_lock = gpex_clock_get_max_clock();

		for (i = 0; i < NUMBER_LOCK; i++) {
			if (clk_info.user_max_lock[i] > 0) {
				dirty = true;
				clk_info.max_lock =
					MIN(clk_info.user_max_lock[i], clk_info.max_lock);
			}
		}

		if (!dirty)
			clk_info.max_lock = 0;

		gpex_dvfs_spin_unlock(&flags);
		GPU_LOG_DETAILED(MALI_EXYNOS_DEBUG, LSI_GPU_MAX_LOCK, lock_type, clock,
				 "unlock max clk\n");
		break;
	case GPU_CLOCK_MIN_UNLOCK:
		gpex_dvfs_spin_lock(&flags);
		clk_info.user_min_lock[lock_type] = 0;
		clk_info.min_lock = gpex_clock_get_min_clock();

		for (i = 0; i < NUMBER_LOCK; i++) {
			if (clk_info.user_min_lock[i] > 0) {
				dirty = true;
				clk_info.min_lock =
					MAX(clk_info.user_min_lock[i], clk_info.min_lock);
			}
		}

		if (!dirty)
			clk_info.min_lock = 0;

		gpex_dvfs_spin_unlock(&flags);
		GPU_LOG_DETAILED(MALI_EXYNOS_DEBUG, LSI_GPU_MIN_LOCK, lock_type, clock,
				 "unlock min clk\n");
		break;
	default:
		break;
	}

	return 0;
}

void gpex_clock_mutex_lock(void)
{
	mutex_lock(&clk_info.clock_lock);
}

void gpex_clock_mutex_unlock(void)
{
	mutex_unlock(&clk_info.clock_lock);
}

int gpex_clock_get_voltage(int clk)
{
	int idx = gpex_clock_get_table_idx(clk);

	if (idx >= 0 && idx < clk_info.table_size)
		return clk_info.table[idx].voltage;
	else {
		/* TODO: print error msg */
		return -EINVAL;
	}
}
