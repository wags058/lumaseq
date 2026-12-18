"""Reproduce portable-C parity against the one selected Keras model (Linux/WSL)."""
import argparse
import ctypes
import json
from pathlib import Path
import subprocess
import tempfile
import time

import numpy as np
import tensorflow as tf

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--fixtures', type=Path, required=True)
args = parser.parse_args()
firmware = Path(__file__).resolve().parent.parent
xdata = np.load(args.fixtures)
x = xdata['x'].astype('uint8').reshape(-1, 64)
y = xdata['y']
with tempfile.TemporaryDirectory() as folder:
    library = Path(folder) / 'runtime.so'
    subprocess.run(['gcc', '-shared', '-fPIC', '-O3', '-I'+str(firmware/'include'),
                    '-I'+str(firmware/'model'), str(firmware/'src/morse_nn.c'),
                    '-lm', '-o', str(library)], check=True)
    native = ctypes.CDLL(str(library))
    predict = native.morse_nn_predict
    predict.argtypes = [ctypes.POINTER(ctypes.c_uint8), ctypes.POINTER(ctypes.c_float)]
    model = tf.keras.models.load_model(firmware/'model/selected.keras', compile=False)
    keras = np.asarray(model(x[..., None].astype('float32')/255, training=False)['character'])
    out = np.empty((len(x), 36), 'float32')
    start = time.perf_counter()
    for i in range(len(x)):
        predict(x[i].ctypes.data_as(ctypes.POINTER(ctypes.c_uint8)),
                out[i].ctypes.data_as(ctypes.POINTER(ctypes.c_float)))
    report = {
        'examples': len(x),
        'argmax_agreement': float(np.mean(out.argmax(1) == keras.argmax(1))),
        'keras_accuracy': float(np.mean(keras.argmax(1) == y)),
        'portable_accuracy': float(np.mean(out.argmax(1) == y)),
        'max_logit_difference': float(np.max(np.abs(out-keras))),
        'host_seconds': time.perf_counter()-start,
        'note': 'Host test on synthetic envelopes; board latency and microphone accuracy are separate',
    }
    print(json.dumps(report, indent=2), flush=True)
    assert report['argmax_agreement'] >= .97
    np.testing.assert_array_equal(out.argmax(1), xdata['expected'])
    (firmware/'model/runtime_verification.json').write_text(json.dumps(report, indent=2))
