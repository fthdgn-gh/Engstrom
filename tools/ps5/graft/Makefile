# The Engstrom PS5 loader helper (tools/ps5/graft/main.c), built with
# ps5-payload-dev/sdk. Needs PS5_PAYLOAD_SDK set to the SDK; tools/ps5/graft.sh
# sets it up. Push it to the console with `make test PS5_HOST=<console ip>`.
#
# SPDX-License-Identifier: GPL-3.0-or-later

PS5_HOST ?= ps5
PS5_PORT ?= 9021

ifdef PS5_PAYLOAD_SDK
    include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
else
    $(error PS5_PAYLOAD_SDK is undefined)
endif

ELF := engstrom-graft.elf

# The title to graft for; override to match cmake/ps5/sce_sys/param.json.
TITLE_ID ?= PPSA98371
CFLAGS := -Wall -Werror -g -DENGSTROM_TITLE_ID=\"$(TITLE_ID)\"

$(ELF): main.c
	$(CC) $(CFLAGS) -o $@ $^

test: $(ELF)
	$(PS5_DEPLOY) -h $(PS5_HOST) -p $(PS5_PORT) $^

clean:
	rm -f $(ELF)

.PHONY: test clean
