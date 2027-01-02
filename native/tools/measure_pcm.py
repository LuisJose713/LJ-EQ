#!/usr/bin/env python3
"""Offline integer PCM WAV audit. No playback, resampling, or automatic alignment."""
import argparse
import json
import math
import wave
import struct
from array import array


def read_pcm(path):
    # Only classic PCM WAV here: wave does not expose extensible valid bits.
    with open(path, 'rb') as file:
        header = file.read(12)
        if len(header) != 12 or header[:4] != b'RIFF' or header[8:] != b'WAVE':
            raise ValueError('Expected RIFF/WAVE')
        while True:
            chunk = file.read(8)
            if len(chunk) != 8:
                raise ValueError('Missing fmt chunk')
            kind, size = struct.unpack('<4sI', chunk)
            if kind == b'fmt ':
                if size < 16 or file.read(2) != b'\x01\x00':
                    raise ValueError('Expected classic integer PCM WAV (format tag 1)')
                break
            file.seek(size + size % 2, 1)
    with wave.open(str(path), 'rb') as wav:
        fmt = (wav.getframerate(), wav.getnchannels(), wav.getsampwidth())
        rate, channels, width = fmt
        if channels not in (1, 2) or width not in (2, 3, 4) or not 44100 <= rate <= 192000:
            raise ValueError('Expected mono/stereo integer PCM, 16/24/32 bits, 44.1-192 kHz')
        n = wav.getnframes()
        if not 0 < n <= rate * 10:
            raise ValueError('Use a nonempty test excerpt of at most 10 seconds')
        raw = wav.readframes(n)
        if len(raw) != n * channels * width:
            raise ValueError('Truncated PCM data')
    return fmt, raw


def channel_samples(fmt, raw, channel):
    _, channels, width = fmt
    scale = 1 << (8 * width - 1)
    return array('d', (int.from_bytes(raw[i:i+width], 'little', signed=True) / scale
                       for i in range(channel * width, len(raw), channels * width)))


def db_ratio(num, den):
    return 10 * math.log10(num / den) if num > 0 and den > 0 else None


def null_test(reference, output):
    fmt, a = reference
    fmt_b, b = output
    if fmt != fmt_b or len(a) != len(b):
        raise ValueError('Formats and frame counts must match; align externally')
    results = []
    for ch in range(fmt[1]):
        x, y = channel_samples(fmt, a, ch), channel_samples(fmt, b, ch)
        residual = math.fsum((u-v)**2 for u, v in zip(x, y))
        power = math.fsum(u*u for u in x)
        results.append({'channel': ch+1, 'different_samples': sum(u != v for u, v in zip(x, y)),
                        'peak_error_fs': max(abs(u-v) for u, v in zip(x, y)),
                        'residual_dbfs_rms': db_ratio(residual, len(x)),
                        'signal_to_residual_db': db_ratio(power, residual)})
    return {'format': fmt, 'byte_identical': a == b, 'channels': results}


def tone_test(recording, frequency):
    fmt, raw = recording
    rate, channels, _ = fmt
    n = len(raw) // (channels * fmt[2])
    cycles = frequency * n / rate
    if not 0 < frequency < rate/2 or n < 128 or round(cycles) < 1 or abs(cycles-round(cycles)) > 1e-8:
        raise ValueError('Use a coherent tone: integer cycles in the excerpt, below Nyquist, >=128 frames')
    # Orthogonal fit of sine/cosine and DC for an exactly coherent excerpt.
    step = 2 * math.pi * round(cycles) / n
    sin = array('d', (math.sin(step*i) for i in range(n)))
    cos = array('d', (math.cos(step*i) for i in range(n)))
    results = []
    for ch in range(channels):
        x = channel_samples(fmt, raw, ch)
        dc = math.fsum(x)/n
        a = 2*math.fsum(u*v for u, v in zip(x, sin))/n
        b = 2*math.fsum(u*v for u, v in zip(x, cos))/n
        fundamental = (a*a+b*b)/2
        residual = math.fsum((u-dc-a*s-b*c)**2 for u, s, c in zip(x, sin, cos))/n
        if fundamental < 1e-20:
            raise ValueError('No measurable fundamental in channel '+str(ch+1))
        results.append({'channel': ch+1, 'fundamental_dbfs_rms': db_ratio(fundamental, 1),
                        'thd_plus_n_db': db_ratio(residual, fundamental),
                        'thd_plus_n_percent': 100*math.sqrt(residual/fundamental),
                        'dc_fs': dc})
    return {'format': fmt, 'frequency_hz': frequency, 'channels': results,
            'note': 'Full-band digital residual; DC excluded. Not analog DAC certification or separate SNR.'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='mode', required=True)
    null = sub.add_parser('null')
    null.add_argument('reference'); null.add_argument('output')
    tone = sub.add_parser('tone')
    tone.add_argument('recording'); tone.add_argument('--frequency', type=float, required=True)
    args = parser.parse_args()
    try:
        result = (null_test(read_pcm(args.reference), read_pcm(args.output)) if args.mode == 'null'
                  else tone_test(read_pcm(args.recording), args.frequency))
    except (ValueError, OSError, wave.Error, EOFError) as exc:
        parser.exit(2, str(exc)+'\n')
    print(json.dumps(result, indent=2, allow_nan=False))


if __name__ == '__main__':
    main()
