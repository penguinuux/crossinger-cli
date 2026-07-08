CC = gcc
CFLAGS = -Wall -Wextra -O2
LIBS_LINUX = -lX11 -lXext -lXfixes -lXinerama

TARGET_LINUX = crossinger
TARGET_WINDOWS = crossinger.exe
SRC = main.c

# Compilador cruzado para Windows (MinGW)
CC_WIN = x86_64-w64-mingw32-gcc
LIBS_WINDOWS = -lgdi32 -luser32

all: $(TARGET_LINUX)

$(TARGET_LINUX): $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET_LINUX) $(LIBS_LINUX)

windows: $(SRC)
	$(CC_WIN) $(CFLAGS) $(SRC) -o $(TARGET_WINDOWS) $(LIBS_WINDOWS)

clean:
	rm -f $(TARGET_LINUX) $(TARGET_WINDOWS)

.PHONY: all windows clean
