#!/bin/bash
PROJECT_NAME="n33006"
WORK_DIR=$(pwd)
KERNEL_DIR=${WORK_DIR}/../../../../../
PROJECT_DTBS_DIR=$WORK_DIR

ES_CHIP=72671
MP_CHIP=72671B
ES_DIR="nvtca53-${ES_CHIP}-aarch32"
MP_DIR="nvtca53-${MP_CHIP}-aarch32"

ES_MB230_GPIO="${ES_CHIP}A_TK_gpio_MB230.dtsi"
ES_TKB_GPIO="${ES_CHIP}A_TK_gpio_TKB.dtsi"

MP_MB230_GPIO="${MP_CHIP}_TK_gpio_MB230.dtsi"
MP_TKB_GPIO="${MP_CHIP}_TK_gpio_TKB.dtsi"


export ARCH=arm
export PATH=/opt/arm/gcc-linaro-6.1.1-2016.08-x86_64_arm-linux-gnueabihf/bin:$PATH

#echo ${WORK_DIR}
#echo ${KERNEL_DIR}
#echo ${PROJECT_DTBS_DIR}
#echo "${ES_TKB_GPIO}_"

rm nvtca53-*.dtb
rm nvtca53-*.img
rm .nvtca53*
rm 671_fdt*

cd ${ES_DIR}
rm "${ES_TKB_GPIO}_"
rm "${ES_MB230_GPIO}_"
cat ${ES_MB230_GPIO} | tr -d '\015' > "${ES_MB230_GPIO}_"
cat ${ES_TKB_GPIO} | tr -d '\015' > "${ES_TKB_GPIO}_"
mv "${ES_MB230_GPIO}_" ${ES_MB230_GPIO}
mv "${ES_TKB_GPIO}_" ${ES_TKB_GPIO}
cd ..

cd ${MP_DIR}
rm "${MP_TKB_GPIO}_"
rm "${MP_MB230_GPIO}_"
cat ${MP_MB230_GPIO} | tr -d '\015' > "${MP_MB230_GPIO}_"
cat ${MP_TKB_GPIO} | tr -d '\015' > "${MP_TKB_GPIO}_"
mv "${MP_MB230_GPIO}_" ${MP_MB230_GPIO}
mv "${MP_TKB_GPIO}_" ${MP_TKB_GPIO}
cd ..



cd ${KERNEL_DIR}
make n33006b_a32_nand_sb_defconfig -j8
make dtbs -j8

cd ${PROJECT_DTBS_DIR}

../nvt_fdt_pack ${PROJECT_NAME}/nvtca53-72671-aarch32-TKB.dtb.img ${PROJECT_NAME}/nvtca53-72671B-aarch32-TKB.dtb.img ${PROJECT_NAME}/nvtca53-72671-aarch32-TKB-Ms12V2.dtb.img ${PROJECT_NAME}/nvtca53-72671B-aarch32-TKB-Ms12V2.dtb.img
mv ../671_fdt_pack.img ../${PROJECT_NAME}/671_fdt_pack.TK_2L_V10.img

../nvt_fdt_pack ${PROJECT_NAME}/nvtca53-72671-aarch32-MB230.dtb.img ${PROJECT_NAME}/nvtca53-72671B-aarch32-MB230.dtb.img ${PROJECT_NAME}/nvtca53-72671-aarch32-MB230-Ms12V2.dtb.img ${PROJECT_NAME}/nvtca53-72671B-aarch32-MB230-Ms12V2.dtb.img
mv ../671_fdt_pack.img ../${PROJECT_NAME}/671_fdt_pack.N33006.img

