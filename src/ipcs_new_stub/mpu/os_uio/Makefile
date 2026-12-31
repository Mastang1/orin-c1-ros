core := ../../ipcs_cores/mpu

libipc-shm.a: ipc-shm-stub.o
	$(AR) rcs $@ $^

ipc-shm-stub.o: ipc-shm-stub.c $(core)/ipc-shm.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wall -Wextra -std=c11 -I$(core) -c $< -o $@

.PHONY: clean
clean:
	$(RM) ipc-shm-stub.o libipc-shm.a
