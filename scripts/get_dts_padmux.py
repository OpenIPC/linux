#!/usr/bin/python
from __future__ import print_function
import sys
import binascii
import argparse
import os

def padmux_info_from_dts(dts_name):
    if os.path.exists(dts_name):
        dtsi_file = open(dts_name, 'r')
    else:
        print("Dtb {} not exists".format(dts_name))
        exit(0)

    padmux = 0
    dtsi_read = dtsi_file.readline()
    while dtsi_read:
        if dtsi_read.find('sgs,padmux') != -1:
            dtsi_read = dtsi_file.readline()
            while dtsi_read.find('};') == -1:
                if dtsi_read.find('schematic') != -1:
                    padmux = dtsi_read
                    break
                else:
                    dtsi_read = dtsi_file.readline()
        else:
            dtsi_read = dtsi_file.readline()

    if not padmux:
        return 1
    padmux = padmux[padmux.find('<') + 1:padmux.find('>')]
    padmux = padmux.split(' ')
    pad_digit = [0 for i in range(int(len(padmux)/3))]
    pad_mode = [0 for i in range(int(len(padmux)/3))]
    mdrv_puse = [0 for i in range(int(len(padmux)/3))]

    # write data to file
    with open('padmux_from_dts.txt', 'w') as file:
        for num in range(len(pad_digit)):
            pad_digit[num] = int(padmux[num * 3], 16)
            pad_mode[num] = int(padmux[1 + num * 3], 16)
            mdrv_puse[num] = int(padmux[2 + num * 3], 16)
            file.write(padmux[num * 3] + ' ' + padmux[1 + num * 3] + ' ' + padmux[2 + num * 3] + '\n')
    file.close()

def parse_args():
    parser = argparse.ArgumentParser(description='Sgs get padmux info tool')
    parser.add_argument("-m", '--mode', help="type of dtb", required=True)
    parser.add_argument("-c", '--config', help="specify config file")
    parser.add_argument("-o", '--out', help="dtbo output path")
    parser.add_argument("-p", '--compile', help="CROSS_COMPILE")
    parser.add_argument("-n", '--chip_name', help="chip_name", required=True)
    parser.add_argument("-d", '--dtb', help="dtb file")
    args = parser.parse_args()
    return args
def main():
    global SRC_TREE
    global OBJ_TREE
    args = parse_args()
    if os.getenv('objtree'):
        OBJ_TREE = os.path.abspath(os.getenv('objtree'))
    else:
        OBJ_TREE = os.path.abspath(".")
    if os.getenv('srctree'):
        SRC_TREE = os.path.abspath(os.getenv('srctree'))
    else:
        SRC_TREE = os.path.abspath(".")

    dtx_diff_path = os.path.join(SRC_TREE, "scripts/dtc/dtx_diff")
    tmp_decomp_dts_path = os.path.join(SRC_TREE, "tmp_decomp_dts")
    if args.mode == 'dtbo':
        with open(args.config) as config_file_handle:
            configs = json.load(config_file_handle)
        if ("entries" not in configs) or (not len(configs["entries"])):
            print("Not entries at config file: {}\nexit...".format(args.config))
            exit(1)
        for entry_name in configs["entries"]:
            if "dts" not in configs["entries"][entry_name]:
                print("Not 'dts' at entry: {}\nexit...".format(configs["entries"][entry_name]))
                exit(1)
            dts_path_prop = configs["entries"][entry_name]["dts"]
            dts_dir = os.path.dirname(dts_path_prop)
            dts_name, suffix = os.path.splitext(os.path.basename(dts_path_prop))
            dtbo_path = os.path.join(OBJ_TREE, dts_dir, "{}.dtbo".format(dts_name))
            os.system("{dtx_diff} {dtbo} > {dts}".format(
                      dtx_diff=dtx_diff_path,
                      dtbo=dtbo_path,
                      dts=tmp_decomp_dts_path))
            print("[\033[0;34;40m{dts}.dtbo\033[0m]:".format(dts=dts_name), end="")
            ret = padmux_info_from_dts(tmp_decomp_dts_path)
            if ret == 1:
                print("The configuration of GPIO&PADMUX is not included in this file")
            os.remove("{dts}".format(dts=tmp_decomp_dts_path))
    elif args.mode == 'dtb':
        dtb_name = args.dtb
        dtbo_path = os.path.join(SRC_TREE, "{}".format(dtb_name))
        os.system("{dtx_diff} {dtb} > {dts}".format(dtx_diff=dtx_diff_path, dtb=dtbo_path, dts=tmp_decomp_dts_path))
        ret = padmux_info_from_dts(tmp_decomp_dts_path)
        if ret == 1:
            exit(0)
        os.remove("{dts}".format(dts=tmp_decomp_dts_path))
    else:
        print('\033[0;31;40mPlease input a valid mode\033[0m')
        exit(-1)

if __name__ == "__main__":
    main()
