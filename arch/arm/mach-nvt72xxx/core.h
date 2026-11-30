extern struct smp_operations	nvt_ca9_smp_ops;
extern struct smp_operations	nvt_ca53_smp_ops;

extern void nvt_ca9_cpu_die(unsigned int cpu);
extern void nvt_machine_restart(enum reboot_mode mode, const char *cmd);
extern void nvt_machine_power_off(void);
