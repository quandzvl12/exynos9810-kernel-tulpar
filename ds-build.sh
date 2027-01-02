#!/bin/bash
#
# DS Build Script V3.5
# For Exynos9810 (Hybrid S9 / S9+ / Note9 / Note 10 Lite)
# Forked from Exynos8890 / Apollo Script
# Coded by AnanJaser1211 @ 2019-2022
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Main Dir
CR_DIR=$(pwd)
# Compiler Dir
CR_TC=../compiler
# Target ARCH
CR_ARCH=arm64
# Define proper arch and dir for dts files
CR_DTS=arch/$CR_ARCH/boot/dts/exynos
CR_DTS_SAMSUNG=arch/$CR_ARCH/boot/dts/samsung
# Define boot.img out dir
CR_OUT=$CR_DIR/DS/Out
CR_PRODUCT=$CR_DIR/DS/Product
# Kernel Zip Package
CR_ZIP=$CR_DIR/DS/kernelzip
CR_OUTZIP=$CR_OUT/kernelzip
# Presistant A.I.K Location
CR_AIK=$CR_DIR/DS/A.I.K
# Ramdisk Locations
CR_RAMDISK=$CR_DIR/DS/Ramdisk
CR_RAMDISK_N10L=$CR_DIR/DS/Ramdisk_N10L
# Compiled image name and location (Image/zImage)
CR_KERNEL=$CR_DIR/arch/$CR_ARCH/boot/Image
# Compiled dtb / dtbo
CR_DTB=$CR_DIR/arch/$CR_ARCH/boot/dtb.img
CR_DTBO=$CR_DIR/arch/$CR_ARCH/boot/dtbo.img
# defconfig dir
CR_DEFCONFIG=$CR_DIR/arch/$CR_ARCH/configs
# Kernel Name and Version
CR_VERSION=V2.1
CR_NAME=Q-Kernel
# Thread count
CR_JOBS=$(nproc --all)
# Target Android version
CR_ANDROID=q
CR_PLATFORM=13.0.0
# Current Date
CR_DATE=$(date +%d.%m.%Y)
# General init
export KSU_MANUAL_HOOK=y
export CONFIG_KSU_MANUAL_HOOK=y
# KernelSU-Next: Duhan V2.1 legacy pin aff55cb1 (v3.4.2, UAPI 7)
CR_KSU_PIN=aff55cb161b41be6668079b32db9b8609c7640fa
CR_KSU_TAG=v3.4.2
CR_KSU_PATCH=$CR_DIR/patches/kernelsu-next-legacy-aff55cb1-exynos9810.patch
export KSU_VERSION_TAG_OVERRIDE=$CR_KSU_TAG
export KSU_VERSION_OVERRIDE=33355
export ANDROID_MAJOR_VERSION=$CR_ANDROID
export PLATFORM_VERSION=$CR_PLATFORM
export $CR_ARCH

##########################################
# Device specific Variables [SM-G960X]
CR_CONFIG_G960=starlte_defconfig
CR_VARIANT_G960F=G960F
CR_VARIANT_G960N=G960N
# Device specific Variables [SM-G965X]
CR_CONFIG_G965=star2lte_defconfig
CR_VARIANT_G965F=G965F
CR_VARIANT_G965N=G965N
# Device specific Variables [SM-N960X]
CR_CONFIG_N960=crownlte_defconfig
CR_VARIANT_N960F=N960F
CR_VARIANT_N960N=N960N
# Device specific Variables [SM-N770F]
CR_CONFIG_N770=r7_defconfig
CR_VARIANT_N770F=N770F
# Common configs
CR_CONFIG_9810=exynos9810_defconfig
CR_CONFIG_SPLIT=NULL
CR_CONFIG_DS=duhan_defconfig
CR_CONFIG_QKERNEL=qkernel_defconfig
CR_CONFIG_INTL=eur_defconfig
CR_CONFIG_KOR=kor_defconfig
CR_SELINUX="${CR_SELINUX:-2}"
CR_KSU="${CR_KSU:-y}"
CR_ENG="${CR_ENG:-n}"
CR_CLEAN="${CR_CLEAN:-n}"
# Default Compilation
DEFAULT_TARGET=6   # crownlte KOR (N960N)
DEFAULT_COMPILER=5 # Google Clang 24
DEFAULT_SELINUX=2  # enforce
DEFAULT_KSU=y      # enabled
DEFAULT_ENG=n      # disabled
DEFAULT_CLEAN=n    # dirty
#####################################################

# Compiler Selection
BUILD_COMPILER()
{

# Auto download and setup compilers
# For manually adding compiler, add it under
# ../compiler/clang-custom and select option 9

if [ "$CR_COMPILER" = "1" ]; then
	CR_CLANG_URL=https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/llvm-r416183/clang-r416183.tar.gz
	CR_CLANG=$CR_TC/clang-12.0.4-r416183
fi
if [ "$CR_COMPILER" = "2" ]; then
	CR_CLANG_URL=https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/llvm-r450784/clang-r450784b.tar.gz
	CR_CLANG=$CR_TC/clang-14.0.4-r450784
fi
if [ "$CR_COMPILER" = "3" ]; then
	CR_CLANG_URL=https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/llvm-r522817/clang-r522817.tar.gz
	CR_CLANG=$CR_TC/clang-18.0.1-r522817
fi
if [ "$CR_COMPILER" = "4" ]; then
	CR_CLANG_URL=https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/main/clang-r547379.tar.gz
	CR_CLANG=$CR_TC/clang-20.0.0-r547379
fi
if [ "$CR_COMPILER" = "5" ]; then
	CR_CLANG_URL=https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/heads/mirror-goog-main-llvm-toolchain-source/clang-r639965.tar.gz
	CR_CLANG=$CR_TC/clang-24.0.1-r639965
fi
if [ "$CR_COMPILER" = "6" ]; then
	CR_CLANG_URL=https://github.com/Neutron-Toolchains/clang-build-catalogue/releases/download/05012024/neutron-clang-05012024.tar.zst
	CR_CLANG=$CR_TC/neutron-clang-18.0.0
fi
if [ "$CR_COMPILER" = "7" ]; then
	CR_CLANG_URL=https://github.com/Neutron-Toolchains/clang-build-catalogue/releases/download/10032024/neutron-clang-10032024.tar.zst
	CR_CLANG=$CR_TC/neutron-clang-19.0.0
fi
if [ "$CR_COMPILER" = "8" ]; then
	CR_CLANG=$CR_TC/neutron-clang-20.0.0
fi
if [ "$CR_COMPILER" = "9" ]; then
	CR_CLANG=$CR_TC/clang-custom
fi

if [ "$CR_COMPILER" != "9" ]; then
	if [ ! -d "$CR_CLANG/bin" ] || [ ! -d "$CR_CLANG/lib" ]; then
		echo " "
		echo " $CR_CLANG compiler is missing"
		echo " "
		echo " "
		read -p "Download Toolchain ? (y/n) > " TC_DL
		if [ "$TC_DL" = "y" ]; then
			echo "Checking URL validity..."
			URL=$CR_CLANG_URL
			if curl --output /dev/null --silent --head --fail "$URL"; then
				echo "URL exists: $URL"
				echo "Downloading $CR_CLANG"
				if [ ! -e "$CR_TC" ]; then
					mkdir "$CR_TC"
				fi
				if [ ! -e "$CR_CLANG" ]; then
					mkdir "$CR_CLANG"
				else
					rm -rf "$CR_CLANG"
					mkdir "$CR_CLANG"
				fi
				if [[ "$URL" == *.tar.zst ]]; then
					wget -qO- "$URL" | tar --use-compress-program=unzstd -xv -C "$CR_CLANG"
				else
					curl -fSL "$URL" | tar -xz -C "$CR_CLANG"
				fi
				if [ $? -ne 0 ]; then
					echo "Download failed or was incomplete"
					echo "Setup Compiler and try again"
					exit 1
				fi
				if [ "$CR_COMPILER" = "6" ] || [ "$CR_COMPILER" = "7" ]; then
					cd "$CR_CLANG"
					bash <(curl -s "https://raw.githubusercontent.com/Neutron-Toolchains/antman/main/antman") --patch=glibc
					cd "$CR_DIR"
				fi
				echo "Compiler Downloaded."
			else
				echo "Invalid URL: $URL"
				exit 1
			fi
		else
			echo " Aborting "
			echo " Setup Compiler and try again"
			exit 1
		fi
	fi
else
	if [ ! -d "$CR_CLANG/bin" ] || [ ! -d "$CR_CLANG/lib" ]; then
		echo "clang-custom compiler is missing in $CR_TC/clang-custom"
		exit 1
	fi
fi

# Clang Features (18 and higher)
if [ "$CR_COMPILER" -ge 3 ]; then
	export CONFIG_THINLTO=y
	export CONFIG_UNIFIEDLTO=y
	export CONFIG_LLVM_MLGO_REGISTER=y
	export CONFIG_LLVM_POLLY=y
	export CONFIG_LLVM_DFA_JUMP_THREAD=y
fi

CLEAN_PATH=$(echo "$PATH" | tr ':' '\n' | grep -v '^/mnt/' | tr '\n' ':' | sed 's/:$//')
export PATH="$CR_CLANG/bin:$CR_CLANG/lib:${CLEAN_PATH:-$PATH}"
export CC=$CR_CLANG/bin/clang
export REAL_CC=$CR_CLANG/bin/clang
export LD=$CR_CLANG/bin/ld.lld
export AR=$CR_CLANG/bin/llvm-ar
export NM=$CR_CLANG/bin/llvm-nm
export OBJCOPY=$CR_CLANG/bin/llvm-objcopy
export OBJDUMP=$CR_CLANG/bin/llvm-objdump
export READELF=$CR_CLANG/bin/llvm-readelf
export STRIP=$CR_CLANG/bin/llvm-strip
export LLVM=1
export KALLSYMS_EXTRA_PASS=1
export ARCH=arm64 && export SUBARCH=arm64
compile="make ARCH=arm64 CC=clang KSU_FORCE_NO_PREINIT=1"
CR_COMPILER_ARG="$CR_CLANG"
}

# Clean-up Function
BUILD_CLEAN()
{
if [[ "$CR_CLEAN" =~ ^[yY]$ ]]; then
	$compile clean && $compile mrproper
	rm -rf "$CR_DTB"
	rm -rf "$CR_DTBO"
	rm -rf "$CR_KERNEL"
	rm -rf "$CR_DTS"/.*.tmp
	rm -rf "$CR_DTS"/.*.cmd
	rm -rf "$CR_DTS"/*.dtb
	rm -rf "$CR_DTS_SAMSUNG"/.*.tmp
	rm -rf "$CR_DTS_SAMSUNG"/.*.cmd
	rm -rf "$CR_DTS_SAMSUNG"/*.dtbo
	rm -rf "$CR_DIR/.config"
	rm -rf "$CR_DIR/.version"
	rm -rf "$CR_DEFCONFIG/tmp_defconfig"
	rm -rf "$CR_OUT"/*.img
	rm -rf "$CR_OUT"/*.zip
else
	rm -rf "$CR_DTB"
	rm -rf "$CR_DTBO"
	rm -rf "$CR_KERNEL"
	rm -rf "$CR_DTS"/.*.tmp
	rm -rf "$CR_DTS"/.*.cmd
	rm -rf "$CR_DTS"/*.dtb
	rm -rf "$CR_DTS_SAMSUNG"/.*.tmp
	rm -rf "$CR_DTS_SAMSUNG"/.*.cmd
	rm -rf "$CR_DTS_SAMSUNG"/*.dtbo
	rm -rf "$CR_DIR/.config"
	rm -rf "$CR_DEFCONFIG/tmp_defconfig"
fi
}

# Kernel Name Function
BUILD_IMAGE_NAME()
{
	CR_IMAGE_NAME=$CR_NAME-$CR_VERSION-$CR_VARIANT-$CR_DATE
	# Keep the ROM/kernel-reported custom name stable; package naming stays versioned.
	CR_LOCALVERSION=$CR_NAME
	zver=$CR_NAME-$CR_VERSION-$CR_DATE
}

# Build options
BUILD_OPTIONS()
{
	if [ -d "KernelSU-Next/.git" ] || [ -f "KernelSU-Next/.git" ]; then
		KSU_GIT_COUNT=$(git -C KernelSU-Next rev-list --count HEAD 2>/dev/null)
		KSU_GIT_TAG=${KSU_VERSION_TAG_OVERRIDE:-$(git -C KernelSU-Next describe --tags --abbrev=0 2>/dev/null)}
		KSU_OFFSET=$(grep -oP '(?<=expr 30000 \+ \$\(KSU_GIT_VERSION\) \+ )[0-9]+' drivers/kernelsu/Kbuild 2>/dev/null || echo 289)
		if [ -n "$KSU_VERSION_OVERRIDE" ]; then
			KSU_VERSION=$KSU_VERSION_OVERRIDE
		elif [ -n "$KSU_GIT_COUNT" ]; then
			KSU_VERSION=$((30000 + KSU_GIT_COUNT + ${KSU_OFFSET:-289}))
		fi
	fi
	echo "----------------------------------------------"
	echo " DS Kernel Build Options "
	echo " "
	echo " Kernel		- $CR_IMAGE_NAME"
	echo " Device		- $CR_VARIANT"
	echo " Compiler	- $CR_COMPILER_ARG"
	if [[ "$CR_CLEAN" =~ ^[yY]$ ]]; then
		echo " Env		- Clean Build"
	else
		echo " Env		- Dirty Build"
	fi
	if [ "$CR_SELINUX" = "1" ]; then
		echo " SELinux	- Permissive"
	else
		echo " SELinux	- Enforcing"
	fi
	if [[ "$CR_KSU" =~ ^[yY]$ ]]; then
		if [ -n "$KSU_VERSION" ]; then
			echo " KernelSU	- Version: $KSU_VERSION (${KSU_GIT_TAG:-$CR_KSU_TAG}) [Manual Hook]"
		else
			echo " KernelSU	- Enabled [Manual Hook]"
		fi
	else
		echo " KernelSU	- Disabled"
	fi
	if [[ "$CR_ENG" =~ ^[yY]$ ]]; then
		echo " Engineering	- Enabled"
	else
		echo " Engineering	- Disabled"
	fi
	echo " "
}

# Config Generation Function
BUILD_GENERATE_CONFIG()
{
	echo "----------------------------------------------"
	echo " Generating defconfig for $CR_VARIANT"
	echo " "
	BUILD_CLEAN
	if [ -e "$CR_DEFCONFIG/tmp_defconfig" ]; then
		echo " Clean-up old config "
		rm -rf "$CR_DEFCONFIG/tmp_defconfig"
	fi
	echo " Base	- $CR_CONFIG "
	cp -f "$CR_DEFCONFIG/$CR_CONFIG" "$CR_DEFCONFIG/tmp_defconfig"
	echo "" >> "$CR_DEFCONFIG/tmp_defconfig"
	if [ "$CR_CONFIG_SPLIT" = "NULL" ]; then
		echo " No split config support! "
	else
		echo " Device - $CR_CONFIG_SPLIT "
		cat "$CR_DEFCONFIG/$CR_CONFIG_SPLIT" >> "$CR_DEFCONFIG/tmp_defconfig"
		echo "" >> "$CR_DEFCONFIG/tmp_defconfig"
	fi
	if [ "$CR_CONFIG_REGION" != "NULL" ]; then
		echo " Region	- $CR_CONFIG_REGION "
		cat "$CR_DEFCONFIG/$CR_CONFIG_REGION" >> "$CR_DEFCONFIG/tmp_defconfig"
		echo "" >> "$CR_DEFCONFIG/tmp_defconfig"
	fi
	echo " DS	- $CR_CONFIG_DS "
	cat "$CR_DEFCONFIG/$CR_CONFIG_DS" >> "$CR_DEFCONFIG/tmp_defconfig"
	echo "" >> "$CR_DEFCONFIG/tmp_defconfig"
	if [ "$CR_TARGET" = "3" ] || [ "$CR_TARGET" = "6" ]; then
		echo " Q-Kernel - $CR_CONFIG_QKERNEL "
		cat "$CR_DEFCONFIG/$CR_CONFIG_QKERNEL" >> "$CR_DEFCONFIG/tmp_defconfig"
		echo "" >> "$CR_DEFCONFIG/tmp_defconfig"
	fi
	if [ -n "$CR_CONFIG_MACH" ]; then
		echo " Target	- $CR_CONFIG_MACH "
		echo "$CR_CONFIG_MACH=y" >> "$CR_DEFCONFIG/tmp_defconfig"
		echo "" >> "$CR_DEFCONFIG/tmp_defconfig"
	fi
	if [ "$CR_SELINUX" = "1" ]; then
		echo " Building SELinux Permissive Kernel"
		echo "CONFIG_ALWAYS_PERMISSIVE=y" >> "$CR_DEFCONFIG/tmp_defconfig"
		CR_IMAGE_NAME=$CR_IMAGE_NAME-Permissive
		zver=$zver-Permissive
	else
		echo " Building SELinux Enforced Kernel"
	fi
	if [[ "$CR_KSU" =~ ^[yY]$ ]]; then
		echo " Building KernelSU"
		if [ "$(git -C "$CR_DIR/KernelSU-Next" rev-parse HEAD 2>/dev/null)" != "$CR_KSU_PIN" ]; then
			echo " KernelSU-Next must be at $CR_KSU_PIN (git submodule update --init)"
			exit 1
		fi
		if git -C "$CR_DIR/KernelSU-Next" apply --reverse --check "$CR_KSU_PATCH" 2>/dev/null; then
			echo " KernelSU-Next 4.9 patch already applied"
		else
			git -C "$CR_DIR/KernelSU-Next" apply --check "$CR_KSU_PATCH" || exit 1
			git -C "$CR_DIR/KernelSU-Next" apply "$CR_KSU_PATCH" || exit 1
		fi
		# KernelSU-Next preinit needs statx/time64 UAPI absent from this legacy 4.9 tree.
		# Use upstream KSU_NO_PREINIT fallback; keep the KernelSU core enabled.
		python3 - "$CR_DIR/KernelSU-Next/kernel/Kbuild" <<'PY'
from pathlib import Path
import sys
path = Path(sys.argv[1])
source = path.read_text()
guard = "ifeq ($(KSU_FORCE_NO_PREINIT),1)\n$(warning -- KernelSU: preinit disabled for legacy 4.9 target)\nccflags-y += -DKSU_NO_PREINIT\nelse\n"
marker = "KSU_UAPI_INC := $(objtree)/usr/include\n"
tail = "$(warning -- KernelSU: $(KSU_UAPI_INC) not found, preinit disabled)\nccflags-y += -DKSU_NO_PREINIT\nendif\n"
if guard not in source:
    if source.count(marker) != 1 or source.count(tail) != 1:
        raise SystemExit("KernelSU-Next Kbuild anchors changed; refusing unsafe edit")
    source = source.replace(marker, marker + guard, 1)
    source = source.replace(tail, tail + "endif\n", 1)
    path.write_text(source)
if guard not in path.read_text() or "ccflags-y += -DKSU_NO_PREINIT" not in path.read_text():
    raise SystemExit("KernelSU-Next legacy preinit fallback was not installed")
PY
		echo "CONFIG_KSU=y" >> "$CR_DEFCONFIG/tmp_defconfig"
		echo "CONFIG_KSU_MANUAL_HOOK=y" >> "$CR_DEFCONFIG/tmp_defconfig"
		CR_IMAGE_NAME=$CR_IMAGE_NAME-KSU
		zver=$zver-KernelSU
	else
		echo "# CONFIG_KSU is not set" >> "$CR_DEFCONFIG/tmp_defconfig"
	fi
	if [[ "$CR_ENG" =~ ^[yY]$ ]]; then
		echo " Building Engineering Mode"
		cat << 'EOF' >> "$CR_DEFCONFIG/tmp_defconfig"
CONFIG_EXYNOS_ITMON=y
CONFIG_EXYNOS_SNAPSHOT=y
CONFIG_EXYNOS_SNAPSHOT_LOGGING_SMC_CALL=y
CONFIG_EXYNOS_CORESIGHT=y
CONFIG_EXYNOS_CORESIGHT_PC_INFO=y
CONFIG_EXYNOS_CONSOLE_DEBUGGER=y
CONFIG_EXYNOS_CONSOLE_DEBUGGER_INTERFACE=y
CONFIG_EXYNOS_FLEXPMU_DBG=y
CONFIG_SEC_DEBUG=y
CONFIG_SEC_DEBUG_RESET_REASON=y
CONFIG_SEC_DEBUG_EXTRA_INFO=y
CONFIG_SEC_DEBUG_HW_PARAM=y
CONFIG_SEC_DEBUG_UPLOAD=y
CONFIG_SEC_DEBUG_TSP_LOG=y
CONFIG_SEC_DEBUG_AUTO_SUMMARY=y
CONFIG_SEC_DEBUG_AUTO_COMMENT=y
CONFIG_SEC_DEBUG_LAST_KMSG=y
CONFIG_SEC_DEBUG_INIT_LOG=y
CONFIG_SEC_DEBUG_PPMPU=y
CONFIG_SEC_DEBUG_BRANCH_VERIFIER=y
CONFIG_SEC_DEBUG_INIT_EXIT_PANIC=y
CONFIG_SEC_DEBUG_SOFTDOG_PWDT=y
CONFIG_SEC_UPLOAD=y
CONFIG_SEC_BOOTSTAT=y
CONFIG_MALI_GATOR_SUPPORT=y
CONFIG_MALI_MIDGARD_ENABLE_TRACE=y
CONFIG_MALI_DEBUG_SYS=y
CONFIG_MALI_DEBUG_KERNEL_SYSFS=y
CONFIG_MALI_EXYNOS_DEBUG=y
CONFIG_LOGGING_BIGDATA_BUG=y
CONFIG_SEC_DISPLAYPORT_BIGDATA=y
CONFIG_SEC_PM_BIGDATA=y
CONFIG_PROFILING=y
CONFIG_PM_DEBUG=y
CONFIG_PM_SLEEP_DEBUG=y
CONFIG_SCHED_DEBUG=y
CONFIG_SCHEDSTATS=y
CONFIG_CONTEXT_SWITCH_TRACER=y
CONFIG_ENABLE_DEFAULT_TRACERS=y
EOF
	fi
	# Disable git SCM version suffix to prevent UTS_RELEASE > 64 chars limit
	echo "# CONFIG_LOCALVERSION_AUTO is not set" >> "$CR_DEFCONFIG/tmp_defconfig"
	echo " $CR_VARIANT config generated "
	echo " "
	CR_CONFIG=tmp_defconfig
}

# Kernel information Function
BUILD_OUT()
{
	if [ -d "KernelSU-Next/.git" ] || [ -f "KernelSU-Next/.git" ]; then
		KSU_GIT_COUNT=$(git -C KernelSU-Next rev-list --count HEAD 2>/dev/null)
		KSU_GIT_TAG=${KSU_VERSION_TAG_OVERRIDE:-$(git -C KernelSU-Next describe --tags --abbrev=0 2>/dev/null)}
		KSU_OFFSET=$(grep -oP '(?<=expr 30000 \+ \$\(KSU_GIT_VERSION\) \+ )[0-9]+' drivers/kernelsu/Kbuild 2>/dev/null || echo 289)
		if [ -n "$KSU_VERSION_OVERRIDE" ]; then
			KSU_VERSION=$KSU_VERSION_OVERRIDE
		elif [ -n "$KSU_GIT_COUNT" ]; then
			KSU_VERSION=$((30000 + KSU_GIT_COUNT + ${KSU_OFFSET:-289}))
		fi
	fi
	echo "----------------------------------------------"
	echo " Kernel		- $CR_IMAGE_NAME"
	echo " Device		- $CR_VARIANT"
	echo " Compiler	- $CR_COMPILER_ARG"
	if [[ "$CR_CLEAN" =~ ^[yY]$ ]]; then
		echo " Env		- Clean Build"
	else
		echo " Env		- Dirty Build"
	fi
	if [ "$CR_SELINUX" = "1" ]; then
		echo " SELinux	- Permissive"
	else
		echo " SELinux	- Enforcing"
	fi
	if [[ "$CR_KSU" =~ ^[yY]$ ]]; then
		if [ -n "$KSU_VERSION" ]; then
			echo " KernelSU	- Version: $KSU_VERSION (${KSU_GIT_TAG:-$CR_KSU_TAG}) [Manual Hook]"
		else
			echo " KernelSU	- Enabled [Manual Hook]"
		fi
	else
		echo " KernelSU	- Disabled"
	fi
	if [[ "$CR_ENG" =~ ^[yY]$ ]]; then
		echo " Engineering	- Enabled"
	else
		echo " Engineering	- Disabled"
	fi
	echo "----------------------------------------------"
	echo "$CR_VARIANT kernel build finished."
	echo "Compiled DTB Size = $sizdT Kb"
	echo "Kernel Image Size = $sizT Kb"
	if [ "$CR_MKZIP" = "y" ] && [ -s "$CR_PRODUCT/$CR_IMAGE_NAME.zip" ]; then
		sizpkg=$(du -k "$CR_PRODUCT/$CR_IMAGE_NAME.zip" | cut -f1)
		echo "Flashable ZIP Size = $sizpkg Kb"
		echo "$CR_PRODUCT/$CR_IMAGE_NAME.zip Ready"
	else
		echo "Boot Image   Size = $sizkT Kb"
		echo "$CR_PRODUCT/$CR_IMAGE_NAME.img Ready"
	fi
	if [ "$CR_TARGET" = "7" ] && [ -e "$CR_PRODUCT/$CR_IMAGE_NAME-dtbo.img" ]; then
		echo "$CR_PRODUCT/$CR_IMAGE_NAME-dtbo.img Ready"
	fi
	echo "----------------------------------------------"
}

# Kernel Compile Function
BUILD_ZIMAGE()
{
	echo "----------------------------------------------"
	echo " "
	echo "Building zImage for $CR_VARIANT"
	export LOCALVERSION=-$CR_LOCALVERSION
	echo "Make $CR_CONFIG"
	$compile $CR_CONFIG
	echo "Make Kernel with $CR_COMPILER_ARG"
	$compile -j$CR_JOBS
	if [[ "$CR_KSU" =~ ^[yY]$ ]]; then
		echo "KernelSU-Next preinit runner intentionally disabled for the legacy 4.9 target."
	fi
	if [ ! -e "$CR_KERNEL" ]; then
		echo "Image Failed to Compile"
		echo " Abort "
		exit 1
	fi
	sizT=$(du -k "$CR_KERNEL" | cut -f1)
	echo " "
	echo "----------------------------------------------"
}

# Device-Tree compile Function
BUILD_DTB()
{
	echo "----------------------------------------------"
	echo " "
	echo "Checking DTB for $CR_VARIANT"
	if [ "$CR_TARGET" = "7" ]; then
		echo "Building DTBO image for N10L"
		python3 "$CR_DIR/scripts/mkdtboimg.py" create "$CR_DTBO" --page_size=2048 \
			"$CR_DIR/$CR_DTS_SAMSUNG/exynos9810-r7_eur_open_00.dtbo" --custom0=0x0 --custom1=0x0 \
			"$CR_DIR/$CR_DTS_SAMSUNG/exynos9810-r7_eur_open_01.dtbo" --custom0=0x1 --custom1=0x1 \
			"$CR_DIR/$CR_DTS_SAMSUNG/exynos9810-r7_eur_open_02.dtbo" --custom0=0x2 --custom1=0x2 \
			"$CR_DIR/$CR_DTS_SAMSUNG/exynos9810-r7_eur_open_03.dtbo" --custom0=0x3 --custom1=0x3 \
			"$CR_DIR/$CR_DTS_SAMSUNG/exynos9810-r7_eur_open_04.dtbo" --custom0=0x4 --custom1=0x4 \
			"$CR_DIR/$CR_DTS_SAMSUNG/exynos9810-r7_eur_open_05.dtbo" --custom0=0x5 --custom1=0xff
		if [ ! -e "$CR_DTBO" ]; then
			echo "DTBO Failed to Compile"
			echo " Abort "
			exit 1
		fi
		echo "Building Android DTB Table for N10L"
		if [ -f "$CR_DIR/$CR_DTS/exynos9810.dtb" ]; then
			python3 "$CR_DIR/scripts/mkdtboimg.py" create "$CR_DTB" --page_size=2048 --custom1=0xff "$CR_DIR/$CR_DTS/exynos9810.dtb"
		else
			echo "N10L exynos9810.dtb not found!"
			exit 1
		fi
	fi
	if [ ! -e "$CR_DTB" ]; then
		echo "DTB Failed to Compile"
		echo " Abort "
		exit 1
	else
		echo "DTB Compiled at $CR_DTB"
	fi
	sizdT=$(du -k "$CR_DTB" | cut -f1)
	rm -rf "$CR_DTS"/.*.tmp "$CR_DTS"/.*.cmd "$CR_DTS"/*.dtb
	rm -rf "$CR_DTS_SAMSUNG"/.*.tmp "$CR_DTS_SAMSUNG"/.*.cmd "$CR_DTS_SAMSUNG"/*.dtbo
	echo " "
	echo "----------------------------------------------"
}

# Ramdisk Function
PACK_BOOT_IMG()
{
	echo "----------------------------------------------"
	echo " "
	echo "Building Boot.img for $CR_VARIANT"
	cp -rf "$CR_RAMDISK"/* "$CR_AIK"
	if [ -f "$CR_AIK/split_img/boot.img-cmdline" ]; then
		if [ "$CR_SELINUX" = "1" ]; then
			sed -i 's/androidboot.selinux=enforce/androidboot.selinux=permissive/g' "$CR_AIK/split_img/boot.img-cmdline"
		else
			sed -i 's/androidboot.selinux=permissive/androidboot.selinux=enforce/g' "$CR_AIK/split_img/boot.img-cmdline"
		fi
	fi
	mv "$CR_KERNEL" "$CR_AIK/split_img/boot.img-zImage"
	mkdir -p "$CR_PRODUCT" "$CR_OUT"
	if [ "$CR_TARGET" = "7" ]; then
		cp "$CR_DTB" "$CR_OUT/$CR_IMAGE_NAME-dtb.img"
		mv "$CR_DTB" "$CR_AIK/split_img/boot.img-dtb"
		echo "Packing N10L ramdisk cpio.gz..."
		(cd "$CR_AIK/ramdisk" && find . -mindepth 1 ! -name '.PLACEHOLDER' | sed 's|^\./||' | sort | cpio -o -H newc --owner=0:0 --quiet | gzip -9 > "$CR_AIK/split_img/boot.img-ramdisk.cpio.gz")
		echo "Packaging Boot Image with Header v2 (mkbootimg.py)..."
		CMDLINE=$(cat "$CR_AIK/split_img/boot.img-cmdline")
		python3 "$CR_DIR/scripts/mkbootimg.py" \
			--kernel "$CR_AIK/split_img/boot.img-zImage" \
			--ramdisk "$CR_AIK/split_img/boot.img-ramdisk.cpio.gz" \
			--dtb "$CR_AIK/split_img/boot.img-dtb" \
			--cmdline "$CMDLINE" \
			--board "SRPSI06A009" \
			--base 0x10000000 \
			--pagesize 2048 \
			--kernel_offset 0x00008000 \
			--ramdisk_offset 0x01000000 \
			--second_offset 0xf0000000 \
			--tags_offset 0x00000100 \
			--dtb_offset 0x00000000 \
			--os_version 13.0.0 \
			--os_patch_level 2024-02 \
			--header_version 2 \
			-o "$CR_AIK/image-new.img"
	else
		mv "$CR_DTB" "$CR_AIK/split_img/boot.img-dtb"
		"$CR_AIK/repackimg.sh"
	fi
	if [ ! -e "$CR_AIK/image-new.img" ]; then
		echo "Boot Image Failed to pack"
		echo " Abort "
		exit 1
	fi
	echo -n "SEANDROIDENFORCE" >> "$CR_AIK/image-new.img"
	cp "$CR_AIK/image-new.img" "$CR_PRODUCT/$CR_IMAGE_NAME.img"
	# Preserve build outputs before BUILD_CLEAN removes the working-tree files.
	cp "$CR_AIK/split_img/boot.img-zImage" "$CR_PRODUCT/$CR_IMAGE_NAME-Image"
	cp "$CR_AIK/split_img/boot.img-dtb" "$CR_PRODUCT/$CR_IMAGE_NAME-dtb.img"
	if [ -s "$CR_DIR/.config" ]; then
		cp "$CR_DIR/.config" "$CR_PRODUCT/$CR_IMAGE_NAME.config"
	else
		echo "ERROR: generated .config is missing before cleanup."
		exit 1
	fi
	mv "$CR_AIK/image-new.img" "$CR_OUT/$CR_IMAGE_NAME.img"
	sizkT=$(du -k "$CR_OUT/$CR_IMAGE_NAME.img" | cut -f1)
	if [ "$CR_TARGET" = "7" ] && [ -e "$CR_DTBO" ]; then
		cp "$CR_DTBO" "$CR_PRODUCT/$CR_IMAGE_NAME-dtbo.img"
		cp "$CR_DTBO" "$CR_OUT/$CR_IMAGE_NAME-dtbo.img"
		echo "DTBO image exported to $CR_OUT/$CR_IMAGE_NAME-dtbo.img"
	fi
	echo " "
	"$CR_AIK/cleanup.sh"
	BUILD_CLEAN
}

# Single Target Build Function
BUILD()
{
	CR_CONFIG_MACH=""
	if [ "$CR_TARGET" = "1" ]; then
		echo " Galaxy S9 INTL"
		CR_CONFIG_SPLIT=$CR_CONFIG_G960
		CR_CONFIG_REGION=$CR_CONFIG_INTL
		CR_VARIANT=$CR_VARIANT_G960F
		CR_CONFIG_MACH="CONFIG_MACH_EXYNOS9810_STARLTE_EUR_OPEN"
	fi
	if [ "$CR_TARGET" = "2" ]; then
		echo " Galaxy S9+ INTL"
		CR_CONFIG_SPLIT=$CR_CONFIG_G965
		CR_CONFIG_REGION=$CR_CONFIG_INTL
		CR_VARIANT=$CR_VARIANT_G965F
		CR_CONFIG_MACH="CONFIG_MACH_EXYNOS9810_STAR2LTE_EUR_OPEN"
	fi
	if [ "$CR_TARGET" = "3" ]; then
		echo " Galaxy Note9 INTL"
		CR_CONFIG_SPLIT=$CR_CONFIG_N960
		CR_CONFIG_REGION=$CR_CONFIG_INTL
		CR_VARIANT=$CR_VARIANT_N960F
		CR_CONFIG_MACH="CONFIG_MACH_EXYNOS9810_CROWNLTE_EUR_OPEN"
	fi
	if [ "$CR_TARGET" = "4" ]; then
		echo " Galaxy S9 KOR"
		CR_CONFIG_SPLIT=$CR_CONFIG_G960
		CR_CONFIG_REGION=$CR_CONFIG_KOR
		CR_VARIANT=$CR_VARIANT_G960N
		CR_CONFIG_MACH="CONFIG_MACH_EXYNOS9810_STARLTE_KOR"
	fi
	if [ "$CR_TARGET" = "5" ]; then
		echo " Galaxy S9+ KOR"
		CR_CONFIG_SPLIT=$CR_CONFIG_G965
		CR_CONFIG_REGION=$CR_CONFIG_KOR
		CR_VARIANT=$CR_VARIANT_G965N
		CR_CONFIG_MACH="CONFIG_MACH_EXYNOS9810_STAR2LTE_KOR"
	fi
	if [ "$CR_TARGET" = "6" ]; then
		echo " Galaxy Note9 KOR"
		CR_CONFIG_SPLIT=$CR_CONFIG_N960
		CR_CONFIG_REGION=$CR_CONFIG_KOR
		CR_VARIANT=$CR_VARIANT_N960N
		CR_CONFIG_MACH="CONFIG_MACH_EXYNOS9810_CROWNLTE_KOR"
	fi
	CR_CONFIG=$CR_CONFIG_9810
	if [ "$CR_TARGET" = "7" ]; then
		echo " Galaxy Note 10 Lite (N10L)"
		CR_CONFIG_SPLIT=$CR_CONFIG_N770
		CR_CONFIG_REGION=NULL
		CR_VARIANT=$CR_VARIANT_N770F
		CR_CONFIG_MACH="CONFIG_MACH_EXYNOS9810_R7"
		CR_RAMDISK=$CR_RAMDISK_N10L
	else
		CR_RAMDISK=$CR_DIR/DS/Ramdisk
	fi
	BUILD_COMPILER
	BUILD_CLEAN
	BUILD_IMAGE_NAME
	BUILD_GENERATE_CONFIG
	BUILD_OPTIONS
	BUILD_ZIMAGE
	BUILD_DTB
	if [ "$CR_MKZIP" = "y" ]; then
		echo " Start Build ZIP Process "
		PACK_KERNEL_ZIP
	else
		PACK_BOOT_IMG
		BUILD_OUT
	fi
}

# Multi-Target Build Function
BUILD_ALL()
{
	echo "----------------------------------------------"
	echo " Compiling ALL targets "
	for t in 1 2 3 4 5 6 7; do
		CR_TARGET=$t
		BUILD
	done
}

# Preconfigured Debug build
BUILD_DEBUG()
{
	echo "----------------------------------------------"
	echo " DEBUG : Debug build initiated "
	CR_TARGET=3
	CR_COMPILER=4
	CR_SELINUX=2
	CR_KSU="n"
	CR_CLEAN="n"
	BUILD
	echo "----------------------------------------------"
	echo " DEBUG : build completed "
	echo "----------------------------------------------"
	exit 0
}

# Automated GitHub Release Function
BUILD_GITHUB_RELEASE()
{
	echo "----------------------------------------------"
	echo " Initiating Automated GitHub Release Build "
	echo " This will compile 4 ZIPs (Enforcing/Permissive + KSU/No-KSU)"
	echo "----------------------------------------------"

	CR_MKZIP="y"
	CR_CLEAN="n"

	echo "=== [0/4] Initial Workspace Cleanup ==="
	rm -rf "$CR_DTB" "$CR_DTBO" "$CR_KERNEL"
	rm -rf "$CR_DTS"/.*.tmp "$CR_DTS"/.*.cmd "$CR_DTS"/*.dtb
	rm -rf "$CR_DTS_SAMSUNG"/.*.tmp "$CR_DTS_SAMSUNG"/.*.cmd "$CR_DTS_SAMSUNG"/*.dtbo
	rm -rf "$CR_DIR/.config" "$CR_DIR/.version" "$CR_OUTZIP"

	echo "=== [1/4] Building Enforcing - No KSU ==="
	CR_SELINUX=2
	CR_KSU="n"
	BUILD_ALL

	echo "=== [2/4] Building Enforcing - KernelSU ==="
	CR_SELINUX=2
	CR_KSU="y"
	BUILD_ALL

	echo "=== [3/4] Building Permissive - No KSU ==="
	CR_SELINUX=1
	CR_KSU="n"
	BUILD_ALL

	echo "=== [4/4] Building Permissive - KernelSU ==="
	CR_SELINUX=1
	CR_KSU="y"
	BUILD_ALL

	echo "----------------------------------------------"
	echo " GitHub Release Builds Completed Successfully! "
	echo " Check $CR_PRODUCT directory for your 4 new ZIP files."
	echo "----------------------------------------------"
	exit 0
}

# Pack All Images into ZIP
PACK_KERNEL_ZIP()
{
	echo "----------------------------------------------"
	echo " Packing ZIP "

	# Standalone Note9 KOR package: no G960F delta base is required.
	if [ "$CR_TARGET" = "6" ] && [[ "${CR_STANDALONE_ZIP:-n}" =~ ^[yY]$ ]]; then
		echo " Building standalone Q-Kernel ZIP for N960N "
		if [ ! -s "$CR_KERNEL" ] || [ ! -s "$CR_DTB" ]; then
			echo "ERROR: N960N kernel Image or DTB is missing."
			exit 1
		fi
		if ! command -v zip >/dev/null 2>&1 || ! command -v unzip >/dev/null 2>&1; then
			echo "ERROR: zip and unzip are required for kernel ZIP packaging."
			exit 1
		fi

		rm -rf "$CR_OUTZIP"
		mkdir -p "$CR_OUT"
		cp -r "$CR_ZIP" "$CR_OUTZIP"
		mkdir -p "$CR_PRODUCT" "$CR_OUTZIP/duhan"
		# Recovery executes update-binary directly; preserve its executable bit in the ZIP.
		chmod 755 "$CR_OUTZIP/META-INF/com/google/android/update-binary"
		cp "$CR_KERNEL" "$CR_OUTZIP/duhan/N960N-kernel-full"
		cp "$CR_DTB" "$CR_OUTZIP/duhan/N960N-dtb-full"
		sed -i "s/@QKERNEL_VERSION@/$CR_IMAGE_NAME/g" "$CR_OUTZIP/META-INF/com/google/android/update-binary"

		rm -f "$CR_PRODUCT/$CR_IMAGE_NAME.zip"
		(cd "$CR_OUTZIP" && zip -qr "$CR_PRODUCT/$CR_IMAGE_NAME.zip" .)
		if ! unzip -tq "$CR_PRODUCT/$CR_IMAGE_NAME.zip" >/dev/null; then
			echo "ERROR: generated N960N kernel ZIP is corrupt."
			exit 1
		fi
		if ! unzip -Z1 "$CR_PRODUCT/$CR_IMAGE_NAME.zip" | grep -Fxq "duhan/N960N-kernel-full"; then
			echo "ERROR: N960N kernel payload is missing from ZIP."
			exit 1
		fi
		if ! unzip -Z1 "$CR_PRODUCT/$CR_IMAGE_NAME.zip" | grep -Fxq "duhan/N960N-dtb-full"; then
			echo "ERROR: N960N DTB payload is missing from ZIP."
			exit 1
		fi

		sizdz=$(du -k "$CR_PRODUCT/$CR_IMAGE_NAME.zip" | cut -f1)
		echo "----------------------------------------------"
		echo "Q-Kernel N960N flashable ZIP created."
		echo "Compiled Package Size = $sizdz Kb"
		echo "$CR_PRODUCT/$CR_IMAGE_NAME.zip Ready"
		echo "----------------------------------------------"
		return 0
	fi

	CR_BASE_KERNEL=$CR_OUTZIP/duhan/G960F-kernel
	CR_BASE_DTB=$CR_OUTZIP/duhan/G960F-dtb

	if ! command -v bsdiff >/dev/null 2>&1; then
		echo "bsdiff is missing and is required for ZIP Packaging."
		if [ "${DS_NONINTERACTIVE:-0}" = "1" ]; then
			exit 1
		fi
		read -p "Do you want to install bsdiff? This requires sudo privileges. (y/n) > " INSTALL_BSDIFF
		if [ "$INSTALL_BSDIFF" = "y" ]; then
			sudo apt update && sudo apt install -y bsdiff
			if ! command -v bsdiff >/dev/null 2>&1; then
				echo "Failed to install bsdiff. Please install it manually."
				exit 1
			fi
		else
			echo "Please install bsdiff with sudo apt install bsdiff and try again."
			exit 1
		fi
	fi

	if [ "$CR_TARGET" = "1" ]; then
		echo " Kernel Zip Packager - Base Target ($CR_VARIANT) "
		rm -rf "$CR_OUTZIP"
		cp -r "$CR_ZIP" "$CR_OUTZIP"
		if [ ! -e "$CR_KERNEL" ] || [ ! -e "$CR_DTB" ]; then
			echo " Kernel or DTB not found! Abort "
			exit 1
		fi
		cp "$CR_KERNEL" "$CR_BASE_KERNEL"
		cp "$CR_DTB" "$CR_BASE_DTB"
	else
		echo " Generating Patch kernel for $CR_VARIANT "
		if [ ! -e "$CR_KERNEL" ] || [ ! -e "$CR_DTB" ]; then
			echo " Kernel or DTB not found! Abort "
			exit 1
		fi
		bsdiff "$CR_BASE_KERNEL" "$CR_KERNEL" "$CR_OUTZIP/duhan/$CR_VARIANT-kernel"
		if [ ! -e "$CR_OUTZIP/duhan/$CR_VARIANT-kernel" ]; then
			echo "ERROR: bsdiff $CR_BASE_KERNEL $CR_KERNEL $CR_OUTZIP/duhan/$CR_VARIANT-kernel Failed!"
			exit 1
		fi
		bsdiff "$CR_BASE_DTB" "$CR_DTB" "$CR_OUTZIP/duhan/$CR_VARIANT-dtb"
		if [ ! -e "$CR_OUTZIP/duhan/$CR_VARIANT-dtb" ]; then
			echo "ERROR: bsdiff $CR_BASE_DTB $CR_DTB $CR_OUTZIP/duhan/$CR_VARIANT-dtb Failed!"
			exit 1
		fi
	fi

	if [ "$CR_TARGET" = "7" ]; then
		if [ -e "$CR_DTBO" ]; then
			cp "$CR_DTBO" "$CR_OUTZIP/duhan/N770F-dtbo"
		fi
		mkdir -p "$CR_PRODUCT"
		rm -f "$CR_PRODUCT/$zver.zip"
		echo " Generating ZIP Package for $zver"
		sed -i "s/fkv/$zver/g" "$CR_OUTZIP/META-INF/com/google/android/update-binary"
		(cd "$CR_OUTZIP" && zip -r "$CR_PRODUCT/$zver.zip" .)
		sizdz=$(du -k "$CR_PRODUCT/$zver.zip" | cut -f1)
		echo "----------------------------------------------"
		echo "$CR_NAME kernel build finished."
		echo "Compiled Package Size = $sizdz Kb"
		echo "$zver.zip Ready"
		echo "----------------------------------------------"
	fi
}

# Main Menu / Entry
if [ "${DS_NONINTERACTIVE:-0}" != "1" ]; then
	clear
	echo "----------------------------------------------"
	echo "Exynos9810 Kernel Project by @duhansysl "
	echo "----------------------------------------------"	
	echo
	echo "$CR_NAME $CR_VERSION Build Script $CR_DATE"
	if [ "$1" = "-d" ]; then
		BUILD_DEBUG
	fi
	echo ""
	echo "1) starlte (Galaxy S9 EUR)"
	echo "2) star2lte (Galaxy S9+ EUR)"
	echo "3) crownlte (Galaxy Note9 EUR)"
	echo "4) starltekor (Galaxy S9 KOR)"
	echo "5) star2ltekor (Galaxy S9+ KOR)"
	echo "6) crownltekor (Galaxy Note9 KOR)"
	echo "7) r7 (Galaxy Note10 Lite)"
	echo ""
	echo "8) Build for ALL devices"
	echo "9) Build GitHub Release ZIPs (4 ZIPs)"
	echo "0) Abort"
	echo "----------------------------------------------"
	read -p "Please select your build target (0-9) > " CR_TARGET
	echo "----------------------------------------------"

	if [ "$CR_TARGET" = "0" ]; then
		echo "Build Aborted"
		exit 0
	fi

	echo " "
	echo "1) Google Clang 12 (LLVM +LTO)"
	echo "2) Google Clang 14 (LLVM +LTO)"
	echo "3) Google Clang 18 (LLVM +LTO PGO Bolt MLGO Polly)"
	echo "4) Google Clang 20 (LLVM +LTO PGO Bolt MLGO Polly)"
	echo "5) Google Clang 24 (LLVM +LTO PGO Bolt MLGO Polly)"
	echo "6) Neutron Clang 18 (^)"
	echo "7) Neutron Clang 19 (^)"
	echo "8) Neutron Clang 20 (BETA)"
	echo "9) Other (compiler/clang-custom)"
	echo " "
	read -p "Please select your compiler (1-9) > " CR_COMPILER
	echo " "

	if [ "$CR_TARGET" = "9" ]; then
		BUILD_GITHUB_RELEASE
		exit 0
	fi

	echo "1) SELinux Permissive "  "2) SELinux Enforcing"
	echo " "
	read -p "Please select your SElinux mode (1-2) > " CR_SELINUX
	echo " "
	read -p "Enable KernelSU? (y/N) > " CR_KSU
	echo " "
	read -p "Enable Engineering Mode? (y/N) > " CR_ENG
	echo " "
	read -p "Clean Builds? (y/N) > " CR_CLEAN
	echo " "
else
	CR_TARGET="${CR_TARGET:-$DEFAULT_TARGET}"
	CR_COMPILER="${CR_COMPILER:-$DEFAULT_COMPILER}"
	CR_SELINUX="${CR_SELINUX:-$DEFAULT_SELINUX}"
	CR_KSU="${CR_KSU:-$DEFAULT_KSU}"
	CR_ENG="${CR_ENG:-$DEFAULT_ENG}"
	CR_CLEAN="${CR_CLEAN:-$DEFAULT_CLEAN}"
	CR_MKZIP="${CR_MKZIP:-n}"
fi

# Validate options
if ! [[ "$CR_TARGET" =~ ^[0-9]$ ]]; then
	CR_TARGET=$DEFAULT_TARGET
	echo " No target selected, defaulting to crownlte"
fi
if ! [[ "$CR_COMPILER" =~ ^[1-9]$ ]]; then
	CR_COMPILER=$DEFAULT_COMPILER
fi
if ! [[ "$CR_SELINUX" =~ ^[1-2]$ ]]; then
	CR_SELINUX=$DEFAULT_SELINUX
fi
if ! [[ "$CR_KSU" =~ ^[yYnN]$ ]]; then
	CR_KSU=$DEFAULT_KSU
fi
if ! [[ "$CR_ENG" =~ ^[yYnN]$ ]]; then
	CR_ENG=$DEFAULT_ENG
fi
if ! [[ "$CR_CLEAN" =~ ^[yYnN]$ ]]; then
	CR_CLEAN=$DEFAULT_CLEAN
fi

# Call functions
if [ "$CR_TARGET" = "8" ]; then
	if [ "${DS_NONINTERACTIVE:-0}" != "1" ]; then
		echo " "
		read -p "Build Flashable ZIP ? (y/N) > " CR_MKZIP
		echo " "
	fi
	BUILD_ALL
elif [ "$CR_TARGET" = "9" ]; then
	BUILD_GITHUB_RELEASE
else
	BUILD
fi
