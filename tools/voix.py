#!/usr/bin/env python3
"""Fabrique voix.bin, la voix du guidage. Phrases dites par Piper (pip install piper-tts), voix fr_FR-siwis-medium.

  python -m piper.download_voices fr_FR-siwis-medium
  python tools/voix.py                 # synthese puis conversion
  python tools/voix.py mes_phrases/    # ou tes propres enregistrements : 00.wav a 24.wav

Format : 'VOX1', nombre, debuts, puis chaque phrase en IMA ADPCM 4 bits mono 22 050 Hz."""
import array, math, os, struct, subprocess, sys, tempfile, wave
PHRASES = ["Dans cinq cents mètres,", "Dans deux cents mètres,", "tournez à gauche.", "tournez à droite.", "prenez légèrement à gauche.", "prenez légèrement à droite.",
           "tournez franchement à gauche.", "tournez franchement à droite.", "faites demi-tour dès que possible.", "au rond-point, prenez la première sortie.", "au rond-point, prenez la deuxième sortie.",
           "au rond-point, prenez la troisième sortie.", "au rond-point, prenez la quatrième sortie.", "au rond-point, prenez la cinquième sortie.", "au rond-point, prenez la sixième sortie.",
           "vous serez arrivé.", "Vous êtes arrivé à destination.", "Étape atteinte. En route pour la suite.", "Recalcul de l'itinéraire.", "Itinéraire calculé. Bonne route !", "Pensez à faire le plein.",
           "Deux heures de route. Pensez à faire une pause.", "Zone de danger. Adaptez votre vitesse.", "puis tournez à gauche.", "puis tournez à droite."]
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
        1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
def sat(v): return max(-32768, min(32767, v))
def load(p):
    w = wave.open(p); assert w.getsampwidth() == 2, p + ' : il faut du 16 bits'
    a = array.array('h', w.readframes(w.getnframes())); a = [sum(a[i:i + w.getnchannels()]) / w.getnchannels() for i in range(0, len(a), w.getnchannels())]; r = w.getframerate()
    if r != 22050: n = int(len(a) * 22050 / r); a = [a[min(len(a) - 1, int(i * r / 22050))] for i in range(n)]
    pk = max(map(abs, a)); on = [i for i, v in enumerate(a) if abs(v) > pk * .02]; a = a[max(0, on[0] - 400):on[-1] + 900]        # silences retires
    rms = math.sqrt(sum(v * v for v in a) / len(a)); k = min(6500 / rms, 60000 / pk)                                          # voix forte : pics arrondis
    a = [32000 * math.tanh(v * k / 24000) for v in a]; n = len(a)
    return [int(v * min(1, i / 60, (n - i) / 300)) for i, v in enumerate(a)]
def adpcm(a):
    pr = ix = 0; o = bytearray(); a = a + [0] * (len(a) & 1)
    for i, v in enumerate(a):
        s = STEP[ix]; d = v - pr; n = 8 if d < 0 else 0; d = abs(d); q = s >> 3
        for b, t in ((4, s), (2, s >> 1), (1, s >> 2)):
            if d >= t: n |= b; d -= t; q += t
        pr = sat(pr - q if n & 8 else pr + q); ix = max(0, min(88, ix + (-1, -1, -1, -1, 2, 4, 6, 8)[n & 7]))
        if i & 1: o[-1] |= n << 4
        else: o.append(n)
    return bytes(o)
if __name__ == '__main__':
    d = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp()
    if len(sys.argv) < 2:
        for i, p in enumerate(PHRASES): subprocess.run([sys.executable, '-m', 'piper', '-m', 'fr_FR-siwis-medium', '--length-scale', '0.95', '-f', f'{d}/{i:02d}.wav', '--', p], check=True)
    c = [adpcm(load(f'{d}/{i:02d}.wav')) for i in range(len(PHRASES))]; at = 12 + 4 * len(c); of = [at]
    for b in c: at += len(b); of.append(at)
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'voix.bin')
    open(out, 'wb').write(b'VOX1' + struct.pack('<%dI' % (1 + len(of)), len(c), *of) + b''.join(c)); print(out, at, 'octets,', ' '.join('%.1fs' % (len(b) * 2 / 22050) for b in c))
