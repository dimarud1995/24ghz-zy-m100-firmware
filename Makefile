# Entry points. Details: README "Build and flash".
PROBE := tools/probe/probe.sh

.PHONY: all test fw clean probe-setup probe-list probe-info backup flash restore reset
all: test fw

test:            ## host unit tests (ASan + UBSan)
	$(MAKE) -C tests
fw:              ## cross-compile firmware → firmware/build/zy-m100-fw.{elf,hex,bin}
	$(MAKE) -C firmware
clean:
	$(MAKE) -C tests clean
	$(MAKE) -C firmware clean

probe-setup:     ## .venv with pyocd + GD32E23x pack
	$(PROBE) setup
probe-list:
	$(PROBE) list
probe-info:      ## read-only: IDCODE, option bytes, read-protection verdict
	$(PROBE) info
backup:          ## read-only: stock flash + option bytes → backup/
	$(PROBE) backup
flash: fw        ## program new firmware (refuses without verified backup)
	$(PROBE) flash firmware/build/zy-m100-fw.hex
restore:         ## program newest stock backup back
	$(PROBE) restore
reset:
	$(PROBE) reset
