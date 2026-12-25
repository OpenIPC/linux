#!/bin/sh

echo "***************** gpi intc test ******************"
echo "=================== unmask test ==================="
for index in $(busybox seq 0 87);
do
echo "*** ${index} ***";
insmod intc.ko para_hwirq=${index} para_intc=sgs,gpi-intc para_case=0;
if [ $? -eq 0 ]; then
sleep 0.5;
rmmod intc;
fi
done

for index in $(busybox seq 96 97);
do
echo "*** ${index} ***";
insmod intc.ko para_hwirq=${index} para_intc=sgs,gpi-intc para_case=0;
if [ $? -eq 0 ]; then
sleep 0.5;
rmmod intc;
fi
done
exit

echo "=================== polarity test ==================="
for index in $(busybox seq 0 87);
do
echo "*** ${index} ***";
insmod intc.ko para_pin=${index} para_intc=sgs,gpi-intc para_case=2;
if [ $? -eq 0 ]; then
sleep 0.5;
rmmod intc;
fi
done
