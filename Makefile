CC     ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c99
TARGET  = shopping_cart

all: $(TARGET)

$(TARGET): shopping_cart.c
	$(CC) $(CFLAGS) $< -o $@ -lm

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) $(TARGET).exe

.PHONY: all run clean
