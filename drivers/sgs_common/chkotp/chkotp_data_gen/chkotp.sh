#!/bin/bash

conda activate py3.7.3
python chkotp.py i6g_otp_mapping_list_20250616.xlsx
mkdir ../include
cp chkotp_data.c ..
cp chkotp.h ../include/
conda deactivate

