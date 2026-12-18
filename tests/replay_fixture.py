"""Write synthetic message states to stdin of the replay test. No save needed."""
import struct
import sys
state = bytearray(5280 * 8)
for count in (12, 13, 16, 16, 21):
    for i in range(count):
        struct.pack_into("<II", state, i * 8, 100 + i, 1 + (i < count - 2))
    sys.stdout.buffer.write(state)
