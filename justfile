# Build automation for Mirror OS
#
# - makes my life a lot easier since i don't have to remember all the commands
# - west is a pain to work with
# - mostly set up for MacOS only right now

setup:
	#!/bin/bash
	python3 -m venv ../.venv
	source ../.venv/bin/activate
	pip install -r build_requirements.txt

	# make sure to install nrfutil from Brew!!
	brew install --cask nordic-nrf-command-line-tools nrfutil
	brew install mklittlefs

	west update
	west zephyr-export
	west packages pip --install
	west sdk install

update:
	#!/bin/bash
	source ../.venv/bin/activate
	west update
	git pull
	git submodule update --init --recursive --remote

build:
	#!/bin/bash
	source ../.venv/bin/activate
	west build -p always -b mirror_watch app

debug:
	#!/bin/bash
	source ../.venv/bin/activate
	west build -p always -b mirror_watch app -- -DEXTRA_CONF_FILE=debug.conf

flash:
	#!/bin/bash
	source ../.venv/bin/activate
	west flash
	just flashfs

flash-usb:
	#!/bin/bash
	source ../.venv/bin/activate
	west flash --runner nrfutil
	just flashfs

# Internal r/o storage flashing for OS assets
#
# Derived from mirror_watch.dts:
#   storage_partition: offset 0x7C000, size 0x4000 (16KB) -> fs image size
#   int_storage fstab node: read-size/prog-size = 16 -> mklittlefs page size

fs_dir := "storage"
fs_build_dir := "build/storage"
fs_partition_addr := "0x0007C000"
fs_partition_size := "16384"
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
