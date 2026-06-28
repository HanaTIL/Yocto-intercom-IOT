CC ?= gcc

# Fallbacks in case Yocto doesn't override them 
CFLAGS  += -Wall -I$(CURDIR)/includes $(shell pkg-config --cflags gstreamer-1.0 glib-2.0 libgpiod)
LDLIBS  += $(shell pkg-config --libs gstreamer-1.0 glib-2.0 libgpiod)

ADMIN_BIN = stream_admin
DAEMON_BIN = stream_daemon

SRCS     = src/gpio.c src/source.c
OBJS     = $(SRCS:.c=.o)
MAIN_OBJ = main.o
DAEMON_OBJ = stream_daemon.o

all: $(ADMIN_BIN) $(DAEMON_BIN)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

main.o: main.c
	$(CC) $(CFLAGS) -c $< -o $@

stream_daemon.o: stream_daemon.c
	$(CC) $(CFLAGS) -c $< -o $@

$(ADMIN_BIN): $(OBJS) $(MAIN_OBJ)
	$(CC) $(LDFLAGS) $(OBJS) $(MAIN_OBJ) -o $(ADMIN_BIN) $(LDLIBS)

$(DAEMON_BIN): $(OBJS) $(DAEMON_OBJ)
	$(CC) $(LDFLAGS) $(OBJS) $(DAEMON_OBJ) -o $(DAEMON_BIN) $(LDLIBS)

clean:
	rm -f src/*.o $(MAIN_OBJ) $(ADMIN_BIN) $(DAEMON_BIN) $(DAEMON_OBJ)

