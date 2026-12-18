"""Export the selected Keras character path as portable quantized C weights."""
import argparse
import hashlib
import json
from pathlib import Path
import numpy as np
import tensorflow as tf
NAMES = ['local_features', 'timing_lstm_1', 'timing_lstm_2', 'ordinal', 'slot_projection', 'slot_embedding', 'elements', 'character_features', 'character']

def export(source, destination):
    model = tf.keras.models.load_model(source, compile=False)
    lines = ['/* Generated from the selected model. Do not edit. */', '#include <stdint.h>', 'struct matrix { const int8_t *w; float scale; unsigned rows, cols; };']
    for name in NAMES:
        layer = model.get_layer(name)
        values = layer.get_weights()
        for i, value in enumerate(values[:-1]):
            kind = 'kernel' if i == 0 else 'recurrent'
            value = value.reshape((-1, value.shape[-1]))
            scale = max(float(np.max(np.abs(value))) / 127, 1e-12)
            quant = np.clip(np.rint(value / scale), -127, 127).astype('int8')
            symbol = name + '_' + kind
            lines.append('static const int8_t W_' + symbol + '[] = {')
            flat = quant.ravel()
            lines += [','.join((str(int(v)) for v in flat[j:j + 64])) + ',' for j in range(0, len(flat), 64)]
            lines.append('};')
            lines.append('static const struct matrix ' + symbol + ' = { W_' + symbol + ', ' + format(scale, '.9e') + 'f, ' + str(value.shape[0]) + ', ' + str(value.shape[1]) + ' };')
        bias = values[-1].ravel()
        lines.append('static const float B_' + name + '[] = {' + ','.join((format(float(v), '.9e') + 'f' for v in bias)) + '};')
    destination.mkdir(parents=True, exist_ok=True)
    (destination / 'morse_weights.inc').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    (destination / 'model.json').write_text(json.dumps({'source_sha256': hashlib.sha256(Path(source).read_bytes()).hexdigest(), 'alphabet': 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789', 'input': [64, 1], 'envelope_rate_hz': 16, 'lstm_units': 120, 'format': 'symmetric int8 matrices, float32 biases/activations', 'scope': 'isolated A-Z/0-9 envelopes; segmentation and tone extraction on PC', 'selected_model': 'coherent timing 120, epoch 24, direct character output'}, indent=2), encoding='utf-8')
if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('source', type=Path)
    p.add_argument('destination', type=Path)
    a = p.parse_args()
    export(a.source, a.destination)
