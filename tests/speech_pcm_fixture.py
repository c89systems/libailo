"""Convert the pinned mono 16 kHz WAV to native float PCM for the C tests."""

import array
import struct
import sys
import wave


with wave.open(sys.argv[1], "rb") as source, open(sys.argv[2], "wb") as output:
    if (source.getnchannels(), source.getframerate(), source.getsampwidth()) != (1, 16000, 2):
        raise ValueError("expected 16-bit mono PCM at 16 kHz")
    while block := source.readframes(4096):
        samples = array.array("f", (sample / 32768 for (sample,) in struct.iter_unpack("<h", block)))
        samples.tofile(output)
