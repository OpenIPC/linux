if [ -d ../rootfs-vdlinux ]
then
	make distclean
	make ARCH=arm ntca53_a32_fpga_defconfig;
	make ARCH=arm uImage -j8;
	make ARCH=arm dtbs -j8;
else
	echo "!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!"
	echo "!! ERROR: Can't find ../rootfs-vdlinux !!"
	echo "!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!"
fi
