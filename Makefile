# Host tests: the plain-C logic of both cores, the message framing, and the server.
#   make test        everything
#   make screens     print the OLED screens and eye frames as text art
CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-omit-frame-pointer
INC = -Icommon -Icomms -Icontrol -Itests
OUT = build/tests

COMMON = common/protocol.c common/link.c
COMMS = comms/app.c comms/cmd.c comms/sched.c comms/tz.c comms/view.c comms/eyes.c
CONTROL = control/ctl.c control/fsm.c control/lift.c

.PHONY: test test-c test-server screens

test: test-c test-server

test-c: $(OUT)/test_protocol $(OUT)/test_control $(OUT)/test_comms $(OUT)/test_e2e
	@set -e; for t in $^; do $$t; done

test-server:
	cd server && node --test test.js

screens: $(OUT)/test_comms
	$(OUT)/test_comms -v

$(OUT)/test_protocol: tests/test_protocol.c $(COMMON) tests/check.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(INC) tests/test_protocol.c $(COMMON) -o $@

$(OUT)/test_control: tests/test_control.c $(COMMON) $(CONTROL) tests/check.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(INC) tests/test_control.c $(COMMON) $(CONTROL) -lm -o $@

$(OUT)/test_comms: tests/test_comms.c $(COMMON) $(COMMS) tests/check.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(INC) tests/test_comms.c $(COMMON) $(COMMS) -o $@

$(OUT)/test_e2e: tests/test_e2e.c $(COMMON) $(COMMS) $(CONTROL) tests/check.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(INC) tests/test_e2e.c $(COMMON) $(COMMS) $(CONTROL) -lm -o $@
