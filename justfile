# Build automation for Mirror OS
#
# - makes my life a lot easier since i don't have to remember all the commands
# - west is a pain to work with
# - mostly set up for MacOS only right now

setup:
	#!/bin/bash
	command -v python3.12 >/dev/null 2>&1 || { echo "error: python3.12 required" >&2; exit 1; }

	python3.12 -m venv ../.venv
	source ../.venv/bin/activate
	pip install -r build_requirements.txt

	# make sure to install nrfutil from Brew!!
	brew install --cask nordic-nrf-command-line-tools nrfutil
	brew install mklittlefs

	# install pyocd rtt pack
	pyocd pack update
	pyocd pack install nrf52840_xxaa

	west update
	west zephyr-export
	west packages pip --install
	west sdk install

	go install github.com/apache/mynewt-mcumgr-cli/mcumgr@latest

clean:
	rm -rf build || true

update:
	#!/bin/bash
	source ../.venv/bin/activate
	west update
	git pull
	git submodule update --init --recursive --remote

build:
	#!/bin/bash
	source ../.venv/bin/activate
	west build --sysbuild -p always -b mirror_watch app

build-debug:
	#!/bin/bash
	source ../.venv/bin/activate
	west build --sysbuild -p always -b mirror_watch app -- -DEXTRA_CONF_FILE=debug.conf

console:
	#!/bin/bash
	source ../.venv/bin/activate
	pyocd rtt

menuconfig:
	#!/bin/bash
	source ../.venv/bin/activate
	west build -t menuconfig

flash:
	#!/bin/bash
	source ../.venv/bin/activate
	west flash

flash-recover:
	#!/bin/bash
	source ../.venv/bin/activate
	west flash --recover

flash-cmsis:
	#!/bin/bash
	source ../.venv/bin/activate
	west flash --runner pyocd

flash-usb: build
	#!/bin/bash
	set -e
	source ../.venv/bin/activate

	echo "searching for mirror OS in recovery mode..."

	# Grab the first available usbmodem device
	PORT=$(ls /dev/tty.usbmodem* 2>/dev/null | head -n 1)

	if [ -z "$PORT" ]; then
		echo "Error: Could not find watch USB port."
		echo "Did you hold button 4 during reset?"
		exit 1
	fi

	echo "Found watch on port: $PORT"
	echo "Starting firmware upload..."

	mcumgr --conntype serial --connstring "dev=$PORT,baud=115200" image upload build/app/zephyr/zephyr.signed.bin
	mcumgr --conntype serial --connstring "dev=$PORT,baud=115200" reset

# Internal r/o storage flashing for OS assets
#
# Derived from mirror_watch.dts:
#   storage_partition: offset 0x7C000, size 0x4000 (16KB) -> fs image size
#   int_storage fstab node: read-size/prog-size = 16 -> mklittlefs page size

fs_dir := "storage"
fs_build_dir := "build/storage"
fs_partition_addr := "0x00078000"
fs_partition_size := "32768"
fs_block_size := "4096"
fs_page_size := "16"

buildfs:
	#!/bin/bash
	set -euo pipefail
	source ../.venv/bin/activate

	mkdir -p {{fs_build_dir}}
	mklittlefs -c {{fs_dir}} -b {{fs_block_size}} -p {{fs_page_size}} -s {{fs_partition_size}} {{fs_build_dir}}/lfs.bin
	echo "built $(pwd)/{{fs_build_dir}}/lfs.bin ({{fs_partition_size}} bytes)"

flashfs: buildfs
	#!/bin/bash
	set -euo pipefail
	source ../.venv/bin/activate

	python3 -c "import intelhex" 2>/dev/null || pip install --quiet intelhex
	python3 -c "from intelhex import IntelHex; ih = IntelHex(); ih.loadbin('{{fs_build_dir}}/lfs.bin', offset={{fs_partition_addr}}); ih.write_hex_file('{{fs_build_dir}}/lfs.hex')"

	nrfjprog --family nrf52 --program {{fs_build_dir}}/lfs.hex --sectorerase --verify --reset

pushfs FILE PATH:
	#!/bin/bash
	set -e
	source ../.venv/bin/activate

	echo "searching for mirror OS..."

	# Grab the first available usbmodem device
	PORT=$(ls /dev/tty.usbmodem* 2>/dev/null | head -n 1)

	if [ -z "$PORT" ]; then
		echo "Error: Could not find watch USB port."
		echo "Did you hold button 4 during reset?"
		exit 1
	fi

	echo "Found watch on port: $PORT"
	echo "Starting file upload..."

	mcumgr --conntype serial --connstring "dev=$PORT,baud=115200,mtu=256" fs upload {{FILE}} /ext_storage/{{PATH}}
