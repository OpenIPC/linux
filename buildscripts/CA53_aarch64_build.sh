if [ -d ../rootfs-vdlinux ]
then
	make distclean
	make ARCH=arm64 ntca53_a64_fpga_defconfig;
	make ARCH=arm64 uImage -j8;
	make ARCH=arm64 dtbs -j8;
else
	echo "!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!"
	echo "!! ERROR: Can't find ../rootfs-vdlinux !!"
	echo "!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!"
fi
