CC  := gcc
OUT := fifi-calc

all: $(OUT)

$(OUT): calc.c ../../shared/ipc.h ../../shared/app_ipc.h ../../shared/app_ui.h ../../shared/ai_calculation.h
	$(CC) -O2 -static -Wall -Wextra -Wno-unused-parameter -o $@ $< -lm -s
	@echo "[calc] built: $@"

clean:
	rm -f $(OUT)
