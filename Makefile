CC ?= cc

CFLAGS = -std=c17 -Wall -Wextra -Wpedantic -O2 -pthread -Iinclude

COMMON_SRC = \
	src/platform.c \
	src/telemetry.c

SERVER_SRC = \
	src/main.c \
	src/server.c \
	src/dashboard.c \
	$(COMMON_SRC)

CLIENT_SRC = \
	src/client.c \
	$(COMMON_SRC)

UNAME_S := $(shell uname -s 2>/dev/null)

ifeq ($(OS),Windows_NT)
    LDLIBS = -lws2_32
else
    LDLIBS =
endif

TARGET = nebula
CLIENT = nebula_client

all: $(TARGET)

$(TARGET):
	$(CC) $(CFLAGS) $(SERVER_SRC) -o $@ $(LDLIBS)

client:
	$(CC) $(CFLAGS) $(CLIENT_SRC) -o $(CLIENT) $(LDLIBS)

test: $(TARGET)
	./$(TARGET) --self-test

clean:
	rm -f $(TARGET) $(CLIENT)

.PHONY: all client test clean
