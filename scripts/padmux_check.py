#!/usr/bin/python

from __future__ import print_function
from sys import argv
import sys
import os
import argparse
import json
from shutil import copyfile

# delete line on file
def delete_line(file_path, line_index):
    with open(file_path, 'r') as file:
        lines = file.readlines()

    if 0 <= line_index < len(lines):
        del lines[line_index]
    else:
        print("Line index {line_index} is out of range.")
        return

    with open(file_path, 'w') as file:
        file.writelines(lines)

def padmux_check(txt_name, pinmux_name):

    txt_file = open(txt_name, 'r')
    txt_read = txt_file.read()
    txt_file.close()
    txt_info = [line.split() for line in txt_read.strip().splitlines()]

    # get padmux from sys file
    char_digit = [hex_col[0] for hex_col in txt_info]
    char_mode = [hex_col[1] for hex_col in txt_info]
    char_puse = [hex_col[2] for hex_col in txt_info]

    txt_digit = []
    txt_mode = []
    txt_puse = []

    for digit in char_digit:
        txt_digit.append(int(digit, 16))
    for mode in char_mode:
        txt_mode.append(int(mode, 16))
    for puse in char_puse:
        txt_puse.append(int(puse, 16))

    pinmux_file = open(pinmux_name, 'r')
    pinmux_read = pinmux_file.readlines()
    pinmux_file.close()

    pinmux_pad = []
    pinmux_mode = []
    line_num = 0

    # get data from padmux.i
    while line_num < len(pinmux_read):
        while pinmux_read[line_num].find('const hal_gpio_st_padmux_info') != -1:
            line_num = line_num + 1
            while '{' in pinmux_read[line_num]:
                if '},' in pinmux_read[line_num]:
                    mux_info = pinmux_read[line_num]
                else:
                    mux_info = pinmux_read[line_num].replace('\n', '')
                    line_num = line_num + 1
                    if '}' in pinmux_read[line_num]:
                        mux_info = mux_info + pinmux_read[line_num].lstrip()
                mux_info = mux_info.replace('{', '').replace('},', '')
                mux_info = mux_info.split(',')
                pinmux_pad.append(int(mux_info[0].strip(), 10))
                pinmux_mode.append(int(mux_info[5].strip(), 16))
                line_num += 1
                while pinmux_read[line_num].isspace():
                    line_num+=1
        line_num = line_num + 1

    # Verify that sys_digit is not duplicated
    for check_num in range(len(txt_digit)):
        compared_num = check_num + 1
        while compared_num < len(txt_digit):
            if txt_digit[check_num] != txt_digit[compared_num]:
                compared_num = compared_num + 1
            else:
                print(
                    '[\033[0;31;40mpadmux setting error\033[0m] Please confirm whether the PAD with the PAD INDEX: '
                    '\033[0;31;40m{}\033[0m is reused !'.format(txt_digit[check_num]))
                exit(-1)

    # Verify that sys_puse is not duplicated
    for check_num in range(len(txt_puse)):
        compared_num = check_num + 1
        while compared_num < (len(txt_puse)):
            if txt_puse[check_num] != txt_puse[compared_num]:
                compared_num = compared_num + 1
            else:
                print(
                    '[\033[0;31;40mpadmux setting error\033[0m] Please confirm whether the PUSE with the PAD INDEX: '
                    '\033[0;31;40m{}\033[0m is reused !'.format(txt_digit[check_num]))
                exit(-1)

    # Verify if dts/sys_mode is in pinmux_pad
    for check_num in range(len(txt_digit)):
        flag = 0
        if txt_digit[check_num] > max(pinmux_pad):
            delete_line(txt_name, check_num)
            check_num += 1
            continue
        for pin_compared_num in range(len(pinmux_pad)):
            if txt_digit[check_num] == pinmux_pad[pin_compared_num]:
                if txt_mode[check_num] == pinmux_mode[pin_compared_num]:
                    flag = 1
            if pin_compared_num == len(pinmux_pad) - 1 and flag != 1:
                print(
                    '[\033[0;31;40mpadmux setting error\033[0m] Please confirm whether the \033[0;31;40mPAD\033[0m and'
                    '\033[0;31;40m MODE\033[0m match. The unmatch occurred in PAD INDEX: \033[0;31;40m{}\033[0m'
                    .format(txt_digit[check_num]))
                exit(-1)

    # Verify if all modes of a certain function have been configured
    for check_num in range(len(txt_digit)):
        flag = 0
        if txt_mode[check_num] == 0:
            continue
        for pin_compared_num in range(len(pinmux_pad)):
            if txt_mode[check_num] == pinmux_mode[pin_compared_num]:
                if pinmux_pad[pin_compared_num] not in txt_digit:
                    print(
                        '[\033[0;31;40mpadmux setting error\033[0m] Please write all the Pads corresponding to one'
                        ' ModeVal! the gpio index is: \033[0;31;40m{}\033[0m'.format(txt_digit[check_num]))
                    exit(-1)
                else:
                    for sys_compared_Line in range(len(txt_digit)):
                        if txt_digit[sys_compared_Line] == pinmux_pad[pin_compared_num]:
                            if txt_mode[sys_compared_Line] != pinmux_mode[pin_compared_num]:
                                if txt_mode[sys_compared_Line] != 0:
                                    flag = 1
                        if flag == 1:
                            print(
                                '[\033[0;31;40mpadmux setting error\033[0m] Please write all the Pads corresponding '
                                'to one ModeVal! the gpio index is: \033[0;31;40m{}\033[0m'.format(txt_digit[check_num])
                                 )
                            exit(-1)
    # print('The configuration of GPIO & PADMUX is \033[0;32;40mcorrect\033[0m!')

def parse_args():
    parser = argparse.ArgumentParser(description='Sgs padmux setting check tool')
    parser.add_argument("-i", '--padmux', help="padmux.i file")
    parser.add_argument("-t", '--txt', help="sys.txt or dts.txt file")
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

    padmux_file = args.padmux
    txt_file = args.txt

    if os.path.exists(padmux_file) and os.path.exists(txt_file):
        padmux_check(txt_file, padmux_file)
        os.system("rm  {padmux}".format(padmux=padmux_file))

if __name__ == "__main__":
    main()
