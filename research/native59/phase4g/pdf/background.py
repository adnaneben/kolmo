"""Require background QoS on Darwin for the launcher."""
import ctypes
import subprocess
import sys

if sys.platform == 'darwin':
    lib = ctypes.CDLL(None)
    if lib.pthread_set_qos_class_self_np(9, 0) or lib.qos_class_self() != 9:
        raise RuntimeError('Darwin background QoS required')

if __name__ == '__main__':
    subprocess.run(sys.argv[1:], check=True)
